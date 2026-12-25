#include "terminalwidget.h"

#include <QClipboard>
#include <QTest>

class CopyTest : public QObject {
    Q_OBJECT
private slots:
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
        auto ctrlC = [&] { QTest::keyClick(&terminal, Qt::Key_C, Qt::ControlModifier); };

        drag(first, last);
        QCOMPARE(clipboard->text(), QString("unchanged"));
        ctrlC();
        QCOMPARE(clipboard->text(), QString("hello"));
        QVERIFY(sent.isEmpty());

        QTest::mouseClick(&terminal, Qt::LeftButton, {}, first);
        ctrlC();
        QCOMPARE(sent, QByteArray(1, 3));

        terminal.setCopyOnSelect(true);
        clipboard->setText("unchanged");
        QTest::mouseClick(&terminal, Qt::LeftButton, {}, first);
        QCOMPARE(clipboard->text(), QString("unchanged"));
        drag(last, first);
        QCOMPARE(clipboard->text(), QString("hello"));
        ctrlC();
        QCOMPARE(sent, QByteArray(2, 3));
    }
};

QTEST_MAIN(CopyTest)
#include "copy_test.moc"
