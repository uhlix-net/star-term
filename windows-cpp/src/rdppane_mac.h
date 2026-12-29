#pragma once
#include <QJsonObject>
#include <QWidget>

class QLabel;
class QPushButton;
class QStackedLayout;
class RdpSession;
class RdpView;

// macOS counterpart of RdpPane: the remote screen is drawn in the tab by
// Star Term itself, using libfreerdp.
// Same public interface as the other platforms so MainWindow treats all alike.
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

private:
    void connectToHost();
    bool promptForCredentials();
    void showStatus(const QString &text, bool busy);

    QStackedLayout *m_stack      = nullptr;
    QWidget        *m_statusPage = nullptr;
    RdpView        *m_view       = nullptr;
    QLabel         *m_status     = nullptr;
    QPushButton    *m_reconnect  = nullptr;
    RdpSession     *m_session    = nullptr;
    QString         m_host;
    QString         m_user;
    QString         m_domain;
    QString         m_password;   // held only until the session has it
    int             m_port        = 3389;
    bool            m_initialized = false;
};
