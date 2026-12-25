#include "secretstore.h"

#include <QUuid>

// libsecret's headers use "signals" as a struct member name.
#undef signals
#include <libsecret/secret.h>

// Secrets live in the desktop keyring (Secret Service). The session profile
// only holds a random reference to the keyring item.

namespace {

const char PREFIX[] = "keyring:";

const SecretSchema *schema() {
    static const SecretSchema s = {
        "net.uhlix.StarTerm", SECRET_SCHEMA_NONE,
        { { "id", SECRET_SCHEMA_ATTRIBUTE_STRING }, { nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING } },
        0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr
    };
    return &s;
}

} // namespace

bool SecretStore::available() {
    return true;
}

QString SecretStore::protect(const QString &plain) {
    if (plain.isEmpty()) return QString();

    const QByteArray id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
    GError *error = nullptr;
    const gboolean ok = secret_password_store_sync(
        schema(), SECRET_COLLECTION_DEFAULT, "Star Term SSH key passphrase",
        plain.toUtf8().constData(), nullptr, &error,
        "id", id.constData(), nullptr);
    if (error) g_error_free(error);
    // No keyring service: store nothing rather than write it in the clear.
    return ok ? QString::fromLatin1(PREFIX + id) : QString();
}

QString SecretStore::unprotect(const QString &stored) {
    if (!stored.startsWith(QLatin1String(PREFIX))) return QString();

    const QByteArray id = stored.mid(sizeof(PREFIX) - 1).toLatin1();
    GError *error = nullptr;
    gchar *secret = secret_password_lookup_sync(
        schema(), nullptr, &error, "id", id.constData(), nullptr);
    if (error) g_error_free(error);
    if (!secret) return QString();

    const QString result = QString::fromUtf8(secret);
    secret_password_free(secret);
    return result;
}

void SecretStore::forget(const QString &stored) {
    if (!stored.startsWith(QLatin1String(PREFIX))) return;

    const QByteArray id = stored.mid(sizeof(PREFIX) - 1).toLatin1();
    GError *error = nullptr;
    secret_password_clear_sync(schema(), nullptr, &error, "id", id.constData(), nullptr);
    if (error) g_error_free(error);
}
