#include <QtTest>
#include "vt100.h"

class Vt100Test : public QObject {
    Q_OBJECT
    static QString line(const VT100Screen &s, int row) {
        QString t = s.display().at(row);
        while (t.endsWith(' ')) t.chop(1);
        return t;
    }

private slots:
    void privateSequencesDoNotMoveCursor() {
        VT100Screen s(20, 5);
        s.feed("one\r\ntwo\r\n");
        for (const char *seq : {"\x1b[?u", "\x1b[<u", "\x1b[<1u", "\x1b[>7u",
                                "\x1b[>4;0m", "\x1b[>0q", "\x1b[?1007$p"}) {
            s.feed(seq);
            QCOMPARE(s.cursorX(), 0);
            QCOMPARE(s.cursorY(), 2);
        }
    }

    void eraseCharactersClearsOldText() {
        VT100Screen s(20, 3);
        s.feed("old text here\r\x1b[8X");
        QCOMPARE(line(s, 0), QString("         here"));
        QCOMPARE(s.cursorX(), 0);
        s.feed("\x1b[999X");
        QCOMPARE(line(s, 0), QString());
    }

    void utf8SplitAcrossReads() {
        VT100Screen s(20, 3);
        for (char byte : QByteArray("\xe2\x94\x80x"))
            s.feed(QByteArray(1, byte));
        QCOMPARE(line(s, 0), QString(QChar(0x2500)) + "x");
        QCOMPARE(s.cursorX(), 2);
    }

    void altScreenRestoresShell() {
        VT100Screen s(20, 5);
        s.feed("$ codex\r\n");
        s.feed("\x1b[?1049h\x1b[2J\x1b[Hfull screen\r\n\n\n\n\n\n\n");
        QCOMPARE(s.historyTop(), 0);
        s.feed("\x1b[?1049l");
        QCOMPARE(line(s, 0), QString("$ codex"));
        QCOMPARE(line(s, 1), QString());
        QCOMPARE(s.cursorY(), 1);
        s.feed("\x1b[?1049l");   // a second leave is harmless
        QCOMPARE(line(s, 0), QString("$ codex"));
    }

    void resizeWhileInAltScreen() {
        VT100Screen s(20, 5);
        s.feed("shell\x1b[?1049h");
        s.resize(30, 8);
        s.feed("\x1b[8;30Hx\x1b[?1049l");
        QCOMPARE(line(s, 0), QString("shell"));
        QCOMPARE(s.display().size(), 8);
        QCOMPARE(s.display().at(7).size(), 30);
    }

    void eraseDisplayKeepsCursor() {
        VT100Screen s(20, 3);
        s.feed("a\r\nb\r\nc\r\nd\x1b[2J");
        QCOMPARE(s.cursorY(), 2);
        QCOMPARE(s.historyTop(), 1);
        s.feed("\x1b[3J");
        QCOMPARE(s.historyTop(), 0);
    }
};

QTEST_APPLESS_MAIN(Vt100Test)
#include "vt100_test.moc"
