#include <QtTest>
#include <QPainter>
#include "colors.h"
#include "icontheme.h"

class IconTest : public QObject {
    Q_OBJECT
    const QStringList names = {"connect","disconnect","sidebartoggle","multiexec","log","settings",
        "sessions","directory","macros","folder","terminal","rdp","file","up","refresh","app"};
    static QImage draw(const QString &name, const QString &theme) {
        setColorTheme(theme);
        return themedIcon(":/uhlix/" + name + ".svg").pixmap(QSize(32, 32), 1.0).toImage();
    }

private slots:
    void everyThemeDrawsEveryIcon() {
        const QStringList themes = availableThemeNames();
        QImage sheet(150 + names.size() * 40, themes.size() * 40, QImage::Format_ARGB32);
        QPainter p(&sheet);
        for (int row = 0; row < themes.size(); ++row) {
            setColorTheme(themes[row]);
            p.fillRect(0, row * 40, sheet.width(), 40, QColor(DEFAULT_BG));
            p.setPen(QColor(DEFAULT_FG));
            p.drawText(6, row * 40 + 24, themes[row]);
            for (int i = 0; i < names.size(); ++i) {
                const QImage icon = draw(names[i], themes[row]);
                QVERIFY2(!icon.isNull(), qPrintable(names[i]));
                p.drawImage(150 + i * 40, row * 40 + 4, icon);
            }
        }
        p.end();
        QVERIFY(sheet.save("icon-sheet.png"));
    }

    void uhlixIsTheArtworkAsShipped() {
        for (const QString &name : names)
            QCOMPARE(draw(name, "Uhlix"),
                     QIcon(":/uhlix/" + name + ".svg").pixmap(QSize(32, 32), 1.0).toImage());
    }

    void iconsFollowTheTheme() {
        setColorTheme("Uhlix");
        const QIcon icon = themedIcon(":/uhlix/folder.svg");
        const QImage before = icon.pixmap(QSize(32, 32), 1.0).toImage();
        setColorTheme("Dracula");
        QVERIFY(icon.pixmap(QSize(32, 32), 1.0).toImage() != before);
    }
};

QTEST_MAIN(IconTest)
#include "icon_test.moc"
