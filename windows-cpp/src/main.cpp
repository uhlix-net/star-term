#include <QApplication>
#include <QStandardPaths>

#include "colors.h"
#include "config.h"
#include "debug.h"
#include "icons.h"
#include "mainwindow.h"
#include "sessionhook.h"
#include "theme.h"

#ifdef _WIN32
#  include <windows.h>
#endif
#ifdef Q_OS_MACOS
#  include <csignal>
#endif

// -----------------------------------------------------------------------
// Crash / unhandled exception handler (writes to debug.log)
// -----------------------------------------------------------------------
#include <exception>
#include <stdexcept>

static std::terminate_handler g_prevTerminate = nullptr;

static void terminateHandler() {
    try {
        std::rethrow_exception(std::current_exception());
    } catch (const std::exception &e) {
        debugLog(QString("Unhandled exception (terminate): %1").arg(e.what()));
    } catch (...) {
        debugLog("Unhandled unknown exception (terminate)");
    }
    if (g_prevTerminate) g_prevTerminate();
    std::abort();
}

// -----------------------------------------------------------------------
// main
// -----------------------------------------------------------------------
int main(int argc, char *argv[]) {
    // Windows: set AppUserModelID so Windows shows our icon on the taskbar
    // and groups the window separately from other processes.
#ifdef _WIN32
    typedef HRESULT (WINAPI *SetAppUserModelIDFn)(PCWSTR);
    HMODULE shell32 = LoadLibraryA("shell32.dll");
    if (shell32) {
        SetAppUserModelIDFn fn = reinterpret_cast<SetAppUserModelIDFn>(
            GetProcAddress(shell32, "SetCurrentProcessExplicitAppUserModelID"));
        if (fn) fn(L"uhlix.net.StarTermCpp");
        FreeLibrary(shell32);
    }
#endif

    // Install terminate handler for crash logging
    g_prevTerminate = std::set_terminate(terminateHandler);

#ifdef Q_OS_MACOS
    std::signal(SIGPIPE, SIG_IGN);   // a dropped SSH connection must not end the app
#endif

#ifdef Q_OS_LINUX
    // RDP embeds FreeRDP's window in a tab, which only X11 allows. On Wayland
    // that means running the app through Xwayland.
    const bool forceX11 = !qEnvironmentVariableIsSet("QT_QPA_PLATFORM")
        && !qEnvironmentVariableIsEmpty("DISPLAY")
        && !QStandardPaths::findExecutable("xfreerdp").isEmpty();
    if (forceX11) qputenv("QT_QPA_PLATFORM", "xcb");
#endif

    QApplication app(argc, argv);
#ifdef Q_OS_LINUX
    // Not for the programs started from a shell tab.
    if (forceX11) qunsetenv("QT_QPA_PLATFORM");
#endif
    app.setApplicationName("Star Term");
    app.setApplicationVersion(QStringLiteral(STAR_TERM_VERSION));
    app.setOrganizationName("uhlix.net");
    // Lets Wayland and X11 desktops match the window to star-term.desktop.
    app.setDesktopFileName("star-term");

    // Apply stylesheet (must happen after QApplication, before any pixmaps)
    QJsonObject settings = loadSettings();
    // Keep the saved appearance and terminal palette on the same theme.
    const QString theme = effectiveTheme(settings.value("theme").toString("uhlix"),
                                         settings.value("color_theme").toString());
    const QString appearance = appearanceFor(theme);
    if (settings.value("color_theme").toString() != theme ||
        settings.value("theme").toString() != appearance) {
        settings["color_theme"] = theme;
        settings["theme"] = appearance;
        saveSettings(settings);
    }
    setColorTheme(theme);   // before the first icon is drawn
    app.setStyleSheet(getStylesheet(appearance));
    app.setWindowIcon(Icons::appIcon());

    installSessionHook();   // before any shell is started

    // Sizing lives in MainWindow so a restored geometry is not overridden here.
    MainWindow window;
    window.show();

    return app.exec();
}
