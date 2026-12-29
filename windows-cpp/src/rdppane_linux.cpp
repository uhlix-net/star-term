#include "rdppane_linux.h"
#include "debug.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QStackedLayout>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#ifndef Q_OS_MACOS
#include <xcb/xcb.h>
#endif

namespace {

QString findFreeRdp()
{
#ifdef Q_OS_MACOS
    // The copy inside the app comes first. Finder does not put Homebrew on PATH.
    const QString bundled = QStandardPaths::findExecutable(
        "sdl-freerdp", { QCoreApplication::applicationDirPath() + "/../Helpers" });
    if (!bundled.isEmpty()) return bundled;
    for (const char *program : { "sdl-freerdp", "xfreerdp" }) {
        QString path = QStandardPaths::findExecutable(program);
        if (path.isEmpty())
            path = QStandardPaths::findExecutable(program, { "/opt/homebrew/bin", "/usr/local/bin" });
        if (!path.isEmpty()) return path;
    }
    return QString();
#else
    return QStandardPaths::findExecutable("xfreerdp");
#endif
}

} // namespace

RdpPane::RdpPane(const QJsonObject &session, QWidget *parent)
    : QWidget(parent)
{
    name   = session.value("name").toString();
    m_host = session.value("host").toString();
    m_port = session.value("port").toInt(3389);
    m_user = session.value("username").toString();

    // FreeRDP takes the domain separately from "DOMAIN\user".
    const int sep = m_user.indexOf('\\');
    if (sep > 0) {
        m_domain = m_user.left(sep);
        m_user   = m_user.mid(sep + 1);
    }

    m_status = new QLabel;
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);

    m_reconnect = new QPushButton("Reconnect");
    auto *close = new QPushButton("Close");
    connect(m_reconnect, &QPushButton::clicked, this, &RdpPane::reconnect);
    connect(close, &QPushButton::clicked, this, &RdpPane::closeRequested);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    buttons->addWidget(m_reconnect);
    buttons->addWidget(close);
    buttons->addStretch();

    m_statusPage = new QWidget;
    auto *layout = new QVBoxLayout(m_statusPage);
    layout->addStretch();
    layout->addWidget(m_status);
    layout->addLayout(buttons);
    layout->addStretch();

    m_screen = new QWidget;
    m_screen->setAttribute(Qt::WA_DontCreateNativeAncestors);
    m_screen->setAttribute(Qt::WA_NativeWindow);
    m_screen->installEventFilter(this);

    m_stack = new QStackedLayout(this);
    m_stack->addWidget(m_statusPage);
    m_stack->addWidget(m_screen);

    // Resizing the remote desktop is slow, so wait for the drag to settle.
    m_resizeTimer = new QTimer(this);
    m_resizeTimer->setSingleShot(true);
    m_resizeTimer->setInterval(300);
    connect(m_resizeTimer, &QTimer::timeout, this, &RdpPane::resizeRemoteWindow);
}

RdpPane::~RdpPane()
{
    disconnectRdp();
}

void RdpPane::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_initialized) {
        m_initialized = true;
        QTimer::singleShot(0, this, &RdpPane::connectToHost);
    }
}

void RdpPane::showStatus(const QString &text, bool running)
{
    m_status->setText(text);
    m_reconnect->setEnabled(!running);
    m_stack->setCurrentWidget(m_statusPage);
}

QSize RdpPane::screenPixelSize() const
{
    return m_screen->size() * m_screen->devicePixelRatioF();
}

bool RdpPane::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_screen && event->type() == QEvent::Resize && m_process)
        m_resizeTimer->start();
    return QWidget::eventFilter(watched, event);
}

// X11 does not resize a child with its parent. FreeRDP notices its window
// changing and asks the server for the new resolution.
void RdpPane::resizeRemoteWindow()
{
#ifndef Q_OS_MACOS
    auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11 || !m_process) return;
    xcb_connection_t *c = x11->connection();
    xcb_query_tree_reply_t *tree = xcb_query_tree_reply(
        c, xcb_query_tree(c, static_cast<xcb_window_t>(m_screen->winId())), nullptr);
    if (!tree) return;
    const QSize size = screenPixelSize();
    const uint32_t values[] = { 0, 0, uint32_t(size.width()), uint32_t(size.height()) };
    const xcb_window_t *children = xcb_query_tree_children(tree);
    for (int i = 0; i < xcb_query_tree_children_length(tree); ++i)
        xcb_configure_window(c, children[i],
                             XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y
                             | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT,
                             values);
    free(tree);
    xcb_flush(c);
#endif
}

bool RdpPane::promptForCredentials()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QString("Connect to %1").arg(m_host));
    auto *form = new QFormLayout(&dlg);
    auto *userEdit = new QLineEdit(
        m_domain.isEmpty() ? m_user : QString("%1\\%2").arg(m_domain, m_user), &dlg);
    auto *passEdit = new QLineEdit(&dlg);
    passEdit->setEchoMode(QLineEdit::Password);
    form->addRow("Username:", userEdit);
    form->addRow("Password:", passEdit);
    auto *btns = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    QPushButton *ok = btns->button(QDialogButtonBox::Ok);
    auto update = [ok, userEdit, passEdit]() {
        const QString user = userEdit->text().trimmed();
        ok->setEnabled(!user.isEmpty() && !user.endsWith('\\') && !passEdit->text().isEmpty());
    };
    connect(userEdit, &QLineEdit::textChanged, &dlg, update);
    connect(passEdit, &QLineEdit::textChanged, &dlg, update);
    update();
    if (!userEdit->text().isEmpty()) passEdit->setFocus();

    if (dlg.exec() != QDialog::Accepted) return false;

    const QString entered = userEdit->text().trimmed();
    const int sep = entered.indexOf('\\');
    m_domain = sep > 0 ? entered.left(sep) : QString();
    m_user   = sep > 0 ? entered.mid(sep + 1) : entered;
    m_password = passEdit->text();
    return true;
}

void RdpPane::connectToHost()
{
    if (m_process) return;

    const QString freerdp = findFreeRdp();
    if (freerdp.isEmpty()) {
#ifdef Q_OS_MACOS
        showStatus("FreeRDP is missing from Star Term. Reinstall it from the disk image.", false);
#else
        showStatus("FreeRDP is not installed. Install it with: sudo dnf install freerdp", false);
#endif
        return;
    }
    if (!promptForCredentials()) {
        showStatus(QString("Not connected to %1.").arg(m_host), false);
        return;
    }
    startFreeRdp(freerdp, false);
}

void RdpPane::startFreeRdp(const QString &freerdp, bool ntlmOnly)
{
    // The password goes over stdin so it never appears in the process list.
    // /d: is always given, otherwise FreeRDP would prompt for a domain and
    // read the password as the answer.
    const QString server = m_host.contains(':') ? QString("[%1]").arg(m_host) : m_host;
    QStringList args {
        QString("/v:%1:%2").arg(server).arg(m_port),
        "/u:" + m_user,
        "/d:" + m_domain,
        "/from-stdin",
        "/cert:tofu",
        "/dynamic-resolution",
        "+clipboard",
        "/title:" + (name.isEmpty() ? m_host : name),
    };
    if (ntlmOnly) args << "/auth-pkg-list:none,ntlm";  // "!kerberos" alone leaves U2U on

    const bool embed = QGuiApplication::platformName() == QLatin1String("xcb");
    if (embed) {
        m_stack->setCurrentWidget(m_screen);
        const QSize size = screenPixelSize();
        args << QString("/parent-window:%1").arg(m_screen->winId())
             << QString("/size:%1x%2").arg(size.width()).arg(size.height())
             << "-decorations";
    }

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_output.clear();
    connect(m_process, &QProcess::readyRead, this, &RdpPane::readOutput);
    connect(m_process, &QProcess::finished, this,
            [this, freerdp, ntlmOnly](int code, QProcess::ExitStatus) {
        readOutput();
        debugLog(QString("RDP: xfreerdp exited with code %1").arg(code));
        m_process->deleteLater();
        m_process = nullptr;

        // FreeRDP 3 gives up when Kerberos cannot issue a ticket for the name
        // used, for example a DNS alias outside the AD domain, where Windows
        // would fall back to NTLM. Do that once.
        if (code != 0 && !ntlmOnly && !m_password.isEmpty()
                && m_output.contains("kerberos_InitializeSecurityContext")
                && m_output.contains("ERRCONNECT_CONNECT_TRANSPORT_FAILED")) {
            debugLog("RDP: Kerberos failed, retrying with NTLM");
            startFreeRdp(freerdp, true);
            return;
        }
        m_password.clear();

        QString text = QString("Disconnected from %1 (FreeRDP exit code %2).")
                           .arg(m_host).arg(code);
        // Show the last line that says why.
        QString reason;
        for (const QString &line : m_output.split('\n'))
            if (line.contains("ERRCONNECT_") || line.contains("ERRINFO_"))
                reason = line.mid(line.indexOf("ERR", line.indexOf(" - ") + 1)).trimmed();
        if (code != 0 && !reason.isEmpty()) text += "\n" + reason;
        showStatus(text, false);
    });

    m_process->start(freerdp, args);
    if (!m_process->waitForStarted(5000)) {
        showStatus("Could not start FreeRDP: " + m_process->errorString(), false);
        delete m_process;
        m_process = nullptr;
        m_password.clear();
        return;
    }
    m_process->write(m_password.toUtf8() + '\n');
    m_process->closeWriteChannel();
    // Kept briefly for the NTLM retry; a Kerberos refusal arrives within seconds.
    QTimer::singleShot(30000, m_process, [this]() { m_password.clear(); });
    if (!embed)
        showStatus(QString("Remote Desktop session to %1 is open in its own window.")
                       .arg(m_host), true);
}

void RdpPane::readOutput()
{
    if (!m_process) return;
    const QString output = QString::fromLocal8Bit(m_process->readAll());
    if (output.isEmpty()) return;
    debugLog("RDP: " + output.trimmed());
    // Chunks can split lines, so the reason is looked for in the whole tail.
    m_output = (m_output + output).right(65536);
}

void RdpPane::disconnectRdp()
{
    if (!m_process) return;
    m_process->disconnect(this);
    m_process->terminate();
    if (!m_process->waitForFinished(2000)) m_process->kill();
    delete m_process;
    m_process = nullptr;
    m_password.clear();
    m_stack->setCurrentWidget(m_statusPage);
}

void RdpPane::reconnect()
{
    disconnectRdp();
    connectToHost();
}
