#include "preferencesdialog.h"
#include "colors.h"
#include "starship.h"
#include <QSlider>
#include "config.h"
#include "debug.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFont>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

PreferencesDialog::PreferencesDialog(
    QWidget *parent,
    const QString &fontFamily,
    int fontSize,
    const QString &cursorStyle,
    const QString &themeName,
    const QString &colorTheme)
    : QDialog(parent)
{
    setWindowTitle("Preferences");

    auto *appearance = new QFormLayout;
    m_themeCombo = new QComboBox;
    m_themeCombo->setObjectName("applicationTheme");
    m_themeCombo->addItems({"Uhlix", "Light", "Dark"});
    m_themeCombo->setCurrentText(themeName == "uhlix" ? "Uhlix" :
                                 themeName == "light" ? "Light" : "Dark");
    appearance->addRow("Application theme:", m_themeCombo);

    QTabWidget *tabs = new QTabWidget;
    tabs->addTab(buildGeneralTab(),                                         "General");
    tabs->addTab(buildTerminalTab(fontFamily, fontSize, cursorStyle, colorTheme),    "Terminal");
    connect(m_shipBrightness, &QSlider::valueChanged, this, &PreferencesDialog::shipPreviewRequested);
    connect(m_showShip, &QCheckBox::toggled, this, &PreferencesDialog::shipPreviewRequested);
    connect(m_rotateShip, &QCheckBox::toggled, this, &PreferencesDialog::shipPreviewRequested);
    connect(m_themeCombo, &QComboBox::currentTextChanged, this, &PreferencesDialog::shipPreviewRequested);
    tabs->addTab(buildSSHTab(),                                                      "SSH Key");

    QDialogButtonBox *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(appearance);
    layout->addWidget(tabs);
    layout->addWidget(buttons);
}

// -----------------------------------------------------------------------
QWidget *PreferencesDialog::buildGeneralTab() {
    QWidget *w = new QWidget;

    QJsonObject settings = loadSettings();
    m_showShip = new QCheckBox("Show ship in terminal background");
    m_rotateShip = new QCheckBox("Rotate ship");
    m_showShip->setChecked(settings.value("uhlix_show_ship").toBool(true));
    m_rotateShip->setChecked(settings.value("uhlix_rotate_ship").toBool(true));
    auto *brightnessRow = new QWidget(w);
    auto *row = new QHBoxLayout(brightnessRow);
    row->setContentsMargins(0, 0, 0, 0);
    auto *label = new QLabel("Ship brightness");
    auto *percent = new QLabel;
    percent->setMinimumWidth(percent->fontMetrics().horizontalAdvance("100%"));
    m_shipBrightness = new QSlider(Qt::Horizontal);
    m_shipBrightness->setAccessibleName(label->text());
    m_shipBrightness->setRange(1, 100);
    m_shipBrightness->setMinimumWidth(120);
    connect(m_shipBrightness, &QSlider::valueChanged, percent, [percent](int value) {
        percent->setText(QString("%1%").arg(value));
    });
    m_shipBrightness->setValue(settings.value("uhlix_ship_brightness").toInt(defaultShipBrightness));
    percent->setText(QString("%1%").arg(m_shipBrightness->value()));
    row->addWidget(label);
    row->addWidget(m_shipBrightness, 1);
    row->addWidget(percent);
    auto updateShipControls = [this, brightnessRow] {
        const bool uhlix = m_themeCombo->currentText() == "Uhlix";
        m_showShip->setVisible(uhlix);
        m_rotateShip->setVisible(uhlix);
        brightnessRow->setVisible(uhlix);
        brightnessRow->setEnabled(m_showShip->isChecked());
        m_rotateShip->setEnabled(m_showShip->isChecked());
    };
    connect(m_themeCombo, &QComboBox::currentTextChanged, this, updateShipControls);
    connect(m_showShip, &QCheckBox::toggled, this, updateShipControls);

    m_debugCheck = new QCheckBox("Enable debug logging");
    m_debugCheck->setChecked(settings.value("debug").toBool(false));

    // debugGetLogPath() is a Qt path, with forward slashes, because it is handed
    // to QFile — only the copy shown here gets the separators Windows users
    // expect to paste into Explorer.
    QLabel *debugNote = new QLabel(
        QString("Log file: %1").arg(QDir::toNativeSeparators(debugGetLogPath())));
    debugNote->setObjectName("mutedNote");
    debugNote->setWordWrap(true);

    QFormLayout *form = new QFormLayout(w);
    form->addRow(m_showShip);
    form->addRow(m_rotateShip);
    form->addRow(brightnessRow);
    updateShipControls();
    form->addRow(m_debugCheck);
    form->addRow(debugNote);
    return w;
}

QJsonObject PreferencesDialog::getGeneralSettings() const {
    QJsonObject s;
    s["theme"] = m_themeCombo->currentText().toLower();
    s["uhlix_show_ship"] = m_showShip->isChecked();
    s["uhlix_ship_brightness"] = m_shipBrightness->value();
    s["uhlix_rotate_ship"] = m_rotateShip->isChecked();
    s["debug"] = m_debugCheck->isChecked();
    return s;
}

// -----------------------------------------------------------------------
QWidget *PreferencesDialog::buildSSHTab() {
    QWidget *w = new QWidget;
    QJsonObject settings = loadSettings();

    m_keyPathEdit = new QLineEdit(settings.value("ssh_key_path").toString());
    m_keyPathEdit->setReadOnly(true);

    QPushButton *browseBtn = new QPushButton("Browse...");
    connect(browseBtn, &QPushButton::clicked, this, &PreferencesDialog::browseKey);
    QPushButton *removeBtn = new QPushButton("Remove");
    connect(removeBtn, &QPushButton::clicked, this, &PreferencesDialog::removeKey);

    QWidget *keyRow = new QWidget;
    QHBoxLayout *kl = new QHBoxLayout(keyRow);
    kl->setContentsMargins(0,0,0,0);
    kl->addWidget(m_keyPathEdit);
    kl->addWidget(browseBtn);
    kl->addWidget(removeBtn);

    QLabel *note = new QLabel("This option can be over-ridden on the session profile.");
    note->setObjectName("mutedNote");

    QFormLayout *form = new QFormLayout(w);
    form->addRow("Default SSH key:", keyRow);
    form->addRow(note);
    return w;
}

void PreferencesDialog::browseKey() {
    QString path = QFileDialog::getOpenFileName(this, "Select SSH Private Key");
    if (path.isEmpty()) return;
    QJsonObject settings = loadSettings();
    settings["ssh_key_path"] = path;
    saveSettings(settings);
    m_keyPathEdit->setText(path);
}

void PreferencesDialog::removeKey() {
    QJsonObject settings = loadSettings();
    settings.remove("ssh_key_path");
    saveSettings(settings);
    m_keyPathEdit->clear();
}

// -----------------------------------------------------------------------
QWidget *PreferencesDialog::buildTerminalTab(
    const QString &fontFamily, int fontSize,
    const QString &cursorStyle, const QString &colorTheme)
{
    QWidget *w = new QWidget;

    m_fontCombo = new QFontComboBox;
    m_fontCombo->setCurrentFont(QFont(fontFamily));

    m_sizeCombo = new QComboBox;
    m_sizeCombo->setEditable(true);
    QStringList sizes;
    for (int s : {6,7,8,9,10,11,12,14,16,18,20,22,24,28,32,36})
        sizes << QString::number(s);
    m_sizeCombo->addItems(sizes);
    m_sizeCombo->setValidator(new QIntValidator(6, 72, m_sizeCombo));
    m_sizeCombo->setCurrentText(QString::number(fontSize));

    m_cursorCombo = new QComboBox;
    m_cursorCombo->addItems({"Underline", "Block"});
    m_cursorCombo->setCurrentText(cursorStyle == "block" ? "Block" : "Underline");

    m_copyCombo = new QComboBox;
    m_copyCombo->addItem("Press Ctrl+C", false);
    m_copyCombo->addItem("Automatically on selection", true);
    m_copyCombo->setCurrentIndex(loadSettings().value("copy_on_select").toBool() ? 1 : 0);

    m_colorThemeCombo = new QComboBox;
    m_colorThemeCombo->setObjectName("terminalColors");
    m_colorThemeCombo->addItems(availableThemeNames());
    m_colorThemeCombo->setCurrentText(colorTheme);
    connect(m_colorThemeCombo, &QComboBox::currentTextChanged, this, [this](const QString &name) {
        if (name == "Uhlix") m_themeCombo->setCurrentText("Uhlix");
        emit colorThemePreviewRequested(name);
    });

    QFormLayout *form = new QFormLayout(w);
    form->addRow("Font:",         m_fontCombo);
    form->addRow("Size:",         m_sizeCombo);
    form->addRow("Cursor style:", m_cursorCombo);
    form->addRow("Copy selection:", m_copyCombo);
    form->addRow("Terminal colors:", m_colorThemeCombo);
    auto *hint = new QLabel("Uhlix also selects the Uhlix application theme. "
                            "Other palettes change only terminal colors.");
    hint->setWordWrap(true);
    hint->setObjectName("mutedNote");
    form->addRow(hint);
    return w;
}

QJsonObject PreferencesDialog::getTerminalSettings() const {
    bool ok = false;
    int sz = m_sizeCombo->currentText().toInt(&ok);
    if (!ok) sz = 10;

    QJsonObject s;
    s["font_family"]  = m_fontCombo->currentFont().family();
    s["font_size"]    = sz;
    s["cursor_style"] = m_cursorCombo->currentText().toLower();
    s["copy_on_select"] = m_copyCombo->currentData().toBool();
    s["color_theme"]  = m_colorThemeCombo->currentText();
    return s;
}

