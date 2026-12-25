#pragma once
#include "terminalsession.h"

#include <QMutex>

#include <atomic>

// -----------------------------------------------------------------------
// The user's login shell on a Unix pseudo-terminal (Linux counterpart of
// the Windows WSL session).
// -----------------------------------------------------------------------
class LocalSession : public TerminalSession {
    Q_OBJECT
public:
    explicit LocalSession(int cols = 80, int rows = 24, QObject *parent = nullptr);
    ~LocalSession() override;

    void send(const QByteArray &data) override;
    void resize(int cols, int rows) override;
    void stop() override;

protected:
    void run() override;

private:
    int               m_cols;
    int               m_rows;
    std::atomic<bool> m_stop { false };
    QMutex            m_mutex;      // guards m_master and the window size
    int               m_master = -1;
};
