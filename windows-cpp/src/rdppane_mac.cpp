#include "rdppane_mac.h"
#include "rdpsession_mac.h"

#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QStackedLayout>
#include <QTimer>
#include <QVBoxLayout>

#include <freerdp/input.h>
#include <freerdp/scancode.h>
#include <winpr/input.h>

namespace {

// macOS virtual key code to RDP scancode. 0 is a real key (A).
quint32 scancodeFor(quint32 macKey) {
    const DWORD vk = GetVirtualKeyCodeFromKeycode(macKey, WINPR_KEYCODE_TYPE_APPLE);
    return GetVirtualScanCodeFromVirtualKeyCode(vk, WINPR_KBD_TYPE_IBM_ENHANCED);
}

} // namespace

// The remote screen: painting, keyboard, mouse and size.
class RdpView : public QWidget {
public:
    explicit RdpView(QWidget *parent = nullptr) : QWidget(parent) {
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setAttribute(Qt::WA_InputMethodEnabled, false);
        setAttribute(Qt::WA_OpaquePaintEvent);
        // Resizing the remote desktop is slow, so wait for the drag to settle.
        m_resize.setSingleShot(true);
        m_resize.setInterval(300);
        connect(&m_resize, &QTimer::timeout, this, [this]() {
            if (m_session) m_session->requestSize(pixelSize(), scale());
        });
        connect(QGuiApplication::clipboard(), &QClipboard::dataChanged,
                this, [this]() { offerClipboard(); });
    }

    void attach(RdpSession *session) {
        m_session = session;
        m_held.clear();
        setCursor(Qt::ArrowCursor);
        offerClipboard();
        update();
    }

    void offerClipboard() {
        if (m_session) m_session->setLocalClipboard(QGuiApplication::clipboard()->text());
    }

    // Physical pixels, so text stays sharp on Retina screens.
    QSize pixelSize() const {
        const QSizeF s = QSizeF(size()) * devicePixelRatioF();
        return QSize(qBound(200, int(s.width()), 8192) & ~1,   // width must be even
                     qBound(200, int(s.height()), 8192));
    }
    int scale() const { return qBound(100, qRound(devicePixelRatioF() * 100), 500); }

protected:
    bool focusNextPrevChild(bool) override { return false; }   // Tab goes to the server

    bool event(QEvent *e) override {
        // Keys that would otherwise trigger shortcuts belong to the server,
        // except Command+Q, which stays with Star Term.
        if (e->type() == QEvent::ShortcutOverride) {
            auto *k = static_cast<QKeyEvent *>(e);
            if (!isQuit(k)) { e->accept(); return true; }
        }
        return QWidget::event(e);
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        if (!m_session) return;
        m_session->withFrame([&](const QImage &frame) {
            if (frame.isNull()) return;
            const QRectF to = target(frame.size());
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(to, frame);
        });
    }

    void resizeEvent(QResizeEvent *) override {
        if (m_session) m_resize.start();
    }

    void keyPressEvent(QKeyEvent *e) override {
        if (!m_session || isQuit(e)) { e->ignore(); return; }
        switch (e->key()) {
        // Command and Control both act as Ctrl, so Command+C copies remotely.
        case Qt::Key_Control:
        case Qt::Key_Meta:     press(RDP_SCANCODE_LCONTROL); return;
        case Qt::Key_Alt:      press(RDP_SCANCODE_LMENU);    return;
        case Qt::Key_Shift:    press(RDP_SCANCODE_LSHIFT);   return;
        case Qt::Key_CapsLock: tap(RDP_SCANCODE_CAPSLOCK);   return;
        default: break;
        }
        const quint32 code = scancodeFor(e->nativeVirtualKey());
        if (!code) return;
        if (e->modifiers() & Qt::ControlModifier) {
            tap(code);       // macOS sends no release while Command is down
        } else {
            press(code);
        }
    }

    void keyReleaseEvent(QKeyEvent *e) override {
        if (!m_session) { e->ignore(); return; }
        if (e->isAutoRepeat()) return;
        switch (e->key()) {
        case Qt::Key_Control:
        case Qt::Key_Meta:     release(RDP_SCANCODE_LCONTROL); return;
        case Qt::Key_Alt:      release(RDP_SCANCODE_LMENU);    return;
        case Qt::Key_Shift:    release(RDP_SCANCODE_LSHIFT);   return;
        case Qt::Key_CapsLock: tap(RDP_SCANCODE_CAPSLOCK);     return;
        default: break;
        }
        const quint32 code = scancodeFor(e->nativeVirtualKey());
        if (m_held.contains(code)) release(code);
    }

    void focusInEvent(QFocusEvent *e) override {
        QWidget::focusInEvent(e);
        if (!m_session) return;
        m_session->sendFocusIn(0);
        offerClipboard();
    }

    void focusOutEvent(QFocusEvent *e) override {
        QWidget::focusOutEvent(e);
        // Nothing may stay stuck down on the server, for example after Command+Tab.
        const QSet<quint32> held = m_held;
        for (quint32 code : held) release(code);
    }

    void mousePressEvent(QMouseEvent *e) override {
        setFocus();
        button(e, true);
    }
    void mouseReleaseEvent(QMouseEvent *e) override { button(e, false); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { button(e, true); }
    void mouseMoveEvent(QMouseEvent *e) override { mouse(PTR_FLAGS_MOVE, e->position()); }

    void wheelEvent(QWheelEvent *e) override {
        const QPoint delta = e->angleDelta();
        wheel(PTR_FLAGS_WHEEL, delta.y(), e->position());
        wheel(PTR_FLAGS_HWHEEL, -delta.x(), e->position());
        e->accept();
    }

private:
    static bool isQuit(const QKeyEvent *e) {
        return e->key() == Qt::Key_Q && e->modifiers() == Qt::ControlModifier;
    }

    void press(quint32 code)   { m_held.insert(code); m_session->sendKey(code, true); }
    void release(quint32 code) {
        m_held.remove(code);
        if (m_session) m_session->sendKey(code, false);
    }
    void tap(quint32 code) {
        m_session->sendKey(code, true);
        m_session->sendKey(code, false);
    }

    // Where the remote screen is drawn: scaled to fit, centred.
    QRectF target(const QSize &frame) const {
        const QSizeF s = QSizeF(frame).scaled(QSizeF(size()), Qt::KeepAspectRatio);
        return QRectF(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), s);
    }

    void mouse(quint16 flags, const QPointF &at) {
        if (!m_session) return;
        QSize frame;
        m_session->withFrame([&](const QImage &image) { frame = image.size(); });
        if (frame.isEmpty()) return;
        const QRectF to = target(frame);
        const int x = int((at.x() - to.x()) * frame.width() / to.width());
        const int y = int((at.y() - to.y()) * frame.height() / to.height());
        m_session->sendMouse(flags, qBound(0, x, frame.width() - 1),
                             qBound(0, y, frame.height() - 1));
    }

    void button(QMouseEvent *e, bool down) {
        quint16 flags = 0;
        if (e->button() == Qt::LeftButton)        flags = PTR_FLAGS_BUTTON1;
        else if (e->button() == Qt::RightButton)  flags = PTR_FLAGS_BUTTON2;
        else if (e->button() == Qt::MiddleButton) flags = PTR_FLAGS_BUTTON3;
        else return;
        mouse(flags | (down ? PTR_FLAGS_DOWN : 0), e->position());
    }

    // Rotation is a signed 9-bit number; large deltas go in several events.
    void wheel(quint16 axis, int delta, const QPointF &at) {
        while (delta != 0) {
            const int step = qBound(-255, delta, 255);
            delta -= step;
            mouse(axis | (step < 0 ? PTR_FLAGS_WHEEL_NEGATIVE | (0x100 + step) : step), at);
        }
    }

    QPointer<RdpSession> m_session;
    QSet<quint32>        m_held;
    QTimer               m_resize;
};

RdpPane::RdpPane(const QJsonObject &session, QWidget *parent)
    : QWidget(parent)
{
    name   = session.value("name").toString();
    m_host = session.value("host").toString();
    m_port = session.value("port").toInt(3389);
    m_user = session.value("username").toString();

    // FreeRDP takes the domain separately from "DOMAIN\user".
    const int sep = m_user.indexOf('\\');
    if (sep > 0) {
        m_domain = m_user.left(sep);
        m_user   = m_user.mid(sep + 1);
    }

    m_status = new QLabel;
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);

    m_reconnect = new QPushButton("Reconnect");
    auto *close = new QPushButton("Close");
    connect(m_reconnect, &QPushButton::clicked, this, &RdpPane::reconnect);
    connect(close, &QPushButton::clicked, this, &RdpPane::closeRequested);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    buttons->addWidget(m_reconnect);
    buttons->addWidget(close);
    buttons->addStretch();

    m_statusPage = new QWidget;
    auto *layout = new QVBoxLayout(m_statusPage);
    layout->addStretch();
    layout->addWidget(m_status);
    layout->addLayout(buttons);
    layout->addStretch();

    m_view = new RdpView;
    m_stack = new QStackedLayout(this);
    m_stack->addWidget(m_statusPage);
    m_stack->addWidget(m_view);
}

RdpPane::~RdpPane()
{
    disconnectRdp();
}

void RdpPane::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_initialized) {
        m_initialized = true;
        QTimer::singleShot(0, this, &RdpPane::connectToHost);
    }
}

void RdpPane::showStatus(const QString &text, bool busy)
{
    m_status->setText(text);
    m_reconnect->setEnabled(!busy);
    m_stack->setCurrentWidget(m_statusPage);
}

bool RdpPane::promptForCredentials()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QString("Connect to %1").arg(m_host));
    auto *form = new QFormLayout(&dlg);
    auto *userEdit = new QLineEdit(
        m_domain.isEmpty() ? m_user : QString("%1\\%2").arg(m_domain, m_user), &dlg);
    auto *passEdit = new QLineEdit(&dlg);
    passEdit->setEchoMode(QLineEdit::Password);
    form->addRow("Username:", userEdit);
    form->addRow("Password:", passEdit);
    auto *btns = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    QPushButton *ok = btns->button(QDialogButtonBox::Ok);
    auto update = [ok, userEdit, passEdit]() {
        const QString user = userEdit->text().trimmed();
        ok->setEnabled(!user.isEmpty() && !user.endsWith('\\') && !passEdit->text().isEmpty());
    };
    connect(userEdit, &QLineEdit::textChanged, &dlg, update);
    connect(passEdit, &QLineEdit::textChanged, &dlg, update);
    update();
    if (!userEdit->text().isEmpty()) passEdit->setFocus();

    if (dlg.exec() != QDialog::Accepted) return false;

    const QString entered = userEdit->text().trimmed();
    const int sep = entered.indexOf('\\');
    m_domain = sep > 0 ? entered.left(sep) : QString();
    m_user   = sep > 0 ? entered.mid(sep + 1) : entered;
    m_password = passEdit->text();
    return true;
}

void RdpPane::connectToHost()
{
    if (m_session) return;
    if (!promptForCredentials()) {
        showStatus(QString("Not connected to %1.").arg(m_host), false);
        return;
    }
    showStatus(QString("Connecting to %1...").arg(m_host), true);

    RdpSession::Options options;
    options.host = m_host;
    options.port = m_port;
    options.user = m_user;
    options.domain = m_domain;
    options.password = m_password;
    options.size = m_view->pixelSize();
    options.scale = m_view->scale();
    m_password.clear();

    RdpSession *session = m_session = new RdpSession(options, this);
    connect(session, &RdpSession::established, this, [this, session]() {
        if (session != m_session) return;
        m_stack->setCurrentWidget(m_view);
        m_view->attach(session);
        if (isVisible()) m_view->setFocus();
    });
    connect(session, &RdpSession::frameChanged, m_view, [this]() { m_view->update(); });
    connect(session, &RdpSession::pointerChanged, m_view,
            [this](const QImage &image, const QPoint &hotspot, bool hidden) {
        if (image.isNull())
            m_view->setCursor(hidden ? Qt::BlankCursor : Qt::ArrowCursor);
        else
            m_view->setCursor(QCursor(QPixmap::fromImage(image), hotspot.x(), hotspot.y()));
    });
    connect(session, &RdpSession::remoteClipboard, this, [](const QString &text) {
        QGuiApplication::clipboard()->setText(text);
    });
    connect(session, &RdpSession::ended, this, [this, session](const QString &message) {
        if (session != m_session) return;
        disconnectRdp();
        QString text = QString("Disconnected from %1.").arg(m_host);
        if (!message.isEmpty()) text += "\n" + message;
        showStatus(text, false);
    });
    session->start();
}

void RdpPane::disconnectRdp()
{
    if (!m_session) return;
    RdpSession *session = m_session;
    m_session = nullptr;
    m_view->attach(nullptr);
    session->disconnect(this);
    session->disconnect(m_view);
    delete session;          // aborts and joins the thread
    m_stack->setCurrentWidget(m_statusPage);
    m_reconnect->setEnabled(true);
}

void RdpPane::reconnect()
{
    disconnectRdp();
    connectToHost();
}
