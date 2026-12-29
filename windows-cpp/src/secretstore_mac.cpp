#include "secretstore.h"

#include <QUuid>

#include <Security/Security.h>

// Secrets live in the login Keychain. The session profile only holds a random
// reference to the Keychain item.

namespace {

const char PREFIX[] = "keychain:";

// Query for one Star Term item. The caller releases it.
CFMutableDictionaryRef itemQuery(const QByteArray &id) {
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(
        nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, CFSTR("net.uhlix.StarTerm"));
    CFStringRef account = CFStringCreateWithCString(nullptr, id.constData(), kCFStringEncodingUTF8);
    CFDictionarySetValue(q, kSecAttrAccount, account);
    CFRelease(account);
    return q;
}

QByteArray itemId(const QString &stored) {
    return stored.mid(sizeof(PREFIX) - 1).toLatin1();
}

} // namespace

bool SecretStore::available() {
    return true;
}

QString SecretStore::protect(const QString &plain) {
    if (plain.isEmpty()) return QString();

    const QByteArray id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
    const QByteArray bytes = plain.toUtf8();
    CFMutableDictionaryRef q = itemQuery(id);
    CFDataRef data = CFDataCreate(nullptr, reinterpret_cast<const UInt8 *>(bytes.constData()),
                                  bytes.size());
    CFDictionarySetValue(q, kSecValueData, data);
    CFDictionarySetValue(q, kSecAttrLabel, CFSTR("Star Term SSH key passphrase"));
    const OSStatus status = SecItemAdd(q, nullptr);
    CFRelease(data);
    CFRelease(q);
    // Keychain unavailable: store nothing rather than write it in the clear.
    return status == errSecSuccess ? QString::fromLatin1(PREFIX + id) : QString();
}

QString SecretStore::unprotect(const QString &stored) {
    if (!stored.startsWith(QLatin1String(PREFIX))) return QString();

    CFMutableDictionaryRef q = itemQuery(itemId(stored));
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFTypeRef result = nullptr;
    const OSStatus status = SecItemCopyMatching(q, &result);
    CFRelease(q);
    if (status != errSecSuccess || !result) return QString();

    CFDataRef data = static_cast<CFDataRef>(result);
    const QString secret = QString::fromUtf8(
        reinterpret_cast<const char *>(CFDataGetBytePtr(data)), CFDataGetLength(data));
    CFRelease(result);
    return secret;
}

void SecretStore::forget(const QString &stored) {
    if (!stored.startsWith(QLatin1String(PREFIX))) return;

    CFMutableDictionaryRef q = itemQuery(itemId(stored));
    SecItemDelete(q);
    CFRelease(q);
}
