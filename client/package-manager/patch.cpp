#include "package-manager/patch.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <array>

namespace {

// Un cartucho GBA no pasa de 32 MiB; el margen cubre parches inusuales sin
// permitir que un tamaño declarado malicioso agote la memoria.
constexpr qint64 kMaxFileBytes = 128ll << 20;
constexpr int kFooterBytes = 12;

bool readBounded(const QString& path, QByteArray& data) {
    QFile file(path);
    if (!QFileInfo(path).isFile() || file.size() > kMaxFileBytes || !file.open(QIODevice::ReadOnly)) return false;
    data = file.readAll();
    return file.error() == QFileDevice::NoError;
}

bool hasSHA256(const QByteArray& data, const std::string& expected) {
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() ==
           QByteArray::fromStdString(expected).toLower();
}

quint32 crc32Of(const char* data, qsizetype size) {
    static const auto table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < t.size(); ++i) {
            quint32 c = i;
            for (int bit = 0; bit < 8; ++bit) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
            t[i] = c;
        }
        return t;
    }();
    quint32 crc = 0xFFFFFFFFu;
    for (qsizetype i = 0; i < size; ++i) crc = table[(crc ^ static_cast<quint8>(data[i])) & 0xff] ^ (crc >> 8);
    return ~crc;
}

quint32 readLE32(const QByteArray& data, qsizetype pos) {
    quint32 value = 0;
    for (int i = 0; i < 4; ++i) value |= quint32(static_cast<quint8>(data[pos + i])) << (8 * i);
    return value;
}

// Entero variable de UPS. Se rechaza todo valor mayor que kMaxFileBytes: ningún
// tamaño ni desplazamiento legítimo lo supera y así nunca hay desbordamiento.
bool readVarInt(const QByteArray& data, qsizetype end, qsizetype& pos, quint64& value) {
    value = 0;
    quint64 shift = 1;
    while (pos < end) {
        const quint8 x = static_cast<quint8>(data[pos++]);
        value += quint64(x & 0x7f) * shift;
        if (value > quint64(kMaxFileBytes)) return false;
        if (x & 0x80) return true;
        shift <<= 7;
        value += shift;
        if (value > quint64(kMaxFileBytes)) return false;
    }
    return false;
}

bool decodeUPS(const QByteArray& base, const QByteArray& patch, QByteArray& out) {
    const qsizetype end = patch.size() - kFooterBytes;
    if (end < 4) return false;
    if (crc32Of(patch.constData(), patch.size() - 4) != readLE32(patch, end + 8)) return false;
    if (crc32Of(base.constData(), base.size()) != readLE32(patch, end)) return false;

    qsizetype pos = 4;
    quint64 sourceSize = 0;
    quint64 targetSize = 0;
    if (!readVarInt(patch, end, pos, sourceSize) || !readVarInt(patch, end, pos, targetSize)) return false;
    if (sourceSize != quint64(base.size())) return false;

    out = base.left(static_cast<qsizetype>(targetSize));
    out.append(static_cast<qsizetype>(targetSize) - out.size(), '\0');

    quint64 offset = 0;
    while (pos < end) {
        quint64 skip = 0;
        if (!readVarInt(patch, end, pos, skip)) return false;
        offset += skip;
        if (offset >= targetSize) return false;
        bool terminated = false;
        while (pos < end && !terminated) {
            const char x = patch[pos++];
            if (x == 0) {
                terminated = true;
            } else {
                if (offset >= targetSize) return false;
                out[static_cast<qsizetype>(offset)] = out[static_cast<qsizetype>(offset)] ^ x;
            }
            ++offset;
        }
        if (!terminated) return false;
    }
    return crc32Of(out.constData(), out.size()) == readLE32(patch, end + 4);
}

bool sameFile(const QString& a, const QString& b) {
    const QString canonical = QFileInfo(a).canonicalFilePath();
    return !canonical.isEmpty() && canonical == QFileInfo(b).canonicalFilePath();
}

} // namespace

PatchStatus applyUPSPatch(const QString& basePath, const QString& patchPath, const QString& outPath,
                          const std::string& expectedBaseSHA256, const std::string& expectedResultSHA256) {
    QByteArray base;
    if (!readBounded(basePath, base)) return PatchStatus::BaseUnreadable;
    if (!hasSHA256(base, expectedBaseSHA256)) return PatchStatus::BaseMismatch;
    QByteArray patch;
    if (!readBounded(patchPath, patch)) return PatchStatus::PatchUnreadable;
    if (!patch.startsWith("UPS1")) return PatchStatus::UnsupportedFormat;

    QByteArray result;
    if (!decodeUPS(base, patch, result)) return PatchStatus::CorruptPatch;
    if (!hasSHA256(result, expectedResultSHA256)) return PatchStatus::ResultMismatch;

    if (sameFile(outPath, basePath) || sameFile(outPath, patchPath)) return PatchStatus::WriteFailed;
    QSaveFile out(outPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(result) != result.size() || !out.commit()) {
        return PatchStatus::WriteFailed;
    }
    return PatchStatus::Ok;
}
