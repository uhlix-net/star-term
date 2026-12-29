#include "localsession.h"

#include <QByteArray>
#include <QFile>
#include <QMutexLocker>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <sys/ioctl.h>
#ifdef Q_OS_MACOS
#include <util.h>
#else
#include <pty.h>
#include <sys/syscall.h>
#endif
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

LocalSession::LocalSession(int cols, int rows, QObject *parent)
    : TerminalSession(parent), m_cols(cols), m_rows(rows)
{}

LocalSession::~LocalSession() {
    stop();
    wait();   // run() notices m_stop within one poll interval
}

void LocalSession::stop() {
    m_stop = true;
}

void LocalSession::send(const QByteArray &data) {
    QMutexLocker lock(&m_mutex);
    if (m_master < 0) return;
    qsizetype done = 0;
    while (done < data.size()) {
        const ssize_t n = ::write(m_master, data.constData() + done, data.size() - done);
        if (n > 0) { done += n; continue; }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) {
            // Large paste: wait for the shell to drain, but never forever.
            pollfd p { m_master, POLLOUT, 0 };
            if (::poll(&p, 1, 1000) > 0) continue;
        }
        break;
    }
}

void LocalSession::resize(int cols, int rows) {
    QMutexLocker lock(&m_mutex);
    m_cols = cols;
    m_rows = rows;
    if (m_master < 0) return;
    winsize ws {};
    ws.ws_col = static_cast<unsigned short>(cols);
    ws.ws_row = static_cast<unsigned short>(rows);
    ::ioctl(m_master, TIOCSWINSZ, &ws);
}

void LocalSession::run() {
    // Everything the child needs is built before fork(): only async-signal-safe
    // calls are allowed between fork and exec in a threaded process.
    QByteArray shell = qgetenv("SHELL");
    if (shell.isEmpty()) {
        const passwd *pw = ::getpwuid(::getuid());
        shell = (pw && pw->pw_shell && *pw->pw_shell) ? QByteArray(pw->pw_shell)
                                                     : QByteArray("/bin/sh");
    }
    const QByteArray home = QFile::encodeName(qEnvironmentVariable("HOME", "/"));

    // Match the terminal type SSH sessions request.
    static char termVar[] = "TERM=vt100";
    QList<char *> env;
    for (char **e = environ; *e; ++e)
        if (std::strncmp(*e, "TERM=", 5) != 0) env << *e;
    env << termVar;
#ifdef Q_OS_MACOS
    // Apps opened from Finder get no locale, and macOS terminals start login
    // shells (that is where PATH is set up).
    static char langVar[] = "LANG=en_US.UTF-8";
    if (!qEnvironmentVariableIsSet("LANG") && !qEnvironmentVariableIsSet("LC_ALL"))
        env << langVar;
    QByteArray argv0 = "-" + shell.mid(shell.lastIndexOf('/') + 1);
    const int maxFd = static_cast<int>(qBound(256L, ::sysconf(_SC_OPEN_MAX), 65536L));
#else
    QByteArray argv0 = shell;
#endif
    env << nullptr;
    char *const argv[] = { argv0.data(), nullptr };

    winsize ws {};
    {
        QMutexLocker lock(&m_mutex);
        ws.ws_col = static_cast<unsigned short>(m_cols);
        ws.ws_row = static_cast<unsigned short>(m_rows);
    }

    int master = -1;
    const pid_t pid = ::forkpty(&master, nullptr, nullptr, &ws);
    if (pid < 0) {
        emit connectionError(QString("Could not start a shell: %1")
                                 .arg(QString::fromLocal8Bit(std::strerror(errno))));
        return;
    }
    if (pid == 0) {
        // Keep SSH sockets and log files of this process out of the shell.
#ifdef Q_OS_MACOS
        for (int fd = 3; fd < maxFd; ++fd) ::close(fd);
#else
        ::syscall(SYS_close_range, 3U, ~0U, 0U);
#endif
        ::signal(SIGPIPE, SIG_DFL);
        if (::chdir(home.constData()) != 0 && ::chdir("/") != 0) ::_exit(126);
        ::execve(shell.constData(), argv, env.data());
        ::_exit(127);
    }

    ::fcntl(master, F_SETFD, FD_CLOEXEC);
    ::fcntl(master, F_SETFL, ::fcntl(master, F_GETFL) | O_NONBLOCK);
    {
        QMutexLocker lock(&m_mutex);
        m_master = master;
    }
    emit connected();

    char buf[8192];
    bool reaped = false;
    while (!m_stop) {
        pollfd p { master, POLLIN, 0 };
        const int ready = ::poll(&p, 1, 100);
        if (ready < 0 && errno != EINTR) break;
        if (ready > 0) {
            const ssize_t n = ::read(master, buf, sizeof buf);
            if (n > 0) { emit dataReceived(QByteArray(buf, static_cast<int>(n))); continue; }
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
            break;   // EOF or EIO: every holder of the terminal has gone
        }
        // Idle. A background job can keep the terminal open after the shell exits.
        if (::waitpid(pid, nullptr, WNOHANG) == pid) { reaped = true; break; }
    }

    {
        QMutexLocker lock(&m_mutex);
        m_master = -1;
    }
    ::close(master);

    if (!reaped) {
        ::kill(pid, SIGHUP);
        for (int i = 0; i < 20 && !reaped; ++i) {
            reaped = ::waitpid(pid, nullptr, WNOHANG) == pid;
            if (!reaped) ::usleep(50000);
        }
        if (!reaped) {
            ::kill(pid, SIGKILL);
            ::waitpid(pid, nullptr, 0);
        }
    }
    if (!m_stop) emit connectionClosed();
}
