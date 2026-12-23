#include "package-manager/verify.h"

#include <QCryptographicHash>
#include <QFile>
#include <QString>

#include <QChar>

bool PackageVerifier::matches(const std::string& path, const std::string& expectedSHA256) {
    if (expectedSHA256.size() != 64) {
        return false;
    }
    for (const char c : expectedSHA256) {
        const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!hex) {
            return false;
        }
    }
    QFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray digest = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex();
    return QString::fromLatin1(digest).compare(QString::fromStdString(expectedSHA256), Qt::CaseInsensitive) == 0;
}
