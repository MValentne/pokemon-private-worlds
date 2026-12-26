#include <QCryptographicHash>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "package-manager/patch.h"

namespace {

// Fixtures sintéticos: base de 8 bytes y salida de 10, generados con un
// codificador UPS1 independiente del código bajo prueba.
const QByteArray kBase("ABCDEFGH", 8);
const QByteArray kTarget("ABxxEFGHyz", 10);

quint32 crc32Of(const QByteArray& data) {
    quint32 crc = 0xFFFFFFFFu;
    for (const char c : data) {
        crc ^= static_cast<quint8>(c);
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void appendVarInt(QByteArray& out, quint64 value) {
    for (;;) {
        const quint8 x = value & 0x7f;
        value >>= 7;
        if (value == 0) {
            out.append(static_cast<char>(x | 0x80));
            return;
        }
        out.append(static_cast<char>(x));
        --value;
    }
}

void appendLE32(QByteArray& out, quint32 value) {
    for (int i = 0; i < 4; ++i) out.append(static_cast<char>((value >> (8 * i)) & 0xff));
}

QByteArray sealPatch(QByteArray body, const QByteArray& base, const QByteArray& target) {
    appendLE32(body, crc32Of(base));
    appendLE32(body, crc32Of(target));
    appendLE32(body, crc32Of(body));
    return body;
}

QByteArray header(quint64 sourceSize, quint64 targetSize) {
    QByteArray out("UPS1");
    appendVarInt(out, sourceSize);
    appendVarInt(out, targetSize);
    return out;
}

QByteArray validPatch() {
    QByteArray body = header(8, 10);
    appendVarInt(body, 2); // salta "AB"
    body.append(static_cast<char>('C' ^ 'x'));
    body.append(static_cast<char>('D' ^ 'x'));
    body.append('\0');     // consume también la posición 4
    appendVarInt(body, 3); // 5 -> 8
    body.append('y');
    body.append('z');
    body.append('\0');
    return sealPatch(body, kBase, kTarget);
}

std::string sha(const QByteArray& data) {
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex().toStdString();
}

QByteArray readAll(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeAll(const QString& path, const QByteArray& data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

} // namespace

class PatchTest : public QObject {
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> dir_;
    QString base_, patch_, out_;

    PatchStatus apply(const std::string& baseSHA, const std::string& resultSHA) {
        return applyUPSPatch(base_, patch_, out_, baseSHA, resultSHA);
    }

private slots:
    void init() {
        dir_ = std::make_unique<QTemporaryDir>();
        base_ = dir_->filePath("base.gba");
        patch_ = dir_->filePath("patch.ups");
        out_ = dir_->filePath("result.gba");
        QVERIFY(writeAll(base_, kBase));
        QVERIFY(writeAll(patch_, validPatch()));
    }

    void TestAppliesValidPatchAndKeepsOriginal() {
        QCOMPARE(apply(sha(kBase), sha(kTarget)), PatchStatus::Ok);
        QCOMPARE(readAll(out_), kTarget);
        QCOMPARE(readAll(base_), kBase);
    }

    void TestRejectsWrongBaseHash() {
        QCOMPARE(apply(sha("otra"), sha(kTarget)), PatchStatus::BaseMismatch);
        QVERIFY(!QFile::exists(out_));
    }

    void TestRejectsUnsupportedFormat() {
        QVERIFY(writeAll(patch_, "PATCHxxxxxxxxxxxxxxxxEOF"));
        QCOMPARE(apply(sha(kBase), sha(kTarget)), PatchStatus::UnsupportedFormat);
        QVERIFY(!QFile::exists(out_));
    }

    void TestRejectsCorruptPatchWithoutReplacingOutput() {
        QByteArray patch = validPatch();
        patch[patch.size() - 13] = static_cast<char>(patch[patch.size() - 13] ^ 0x01);
        QVERIFY(writeAll(patch_, patch));
        QVERIFY(writeAll(out_, "anterior"));
        QCOMPARE(apply(sha(kBase), sha(kTarget)), PatchStatus::CorruptPatch);
        QCOMPARE(readAll(out_), QByteArray("anterior"));
    }

    void TestRejectsMalformedBodies_data() {
        QTest::addColumn<QByteArray>("patch");

        QByteArray unterminated = header(8, 10);
        appendVarInt(unterminated, 0);
        unterminated.append('a');
        QTest::newRow("bloque sin terminador") << sealPatch(unterminated, kBase, kTarget);

        QByteArray outside = header(8, 10);
        appendVarInt(outside, 50);
        outside.append('\0');
        QTest::newRow("desplazamiento fuera") << sealPatch(outside, kBase, kTarget);

        QTest::newRow("tamaño base distinto") << sealPatch(header(9, 10), kBase, kTarget);
        QTest::newRow("salida desmesurada") << sealPatch(header(8, quint64(1) << 40), kBase, kTarget);
        QTest::newRow("entero sin fin") << sealPatch(QByteArray("UPS1") + QByteArray(20, '\x7f'), kBase, kTarget);
        QTest::newRow("truncado") << QByteArray("UPS1\x88");
    }

    void TestRejectsMalformedBodies() {
        QFETCH(QByteArray, patch);
        QVERIFY(writeAll(patch_, patch));
        QCOMPARE(apply(sha(kBase), sha(kTarget)), PatchStatus::CorruptPatch);
        QVERIFY(!QFile::exists(out_));
    }

    void TestRejectsUnexpectedResultHash() {
        QCOMPARE(apply(sha(kBase), sha("otra salida")), PatchStatus::ResultMismatch);
        QVERIFY(!QFile::exists(out_));
    }

    void TestRefusesToOverwriteInputs() {
        out_ = base_;
        QCOMPARE(apply(sha(kBase), sha(kTarget)), PatchStatus::WriteFailed);
        QCOMPARE(readAll(base_), kBase);
    }

    void TestReportsMissingFiles() {
        QVERIFY(QFile::remove(patch_));
        QCOMPARE(apply(sha(kBase), sha(kTarget)), PatchStatus::PatchUnreadable);
        QVERIFY(QFile::remove(base_));
        QCOMPARE(apply(sha(kBase), sha(kTarget)), PatchStatus::BaseUnreadable);
    }
};

QTEST_MAIN(PatchTest)
#include "patch_test.moc"
