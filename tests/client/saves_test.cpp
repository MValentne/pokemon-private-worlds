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
};

QTEST_MAIN(SavesTest)
#include "saves_test.moc"
