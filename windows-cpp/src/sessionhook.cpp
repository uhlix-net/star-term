#include "sessionhook.h"
#include "debug.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

void installSessionHook() {
    QFile source(":/session-hook.sh");
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString path = dir + "/session-hook.sh";
    QSaveFile out(path);
    if (!source.open(QIODevice::ReadOnly) || !QDir().mkpath(dir)
        || !out.open(QIODevice::WriteOnly)) {
        debugLog("Session hook: could not write " + path);
        return;
    }
    out.write(source.readAll().replace("\r\n", "\n"));
    if (!out.commit()) {
        debugLog("Session hook: could not save " + path);
        return;
    }

    // Shells inherit these.  Bash expands PS0 after reading each command.
    qputenv("STARTERM_HOOK", QDir::toNativeSeparators(path).toLocal8Bit());
    qputenv("PS0", "$([ -r \"$STARTERM_HOOK\" ] && . \"$STARTERM_HOOK\")");
#ifdef _WIN32
    // WSL only receives the variables named in WSLENV; /p translates the path.
    QByteArray wslenv = qgetenv("WSLENV");
    if (!wslenv.isEmpty()) wslenv += ':';
    qputenv("WSLENV", wslenv + "PS0/u:STARTERM_HOOK/up");
#endif
}
