#ifndef PPW_CLIENT_APPLICATION_UPDATER_H
#define PPW_CLIENT_APPLICATION_UPDATER_H

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUrl>

#include <filesystem>

// El paquete de este sistema dentro de un release de GitHub.
struct UpdateAsset {
    QUrl url;
    QString name;
    QByteArray sha256; // hexadecimal

    bool valid() const { return url.isValid() && sha256.size() == 64; }
};

inline QString updatePackageName() {
#if defined(Q_OS_WIN)
    return QStringLiteral("PokemonPrivateWorlds-Setup.exe");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("PokemonPrivateWorlds.dmg");
#else
    return QStringLiteral("PokemonPrivateWorlds-x86_64.AppImage");
#endif
}

// En Linux solo se puede reemplazar una AppImage, no una compilación propia.
inline bool canSelfUpdate() {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return true;
#else
    return !qEnvironmentVariable("APPIMAGE").isEmpty();
#endif
}

// Sin el hash que publica GitHub, o fuera de GitHub, no se descarga nada.
inline UpdateAsset findUpdateAsset(const QJsonObject& release) {
    for (const auto& value : release.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject asset = value.toObject();
        if (asset.value(QStringLiteral("name")).toString() != updatePackageName()) continue;
        const QString digest = asset.value(QStringLiteral("digest")).toString();
        const QString url = asset.value(QStringLiteral("browser_download_url")).toString();
        if (!digest.startsWith(QStringLiteral("sha256:")) ||
            !url.startsWith(QStringLiteral("https://github.com/MValentne/pokemon-private-worlds/releases/download/"))) {
            return {};
        }
        return {QUrl(url), updatePackageName(), digest.mid(7).toLatin1().toLower()};
    }
    return {};
}

// Escribe el paquete en `path` solo si coincide con su hash; lo deja ejecutable.
// El reemplazo es de una vez: si algo falla, el archivo anterior queda intacto.
inline bool writeUpdate(const QByteArray& data, const UpdateAsset& asset, const QString& path) {
    if (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() != asset.sha256) return false;
    const QString partial = path + QStringLiteral(".new");
    QFile file(partial);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    const bool written = file.write(data) == data.size() && file.flush();
    file.close();
    file.setPermissions(file.permissions() | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
    std::error_code error;
    if (written) {
        std::filesystem::rename(std::filesystem::u8path(partial.toStdString()),
                                std::filesystem::u8path(path.toStdString()), error);
    }
    if (!written || error) {
        QFile::remove(partial);
        return false;
    }
    return true;
}

#endif
