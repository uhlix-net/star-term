#pragma once
#include <QtGlobal>

// Terminal font used until the user picks one.
#include <QtGlobal>
#if defined(Q_OS_WIN)
inline constexpr const char *DEFAULT_TERMINAL_FONT = "Courier New";
#elif defined(Q_OS_MACOS)
inline constexpr const char *DEFAULT_TERMINAL_FONT = "Menlo";
#else
inline constexpr const char *DEFAULT_TERMINAL_FONT = "DejaVu Sans Mono";
#endif
#include <QString>
#include <QJsonObject>
#include <QJsonArray>

// Single-file settings: %APPDATA%\star_term\star-term-settings.json
// Sessions kept separate: %APPDATA%\star_term\sessions.json
// Matches config.py exactly.

QString getAppDataDir();
QString getKnownHostsPath();

QJsonObject loadSettings();
void        saveSettings(const QJsonObject &settings);

QJsonArray  loadMacros();
void        saveMacros(const QJsonArray &macros);

QJsonArray  loadFolders();
void        saveFolders(const QJsonArray &folders);

QJsonArray  loadSessions();
void        saveSessions(const QJsonArray &sessions);
