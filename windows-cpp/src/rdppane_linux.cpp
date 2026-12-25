#include "rdppane_linux.h"
#include "debug.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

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

    auto *layout = new QVBoxLayout(this);
    layout->addStretch();
    layout->addWidget(m_status);
    layout->addLayout(buttons);
    layout->addStretch();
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

void RdpPane::showStatus(const QString &text, bool running)
{
    m_status->setText(text);
    m_reconnect->setEnabled(!running);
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
    if (m_process) return;

    const QString freerdp = QStandardPaths::findExecutable("xfreerdp");
    if (freerdp.isEmpty()) {
        showStatus("FreeRDP is not installed. Install it with: sudo dnf install freerdp", false);
        return;
    }
    if (!promptForCredentials()) {
        showStatus(QString("Not connected to %1.").arg(m_host), false);
        return;
    }

    // The password goes over stdin so it never appears in the process list.
    // /d: is always given, otherwise FreeRDP would prompt for a domain and
    // read the password as the answer.
    const QString server = m_host.contains(':') ? QString("[%1]").arg(m_host) : m_host;
    const QStringList args {
        QString("/v:%1:%2").arg(server).arg(m_port),
        "/u:" + m_user,
        "/d:" + m_domain,
        "/from-stdin",
        "/cert:tofu",
        "/dynamic-resolution",
        "+clipboard",
        "/title:" + (name.isEmpty() ? m_host : name),
    };

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, [this]() {
        debugLog("RDP: " + QString::fromLocal8Bit(m_process->readAll()).trimmed());
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        debugLog(QString("RDP: xfreerdp exited with code %1").arg(code));
        m_process->deleteLater();
        m_process = nullptr;
        showStatus(QString("Disconnected from %1 (FreeRDP exit code %2).")
                       .arg(m_host).arg(code), false);
    });

    m_process->start(freerdp, args);
    if (!m_process->waitForStarted(5000)) {
        showStatus("Could not start FreeRDP: " + m_process->errorString(), false);
        delete m_process;
        m_process = nullptr;
        m_password.clear();
        return;
    }
    m_process->write(m_password.toUtf8() + '\n');
    m_process->closeWriteChannel();
    m_password.clear();
    showStatus(QString("Remote Desktop session to %1 is open in its own window.").arg(m_host),
               true);
}

void RdpPane::disconnectRdp()
{
    if (!m_process) return;
    m_process->disconnect(this);
    m_process->terminate();
    if (!m_process->waitForFinished(2000)) m_process->kill();
    delete m_process;
    m_process = nullptr;
}

void RdpPane::reconnect()
{
    disconnectRdp();
    connectToHost();
}
