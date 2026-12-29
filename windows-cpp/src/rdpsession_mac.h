#pragma once
#include <QImage>
#include <QMutex>
#include <QSize>
#include <QThread>

#include <functional>
#include <vector>

struct StarRdpContext;

// One Remote Desktop connection made with libfreerdp, run on its own thread.
// The widget reads the screen with withFrame() and everything it sends is
// queued to the thread.
class RdpSession : public QThread {
    Q_OBJECT
public:
    struct Options {
        QString host, user, domain, password;
        int     port  = 3389;
        QSize   size;            // physical pixels
        int     scale = 100;     // remote desktop scaling, percent
    };

    explicit RdpSession(const Options &options, QObject *parent = nullptr);
    ~RdpSession() override;      // disconnects and waits

    void withFrame(const std::function<void(const QImage &)> &use);
    void sendKey(quint32 scancode, bool down);
    void sendMouse(quint16 flags, int x, int y);
    void sendFocusIn(quint16 lockFlags);
    void requestSize(const QSize &size, int scale);
    void setLocalClipboard(const QString &text);

signals:
    void established();
    void frameChanged();
    // A null image means the default pointer, or none if `hidden`.
    void pointerChanged(const QImage &image, const QPoint &hotspot, bool hidden);
    void remoteClipboard(const QString &text);
    void ended(const QString &message);

protected:
    void run() override;

private:
    friend struct RdpCallbacks;
    void post(std::function<void()> job);
    void runJobs();

    StarRdpContext *m_context = nullptr;
    void           *m_wake    = nullptr;   // WinPR event: jobs are waiting

    QMutex m_frameMutex;
    QImage m_frame;

    QMutex m_jobMutex;
    std::vector<std::function<void()>> m_jobs;

    QMutex  m_clipMutex;
    QString m_localClip;

    // Touched only by the session thread.
    QSize m_wantedSize;
    int   m_wantedScale = 100;
    bool  m_connected   = false;
    bool  m_certChanged = false;
};
