#include "updatechecker.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <QVersionNumber>

static const char *RELEASES_URL =
    "https://api.github.com/repos/uhlix-net/star-term/releases/latest";

UpdateChecker::UpdateChecker(const QString &currentVersion, QObject *parent)
    : QObject(parent)
    , m_currentVersion(currentVersion)
    , m_nam(new QNetworkAccessManager(this))
{
    connect(m_nam, &QNetworkAccessManager::finished,
            this,  &UpdateChecker::onReply);
}

void UpdateChecker::checkAsync() {
    QNetworkRequest req;
    req.setUrl(QUrl(QString::fromLatin1(RELEASES_URL)));
    req.setRawHeader("User-Agent", "star-term-update-check");
    m_nam->get(req);
}

void UpdateChecker::onReply(QNetworkReply *reply) {
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        emit checkFinished(false, QString(), QString(), QString());
        return;
    }

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        emit checkFinished(false, QString(), QString(), QString());
        return;
    }

    QJsonObject obj = doc.object();
    QString tagName    = obj.value("tag_name").toString();
    QString releaseUrl = obj.value("html_url").toString();

    // Only Windows installs updates itself; other platforms get the release page.
    QString downloadUrl;
#ifdef Q_OS_WIN
    for (const auto &asset : obj.value("assets").toArray()) {
        QString name = asset.toObject().value("name").toString();
        if (name.endsWith(".exe", Qt::CaseInsensitive)) {
            downloadUrl = asset.toObject().value("browser_download_url").toString();
            break;
        }
    }
#endif

    if (tagName.isEmpty()) {
        emit checkFinished(false, QString(), QString(), QString());
        return;
    }

    bool newer = cmpVersion(tagName, m_currentVersion) > 0;
    if (newer)
        emit updateAvailable(tagName, releaseUrl, downloadUrl);
    emit checkFinished(newer, tagName, releaseUrl, downloadUrl);
}

// Returns >0 if a is newer than b, 0 if equal, <0 if older.
int UpdateChecker::cmpVersion(const QString &a, const QString &b) {
    static const QRegularExpression version(
        R"(^[vV]?([0-9]+(?:[.][0-9]+)*)(?:-?rc([0-9]+))?$)",
        QRegularExpression::CaseInsensitiveOption);
    const auto left = version.match(a), right = version.match(b);
    if (!left.hasMatch() || !right.hasMatch()) return 0;
    const int base = QVersionNumber::compare(
        QVersionNumber::fromString(left.captured(1)).normalized(),
        QVersionNumber::fromString(right.captured(1)).normalized());
    if (base) return base;
    // A final release supersedes all its release candidates.
    if (left.captured(2).isEmpty() != right.captured(2).isEmpty())
        return left.captured(2).isEmpty() ? 1 : -1;
    return left.captured(2).toInt() - right.captured(2).toInt();
}
