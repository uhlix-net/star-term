#pragma once
#include <QDialog>
#include <QJsonObject>
#include <QString>

class QComboBox;
class QFontComboBox;
class QCheckBox;
class QLineEdit;
class QSlider;

class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(
        QWidget *parent = nullptr,
        const QString &fontFamily  = "Courier New",
        int fontSize               = 10,
        const QString &cursorStyle = "underline",
        const QString &themeName   = "dark",
        const QString &colorTheme  = "Default");

    // Returns {"font_family", "font_size", "cursor_style", "color_theme", "copy_on_select"}
    QJsonObject getTerminalSettings() const;

    // Application appearance, Uhlix background and debug settings.
    QJsonObject getGeneralSettings() const;

signals:
    void shipPreviewRequested();
    void colorThemePreviewRequested(const QString &themeName);

private slots:
    void browseKey();
    void removeKey();

private:
    QWidget *buildGeneralTab(const QString &themeName);
    QWidget *buildTerminalTab(const QString &fontFamily, int fontSize,
                              const QString &cursorStyle, const QString &colorTheme);
    QWidget *buildSSHTab();

    QComboBox     *m_themeCombo       = nullptr;
    QCheckBox     *m_showShip = nullptr;
    QSlider       *m_shipBrightness = nullptr;
    QCheckBox     *m_rotateShip = nullptr;
    QCheckBox     *m_debugCheck       = nullptr;
    QFontComboBox *m_fontCombo        = nullptr;
    QComboBox     *m_sizeCombo        = nullptr;
    QComboBox     *m_copyCombo        = nullptr;
    QComboBox     *m_cursorCombo      = nullptr;
    QComboBox     *m_colorThemeCombo  = nullptr;
    QLineEdit     *m_keyPathEdit      = nullptr;
};
