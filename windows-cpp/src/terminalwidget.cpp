#include "terminalwidget.h"
#include "colors.h"
#include "starship.h"
#include <QPaintEvent>

#include <QApplication>
#include <QClipboard>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSizePolicy>
#include <QWheelEvent>

// Mapping of Qt keys to terminal escape sequences (mirrors SPECIAL_KEYS in Python)
static QByteArray specialKey(int key) {
    switch (key) {
    case Qt::Key_Return:   return "\r";
    case Qt::Key_Enter:    return "\r";
    case Qt::Key_Backspace:return "\x7f";
    case Qt::Key_Tab:      return "\t";
    case Qt::Key_Escape:   return "\x1b";
    case Qt::Key_Up:       return "\x1b[A";
    case Qt::Key_Down:     return "\x1b[B";
    case Qt::Key_Right:    return "\x1b[C";
    case Qt::Key_Left:     return "\x1b[D";
    case Qt::Key_Home:     return "\x1b[H";
    case Qt::Key_End:      return "\x1b[F";
    case Qt::Key_Delete:   return "\x1b[3~";
    case Qt::Key_PageUp:   return "\x1b[5~";
    case Qt::Key_PageDown: return "\x1b[6~";
    default: return QByteArray();
    }
}

TerminalWidget::TerminalWidget(int cols, int rows,
    const QString &fontFamily, int fontSize,
    const QString &cursorStyle, QWidget *parent)
    : QWidget(parent)
    , m_screen(cols, rows, HISTORY_LINES)
    , m_cursorStyle(cursorStyle)
{
    m_shipTimer.setInterval(50);
    connect(&m_shipTimer, &QTimer::timeout, this, [this] {
        m_shipAngle += .05 * m_shipTimer.interval() / 1000.;
        update(shipBounds());
    });
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_scrollbar = new QScrollBar(Qt::Vertical, this);
    connect(m_scrollbar, &QScrollBar::valueChanged,
            this, &TerminalWidget::onScrollbarChanged);

    setFont_(fontFamily, fontSize);
    updateScrollbar();
}

// -----------------------------------------------------------------------
// Font
// -----------------------------------------------------------------------
void TerminalWidget::setFont_(const QString &fontFamily, int fontSize) {
    m_font = QFont(fontFamily, fontSize);
    m_font.setStyleHint(QFont::Monospace);
    setFont(m_font);

    QFontMetrics fm(m_font);
    m_charWidth  = fm.horizontalAdvance('M');
    m_charHeight = fm.height();
    m_scrollbarWidth = m_scrollbar->sizeHint().width();

    setMinimumSize(
        m_charWidth  * MIN_COLS + 2 * PADDING + m_scrollbarWidth,
        m_charHeight * MIN_ROWS + 2 * PADDING
    );
}

QSize TerminalWidget::sizeHint() const {
    return QSize(
        m_charWidth  * m_screen.cols() + 2 * PADDING + m_scrollbarWidth,
        m_charHeight * m_screen.rows() + 2 * PADDING
    );
}

void TerminalWidget::applySettings(const QString &fontFamily, int fontSize, const QString &cursorStyle) {
    m_cursorStyle = cursorStyle;
    setFont_(fontFamily, fontSize);
    int cols = std::max(1, (width()  - 2 * PADDING - m_scrollbarWidth) / m_charWidth);
    int rows = std::max(1, (height() - 2 * PADDING) / m_charHeight);
    if (cols != m_screen.cols() || rows != m_screen.rows()) {
        m_screen.resize(cols, rows);
        emit sizeChanged(cols, rows);
    }
    updateScrollbar();
    update();
}

// -----------------------------------------------------------------------
// Feed
// -----------------------------------------------------------------------
void TerminalWidget::feed(const QByteArray &data) {
    m_screen.feed(data);
    updateScrollbar();
    update();
}

// -----------------------------------------------------------------------
// Resize event
// -----------------------------------------------------------------------
void TerminalWidget::resizeEvent(QResizeEvent *event) {
    m_scrollbar->setGeometry(
        width() - m_scrollbarWidth, 0, m_scrollbarWidth, height()
    );

    int cols = std::max(1, (width()  - 2 * PADDING - m_scrollbarWidth) / m_charWidth);
    int rows = std::max(1, (height() - 2 * PADDING) / m_charHeight);
    if (cols != m_screen.cols() || rows != m_screen.rows()) {
        m_screen.resize(cols, rows);
        updateScrollbar();
        emit sizeChanged(cols, rows);
    }
    update();
    QWidget::resizeEvent(event);
}

// -----------------------------------------------------------------------
// Scrollbar
// -----------------------------------------------------------------------
void TerminalWidget::updateScrollbar() {
    int histTop   = m_screen.historyTop();
    int total     = m_screen.historyTotal();
    int pageStep  = std::max(1, m_screen.rows());

    m_scrollbar->blockSignals(true);
    m_scrollbar->setRange(0, total - m_screen.rows()); // max scroll
    m_scrollbar->setPageStep(pageStep);
    // value = 0 means at top, value = max means at bottom (live)
    int maxVal = std::max(0, total - m_screen.rows());
    m_scrollbar->setValue(maxVal - m_screen.scrollOffset());
    m_scrollbar->blockSignals(false);
}

void TerminalWidget::onScrollbarChanged(int value) {
    int total  = m_screen.historyTotal();
    int maxVal = std::max(0, total - m_screen.rows());
    int wantedOffset = maxVal - value;
    int curOffset    = m_screen.scrollOffset();
    int diff = wantedOffset - curOffset;
    if (diff > 0) m_screen.scrollBack(diff);
    else if (diff < 0) m_screen.scrollForward(-diff);
    update();
}

void TerminalWidget::scrollLines(int lines) {
    if (lines < 0) m_screen.scrollBack(-lines);
    else if (lines > 0) m_screen.scrollForward(lines);
    updateScrollbar();
    update();
}

// -----------------------------------------------------------------------
// Wheel event
// -----------------------------------------------------------------------
void TerminalWidget::wheelEvent(QWheelEvent *event) {
    int steps = event->angleDelta().y() / 120;
    if (steps) scrollLines(-steps);
    event->accept();
}

void TerminalWidget::mousePressEvent(QMouseEvent *event) {
    setFocus();
    if (event->button() == Qt::LeftButton) {
        auto [col, row] = cellFromPos(event->pos());
        m_selAnchorRow = row;
        m_selAnchorCol = col;
        m_selEndRow    = row;
        m_selEndCol    = col;
        m_selecting    = true;
        m_selActive    = false;
        update();
    } else if (event->button() == Qt::RightButton && m_copyOnSelect) {
        // Selecting already copied, so right-click only has to paste.
        paste();
    } else if (event->button() == Qt::RightButton) {
        QMenu menu(this);
        QAction *copyAct  = menu.addAction("Copy");
        QAction *pasteAct = menu.addAction("Paste");
        copyAct->setEnabled(m_selActive);
        QAction *chosen = menu.exec(mapToGlobal(event->pos()));
        if (chosen == copyAct) {
            QApplication::clipboard()->setText(selectedText());
        } else if (chosen == pasteAct) {
            paste();
        }
    }
    QWidget::mousePressEvent(event);
}

void TerminalWidget::mouseMoveEvent(QMouseEvent *event) {
    if (m_selecting && (event->buttons() & Qt::LeftButton)) {
        auto [col, row] = cellFromPos(event->pos());
        if (col != m_selEndCol || row != m_selEndRow) {
            m_selEndRow = row;
            m_selEndCol = col;
            m_selActive = true;
            update();
        }
    }
    QWidget::mouseMoveEvent(event);
}

void TerminalWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && m_selecting) {
        m_selecting = false;
        // A zero-size drag (just a click) is not a selection
        if (m_selAnchorRow == m_selEndRow && m_selAnchorCol == m_selEndCol)
            m_selActive = false;
        else if (m_copyOnSelect && m_selActive)
            QApplication::clipboard()->setText(selectedText());
        update();
    }
    QWidget::mouseReleaseEvent(event);
}

QPair<int,int> TerminalWidget::cellFromPos(const QPoint &pos) const {
    int col = (pos.x() - PADDING) / m_charWidth;
    int row = (pos.y() - PADDING) / m_charHeight;
    col = qBound(0, col, m_screen.cols() - 1);
    row = qBound(0, row, m_screen.rows() - 1);
    return {col, row};
}

bool TerminalWidget::cellInSelection(int col, int row) const {
    if (!m_selActive) return false;

    // Normalise anchor vs end into (sr,sc) → (er,ec) top-to-bottom order
    int sr = m_selAnchorRow, sc = m_selAnchorCol;
    int er = m_selEndRow,    ec = m_selEndCol;
    if (sr > er || (sr == er && sc > ec)) {
        std::swap(sr, er);
        std::swap(sc, ec);
    }

    if (row < sr || row > er) return false;
    if (row == sr && col < sc) return false;
    if (row == er && col > ec) return false;
    return true;
}

QString TerminalWidget::selectedText() const {
    if (!m_selActive) return {};

    int sr = m_selAnchorRow, sc = m_selAnchorCol;
    int er = m_selEndRow,    ec = m_selEndCol;
    if (sr > er || (sr == er && sc > ec)) {
        std::swap(sr, er);
        std::swap(sc, ec);
    }

    int offset   = m_screen.scrollOffset();
    int absStart = m_screen.historyTop() - offset;

    QString text;
    for (int y = sr; y <= er; ++y) {
        int startC = (y == sr) ? sc : 0;
        int endC   = (y == er) ? ec : m_screen.cols() - 1;
        QString line;
        for (int x = startC; x <= endC; ++x) {
            Cell cell = (offset > 0)
                ? m_screen.historyCell(x, absStart + y)
                : m_screen.cellAt(x, y);
            line += cell.ch;
        }
        while (line.endsWith(' ')) line.chop(1);
        if (y < er) text += line + '\n';
        else        text += line;
    }
    return text;
}

void TerminalWidget::paste() {
    const QString text = QApplication::clipboard()->text();
    if (!text.isEmpty()) emit dataToSend(text.toUtf8());
}

void TerminalWidget::clearSelection() {
    m_selActive = false;
    m_selecting = false;
    update();
}

// -----------------------------------------------------------------------
// focusNextPrevChild override (critical for Tab to reach shell)
// -----------------------------------------------------------------------
bool TerminalWidget::focusNextPrevChild(bool /*next*/) {
    return false;
}

void TerminalWidget::applyPreferences(const QJsonObject &settings) {
    m_copyOnSelect = settings.value("copy_on_select").toBool();
    m_uhlix = settings.value("theme").toString("uhlix") == "uhlix";
    m_showShip = m_uhlix && settings.value("uhlix_show_ship").toBool(true);
    m_shipBrightness = qBound(1, settings.value("uhlix_ship_brightness")
                                    .toInt(defaultShipBrightness), 100);
    m_rotateShip = m_showShip && settings.value("uhlix_rotate_ship").toBool(true);
    updateShipTimer();
    update();
}

void TerminalWidget::updateShipTimer() {
    if (m_rotateShip && isVisible()) m_shipTimer.start();
    else m_shipTimer.stop();
}

void TerminalWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    updateShipTimer();
}

void TerminalWidget::hideEvent(QHideEvent *event) {
    m_shipTimer.stop();
    QWidget::hideEvent(event);
}

QRect TerminalWidget::shipBounds() const {
    const int usableWidth = width() - m_scrollbarWidth;
    const int w = usableWidth * 9 / 10;
    const int h = qMin(height(), w * 26 / 34);
    return QRect((usableWidth-w)/2, (height()-h)/2, w, h);
}

void TerminalWidget::paintEvent(QPaintEvent *event) {
    QPainter painter(this);
    // Respect explicit terminal color schemes, including light backgrounds.
    const bool useUhlixColors = m_uhlix && activeTerminalTheme == "Default";
    const QString background = useUhlixColors ? QStringLiteral("#0b111b") : DEFAULT_BG;
    const QString foreground = useUhlixColors ? QStringLiteral("#f3f6f9") : DEFAULT_FG;
    painter.fillRect(rect(), QColor(background));
    if (m_showShip && event->rect().intersects(shipBounds()))
        drawStarship(painter, shipBounds(), m_shipAngle, QColor(background), m_shipBrightness);
    painter.setFont(m_font);
    int ascent = painter.fontMetrics().ascent();

    int histTop = m_screen.historyTop();
    int offset  = m_screen.scrollOffset();

    // When scrolled back, compute the absolute start row in history+screen space
    int absStart = histTop - offset;  // first abs row to show

    const QRect dirty = event->rect();
    const int x0 = qMax(0, (dirty.left()-PADDING)/m_charWidth - 1);
    const int x1 = qMin(m_screen.cols(), (dirty.right()-PADDING)/m_charWidth + 2);
    for (int y = 0; y < m_screen.rows(); ++y) {
        const int top = PADDING + y*m_charHeight;
        if (top + m_charHeight < dirty.top() || top > dirty.bottom()) continue;
        int absY = absStart + y;
        for (int x = x0; x < x1; ++x) {
            Cell cell;
            if (offset > 0) {
                cell = m_screen.historyCell(x, absY);
            } else {
                cell = m_screen.cellAt(x, y);
            }

            if (cell.ch == ' ' && cell.bg == "default" && !cell.reverse)
                continue;

            QString fgColor = paletteColor(cell.fg);
            if (fgColor.isEmpty()) fgColor = cell.fg.startsWith('#') ? cell.fg : foreground;
            QString bgColor = paletteColor(cell.bg);
            if (bgColor.isEmpty()) bgColor = cell.bg.startsWith('#') ? cell.bg : background;

            bool selected = cellInSelection(x, y);
            if (selected) std::swap(fgColor, bgColor);
            else if (cell.reverse) std::swap(fgColor, bgColor);

            int px = PADDING + x * m_charWidth;
            int py = PADDING + y * m_charHeight;

            if (selected || cell.reverse || cell.bg != "default")
                painter.fillRect(px, py, m_charWidth, m_charHeight, QColor(bgColor));

            if (cell.ch != ' ') {
                QFont f = m_font;
                if (cell.bold) f.setBold(true);
                painter.setFont(f);
                painter.setPen(QColor(fgColor));
                painter.drawText(px, py + ascent, QString(cell.ch));
                painter.setFont(m_font);
            }
        }
    }

    // Draw cursor only in live view
    if (offset == 0 && !m_screen.cursorHidden()) {
        int cx = PADDING + m_screen.cursorX() * m_charWidth;
        int cy = PADDING + m_screen.cursorY() * m_charHeight;

        if (m_cursorStyle == "block") {
            painter.fillRect(cx, cy, m_charWidth, m_charHeight, QColor(foreground));
            Cell cursorCell = m_screen.cellAt(m_screen.cursorX(), m_screen.cursorY());
            if (cursorCell.ch != ' ') {
                painter.setPen(QColor(background));
                painter.drawText(cx, cy + ascent, QString(cursorCell.ch));
            }
        } else {
            int underlineH = std::max(2, m_charHeight / 12);
            painter.fillRect(
                cx, cy + m_charHeight - underlineH,
                m_charWidth, underlineH,
                QColor(foreground)
            );
        }
    }
}

// -----------------------------------------------------------------------
// Key press
// -----------------------------------------------------------------------
void TerminalWidget::keyPressEvent(QKeyEvent *event) {
    int key = event->key();
    Qt::KeyboardModifiers mods = event->modifiers();

    // Modifier presses arrive before the shortcut and must preserve the selection.
    if (key == Qt::Key_Control || key == Qt::Key_Shift ||
        key == Qt::Key_Alt || key == Qt::Key_Meta) {
        event->ignore();
        return;
    }

#ifdef Q_OS_MACOS
    // Qt reports Command as ControlModifier and the Control key as
    // MetaModifier. Command is for copy and paste; Control goes to the shell.
    if (mods & Qt::ControlModifier) {
        if (key == Qt::Key_V) {
            paste();
        } else if (key == Qt::Key_C && (mods & Qt::ShiftModifier)) {
            QApplication::clipboard()->setText(m_screen.display().join('\n'));
        } else if (key == Qt::Key_C && m_selActive) {
            QApplication::clipboard()->setText(selectedText());
        } else {
            event->ignore();
            return;
        }
        event->accept();
        return;
    }
#endif

    // Scrollback paging: Shift+PageUp / Shift+PageDown
    if (key == Qt::Key_PageUp && (mods & Qt::ShiftModifier)) {
        scrollLines(-m_screen.rows());
        event->accept();
        return;
    }
    if (key == Qt::Key_PageDown && (mods & Qt::ShiftModifier)) {
        scrollLines(m_screen.rows());
        event->accept();
        return;
    }

    // Paste: Shift+Insert, Ctrl+Shift+V, and Ctrl+V in "Press Ctrl+C" mode
    if ((key == Qt::Key_Insert && (mods & Qt::ShiftModifier)) ||
        (key == Qt::Key_V && (mods & Qt::ControlModifier) && (mods & Qt::ShiftModifier)) ||
        (!m_copyOnSelect && key == Qt::Key_V && mods == Qt::ControlModifier)) {
        paste();
        event->accept();
        return;
    }

    if (!m_copyOnSelect && m_selActive && key == Qt::Key_C && mods == Qt::ControlModifier) {
        QApplication::clipboard()->setText(selectedText());
        event->accept();
        return;
    }

    // Copy: Ctrl+Shift+C
    if (key == Qt::Key_C && (mods & Qt::ControlModifier) && (mods & Qt::ShiftModifier)) {
        QApplication::clipboard()->setText(m_screen.display().join('\n'));
        event->accept();
        return;
    }

    clearSelection();

    QByteArray data = keyToBytes(event);
    if (!data.isEmpty()) emit dataToSend(data);
    event->accept();
}

QByteArray TerminalWidget::keyToBytes(QKeyEvent *event) {
    int key = event->key();
    Qt::KeyboardModifiers mods = event->modifiers();
    QString text = event->text();

    QByteArray special = specialKey(key);
    if (!special.isEmpty()) return special;

    // Ctrl+A..Z → \x01..\x1a
#ifdef Q_OS_MACOS
    const Qt::KeyboardModifier ctrl = Qt::MetaModifier;
#else
    const Qt::KeyboardModifier ctrl = Qt::ControlModifier;
#endif
    if ((mods & ctrl) && key >= Qt::Key_A && key <= Qt::Key_Z) {
        return QByteArray(1, static_cast<char>(key - Qt::Key_A + 1));
    }

    if (!text.isEmpty()) return text.toUtf8();
    return QByteArray();
}
