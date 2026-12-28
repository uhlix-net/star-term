#pragma once
#include <QJsonObject>
#include <QProcess>
#include <QWidget>

class QLabel;
class QPushButton;
class QStackedLayout;
class QTimer;

// Linux counterpart of RdpPane: there is no ActiveX control, so FreeRDP
// (xfreerdp) draws into a native child window of this tab. Without X11 it
// falls back to a separate FreeRDP window.
// Same public interface as the Windows class so MainWindow treats both alike.
class RdpPane : public QWidget {
    Q_OBJECT
public:
    QString     name;
    QJsonObject lastStats;   // always empty: remote stats are Windows-only

    explicit RdpPane(const QJsonObject &session, QWidget *parent = nullptr);
    ~RdpPane() override;
    void disconnectRdp();
    void reconnect();

signals:
    void closeRequested();
    void statsReady(const QJsonObject &stats);

protected:
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void connectToHost();

private:
    bool promptForCredentials();
    void startFreeRdp(const QString &freerdp, bool ntlmOnly);
    void readOutput();
    void resizeRemoteWindow();
    QSize screenPixelSize() const;
    void showStatus(const QString &text, bool running);

    QProcess    *m_process   = nullptr;
    QStackedLayout *m_stack  = nullptr;
    QWidget     *m_statusPage = nullptr;
    QWidget     *m_screen    = nullptr;   // native window FreeRDP draws into
    QTimer      *m_resizeTimer = nullptr;
    QLabel      *m_status    = nullptr;
    QPushButton *m_reconnect = nullptr;
    QString      m_host;
    QString      m_user;
    QString      m_domain;
    int          m_port        = 3389;
    bool         m_initialized = false;
    QString      m_password;   // held only until it is handed to FreeRDP
    QString      m_output;     // tail of what FreeRDP printed
};
