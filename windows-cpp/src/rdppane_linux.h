#pragma once
#include <QJsonObject>
#include <QProcess>
#include <QWidget>

class QLabel;
class QPushButton;

// Linux counterpart of RdpPane: there is no ActiveX control, so the session
// runs in a FreeRDP (xfreerdp) window and this tab shows and controls it.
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

private slots:
    void connectToHost();

private:
    bool promptForCredentials();
    void showStatus(const QString &text, bool running);

    QProcess    *m_process   = nullptr;
    QLabel      *m_status    = nullptr;
    QPushButton *m_reconnect = nullptr;
    QString      m_host;
    QString      m_user;
    QString      m_domain;
    int          m_port        = 3389;
    bool         m_initialized = false;
    QString      m_password;   // held only until it is handed to FreeRDP
};
