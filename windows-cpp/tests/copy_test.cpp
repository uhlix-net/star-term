#include "terminalwidget.h"
#include "updatechecker.h"

#include "preferencesdialog.h"
#include "icons.h"
#include "colors.h"
#include "theme.h"

#include <QCheckBox>
#include <QLabel>

#include <QComboBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QClipboard>
#include <QTest>

class CopyTest : public QObject {
    Q_OBJECT
private:
    QTemporaryDir profile;
    QByteArray previousAppData = qgetenv("APPDATA");

private slots:
    void initTestCase() {
        QVERIFY(profile.isValid());
        QVERIFY(qputenv("APPDATA", profile.path().toUtf8()));
    }

    void cleanupTestCase() {
        if (previousAppData.isNull()) qunsetenv("APPDATA");
        else qputenv("APPDATA", previousAppData);
    }

    void appearanceSelection() {
        const QString shots = qEnvironmentVariable("SHOTS", profile.path());
        qApp->setStyleSheet(getStylesheet("dark"));
        PreferencesDialog dialog(nullptr, "Courier New", 10, "underline", "light");
        dialog.show();
        auto *tabs = dialog.findChild<QTabWidget *>();
        auto *theme = dialog.findChild<QComboBox *>("theme");
        auto *notice = dialog.findChild<QLabel *>("shipNotice");
        QVERIFY(tabs && theme && notice);
        QVERIFY(tabs->widget(0)->isAncestorOf(theme));
        QVERIFY(!tabs->widget(1)->isAncestorOf(theme));
        tabs->setCurrentIndex(0);
        dialog.grab().save(shots + "/general.png");
        QCOMPARE(tabs->tabText(2), QString("Ship"));
        QCOMPARE(theme->currentText(), QString("Light"));
        auto *ship = tabs->widget(2)->findChild<QCheckBox *>();
        tabs->setCurrentIndex(2);
        QVERIFY(notice->isVisible() && !ship->isEnabled());
        dialog.grab().save(shots + "/ship-disabled.png");
        theme->setCurrentText("Nord");
        QCOMPARE(dialog.getGeneralSettings()["theme"].toString(), QString("dark"));
        QCOMPARE(dialog.getTerminalSettings()["color_theme"].toString(), QString("Nord"));
        theme->setCurrentText("Uhlix");
        QVERIFY(!notice->isVisible() && ship->isEnabled());
        dialog.grab().save(shots + "/ship-enabled.png");
        tabs->setCurrentIndex(1);
        dialog.grab().save(shots + "/terminal.png");
        QCOMPARE(dialog.getGeneralSettings()["theme"].toString(), QString("uhlix"));
        QCOMPARE(dialog.getTerminalSettings()["color_theme"].toString(), QString("Uhlix"));
        QCOMPARE(effectiveTheme("light", "Default"), QString("Light"));
        QCOMPARE(effectiveTheme("dark", "Default"), QString("Dark"));
        QCOMPARE(effectiveTheme("dark", "Uhlix"), QString("Dark"));
        QCOMPARE(effectiveTheme("uhlix", "Default"), QString("Uhlix"));
        QCOMPARE(effectiveTheme("light", "Dracula"), QString("Dracula"));
        setColorTheme("Uhlix");
        auto expected = QIcon(":/uhlix/terminal.svg").pixmap(24);
        QVERIFY(!expected.isNull());
        QCOMPARE(Icons::sshIcon().pixmap(24).toImage(), expected.toImage());
    }

    void releaseCandidateOrder() {
        QVERIFY(UpdateChecker::cmpVersion("v0.8.0", "0.8.1rc1") < 0);
        QCOMPARE(UpdateChecker::cmpVersion("v0.8.1rc1", "0.8.1rc1"), 0);
        QVERIFY(UpdateChecker::cmpVersion("v0.8.1rc10", "0.8.1rc2") > 0);
        QVERIFY(UpdateChecker::cmpVersion("v0.8.1", "0.8.1rc1") > 0);
        QVERIFY(UpdateChecker::cmpVersion("v0.8.2", "0.8.1rc1") > 0);
    }

    void shipModes() {
        TerminalWidget terminal;
        terminal.applyPreferences({{"theme", "dark"}});
        terminal.resize(800, 500);
        terminal.feed("deploy@web-01:~$ uptime");
        terminal.show();
        auto image = [&] { return terminal.grab().toImage(); };
        const auto original = image();
        QJsonObject prefs{{"theme", "uhlix"}};
        terminal.applyPreferences(prefs);
        const auto first = image();
        QTRY_VERIFY(image() != first);
        terminal.hide();
        const auto hidden = image();
        QTest::qWait(150);
        QCOMPARE(image(), hidden);
        terminal.show();
        QTRY_VERIFY(image() != hidden);
        prefs["uhlix_rotate_ship"] = false;
        terminal.applyPreferences(prefs);
        const auto paused = image();
        QTest::qWait(150);
        QCOMPARE(image(), paused);
        prefs["uhlix_ship_brightness"] = 100;
        terminal.applyPreferences(prefs);
        const auto bright = image();
        QVERIFY(bright != paused);
        prefs["uhlix_ship_brightness"] = 1;
        terminal.applyPreferences(prefs);
        QVERIFY(image() != bright);
        prefs.remove("uhlix_ship_brightness");
        prefs["uhlix_show_ship"] = false;
        terminal.applyPreferences(prefs);
        QVERIFY(image() != paused);
        prefs["uhlix_show_ship"] = true;
        terminal.applyPreferences(prefs);
        QCOMPARE(image(), paused);
        prefs["uhlix_rotate_ship"] = true;
        for (const auto &theme : {"light", "dark"}) {
            prefs["theme"] = theme;
            terminal.applyPreferences(prefs);
            QCOMPARE(image(), original);
        }
    }

    void switchModes() {
        TerminalWidget terminal;
        terminal.feed("hello world");
        QByteArray sent;
        connect(&terminal, &TerminalWidget::dataToSend, this,
                [&](const QByteArray &bytes) { sent += bytes; });
        auto *clipboard = QApplication::clipboard();
        clipboard->setText("unchanged");
        const QPoint first(7, 7);
        const QPoint last(7 + 4 * terminal.fontMetrics().horizontalAdvance('M'), 7);
        auto drag = [&](QPoint from, QPoint to) {
            QTest::mousePress(&terminal, Qt::LeftButton, {}, from);
            QMouseEvent move(QEvent::MouseMove, to, terminal.mapToGlobal(to),
                             Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&terminal, &move);
            QTest::mouseRelease(&terminal, Qt::LeftButton, {}, to);
        };
        // macOS: Command copies and pastes, the Control key goes to the shell.
#ifdef Q_OS_MACOS
        const Qt::KeyboardModifier shellModifier = Qt::MetaModifier;
#else
        const Qt::KeyboardModifier shellModifier = Qt::ControlModifier;
#endif
        auto ctrlC = [&] { QTest::keyClick(&terminal, Qt::Key_C, Qt::ControlModifier); };
        auto interrupt = [&] { QTest::keyClick(&terminal, Qt::Key_C, shellModifier); };

        drag(first, last);
        QCOMPARE(clipboard->text(), QString("unchanged"));
        ctrlC();
        QCOMPARE(clipboard->text(), QString("hello"));
        QVERIFY(sent.isEmpty());

        QTest::mouseClick(&terminal, Qt::LeftButton, {}, first);
        interrupt();
        QCOMPARE(sent, QByteArray(1, 3));

        sent.clear();
        QTest::keyClick(&terminal, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(sent, QByteArray("hello"));
        sent = QByteArray(1, 3);

        terminal.applyPreferences({{"copy_on_select", true}});
        clipboard->setText("unchanged");
        QTest::mouseClick(&terminal, Qt::LeftButton, {}, first);
        QCOMPARE(clipboard->text(), QString("unchanged"));
        drag(last, first);
        QCOMPARE(clipboard->text(), QString("hello"));
        interrupt();
        QCOMPARE(sent, QByteArray(2, 3));

        sent.clear();
        QTest::mouseClick(&terminal, Qt::RightButton, {}, first);
        QCOMPARE(sent, QByteArray("hello"));
        sent.clear();
        QTest::keyClick(&terminal, Qt::Key_V, shellModifier);
        QCOMPARE(sent, QByteArray(1, 0x16));
    }
};

QTEST_MAIN(CopyTest)
#include "copy_test.moc"
