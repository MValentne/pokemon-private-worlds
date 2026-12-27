#include <QtTest/QtTest>

#include <QTemporaryDir>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "application/saves.h"

namespace {

std::vector<std::filesystem::path> backupsIn(const std::string& dir, const std::string& baseName) {
    std::vector<std::filesystem::path> result;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind(baseName + ".bak.", 0) == 0) {
            result.push_back(entry.path());
        }
    }
    return result;
}

} // namespace

class SavesTest : public QObject {
    Q_OBJECT

private slots:
    void TestBackupCreatesTimestampedCopy() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string savePath = dir.path().toStdString() + "/partida.sav";
        const std::string sentinel = "\x01\x02\x03CONTENIDO-DE-PARTIDA";
        {
            std::ofstream out(savePath, std::ios::binary);
            out << sentinel;
        }

        QVERIFY(backupSave(savePath));

        const auto backups = backupsIn(dir.path().toStdString(), "partida.sav");
        QCOMPARE(backups.size(), 1u);
        std::ifstream in(backups.front(), std::ios::binary);
        const std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        QCOMPARE(content, sentinel);
    }

    void TestBackupRefusesEmptyOrMissingSave() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string missing = dir.path().toStdString() + "/inexistente.sav";
        QVERIFY(!backupSave(missing));
        QVERIFY(backupsIn(dir.path().toStdString(), "inexistente.sav").empty());

        const std::string empty = dir.path().toStdString() + "/vacio.sav";
        {
            std::ofstream out(empty, std::ios::binary);
        }
        QVERIFY(!backupSave(empty));
        QVERIFY(backupsIn(dir.path().toStdString(), "vacio.sav").empty());
    }

    // En Windows la carpeta del usuario puede llevar tildes o ñ.
    void TestSavesWorkInFoldersWithAccents() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString folder = dir.path() + QStringLiteral("/Peña Álvarez");
        QVERIFY(QDir().mkpath(folder));
        const QString save = folder + QStringLiteral("/partida.sav");
        QFile file(save);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("partida");
        file.close();
        QCOMPARE(validateSaveFile(save.toStdString()), SaveFileStatus::Valid);
        QVERIFY(backupSave(save.toStdString()));
        QCOMPARE(QDir(folder).entryList({QStringLiteral("partida.sav.bak.*")}).size(), 1);
    }

    void TestCableBackupsKeepTheLastFive() {
        QTemporaryDir dir;
        const std::string save = dir.path().toStdString() + "/partida.sav";
        QVERIFY(backupBeforeCable(save)); // sin partida no hay nada que perder
        std::ofstream(save, std::ios::binary) << "v0";
        QVERIFY(backupSave(save)); // la copia de cada carga es aparte
        for (int i = 1; i <= 7; ++i) {
            std::ofstream(save, std::ios::binary | std::ios::trunc) << "v" << i;
            QVERIFY(backupBeforeCable(save));
            QTest::qWait(3);
        }
        const auto files = QDir(dir.path()).entryList({"partida.sav.cable.*"}, QDir::Files, QDir::Name);
        QCOMPARE(files.size(), 5);
        QFile oldest(dir.path() + "/" + files.first());
        QVERIFY(oldest.open(QIODevice::ReadOnly));
        QCOMPARE(oldest.readAll(), QByteArray("v3"));
        QCOMPARE(backupsIn(dir.path().toStdString(), "partida.sav").size(), 1u);
    }

    void TestValidateSaveFileStates() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string base = dir.path().toStdString();

        QCOMPARE(validateSaveFile(""), SaveFileStatus::IOError);
        QCOMPARE(validateSaveFile(base + "/nuevo.sav"), SaveFileStatus::Missing);

        const std::string valid = base + "/valido.sav";
        {
            std::ofstream out(valid, std::ios::binary);
            std::string data(131072, '\x11');
            out.write(data.data(), static_cast<std::streamsize>(data.size()));
        }
        QCOMPARE(validateSaveFile(valid), SaveFileStatus::Valid);

        const std::string empty = base + "/vacio.sav";
        {
            std::ofstream out(empty, std::ios::binary);
        }
        QCOMPARE(validateSaveFile(empty), SaveFileStatus::Empty);

        const std::string folder = base + "/carpeta.sav";
        std::filesystem::create_directory(folder);
        QCOMPARE(validateSaveFile(folder), SaveFileStatus::NotRegular);
        QVERIFY(!backupSave(folder));

        const std::string tooLarge = base + "/gigante.sav";
        {
            std::ofstream out(tooLarge, std::ios::binary);
            std::string data(256u * 1024u + 1u, '\x22');
            out.write(data.data(), static_cast<std::streamsize>(data.size()));
        }
        QCOMPARE(validateSaveFile(tooLarge), SaveFileStatus::TooLarge);
        QVERIFY(!backupSave(tooLarge));
    }
};

QTEST_MAIN(SavesTest)
#include "saves_test.moc"
