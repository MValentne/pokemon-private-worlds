#include <QtTest/QtTest>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <mgba/core/log.h>

#include <array>
#include <cstdio>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "client/rendering/remote_players.h"
#include "client/rendering/sprite_overlay.h"
#include "application/frame_pacer.h"
#include "emulator/core.h"
#include "package-manager/verify.h"

namespace {

// ROM homebrew mínima generada en el test: nunca se usa una ROM comercial.
std::string writeHomebrewROM(const std::string& dir) {
    const std::string path = dir + "/homebrew-test.gba";
    std::vector<uint8_t> bytes(4096, 0);
    bytes[0] = 0xEA; // Branch instruction (magic de cabecera GBA en offset 3)
    bytes[3] = 0xEA;
    bytes[0xB2] = 0x96; // Fixed value del header GBA
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return path;
}

std::string sha256Of(const std::string& path) {
    QFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString(QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex()).toStdString();
}

} // namespace

class EmulatorTest : public QObject {
    Q_OBJECT

private slots:
    // El depurador de mGBA imprimía cada DMA y llamada a la BIOS por fotograma.
    void emulatorDoesNotPrintDebugMessages() {
        EmulatorCore core;
        std::fflush(stdout);
        FILE* capture = std::tmpfile();
        const int saved = dup(STDOUT_FILENO);
        dup2(fileno(capture), STDOUT_FILENO);
        for (auto level : {mLOG_DEBUG, mLOG_STUB, mLOG_INFO, mLOG_GAME_ERROR}) {
            mLog(0, level, "ruido");
        }
        std::fflush(stdout);
        dup2(saved, STDOUT_FILENO);
        close(saved);
        std::fseek(capture, 0, SEEK_END);
        const long written = std::ftell(capture);
        std::fclose(capture);
        QCOMPARE(written, 0L);
    }

    void TestAudioIsResampledToTheOutputRate() {
        QTemporaryDir dir;
        const std::string rom = writeHomebrewROM(dir.path().toStdString());
        EmulatorCore core;
        QVERIFY(core.readAudio(48000).empty()); // sin ROM no hay sonido
        QVERIFY(core.loadROM(rom));
        size_t samples = 0;
        for (int i = 0; i < 60; ++i) {
            core.stepFrame();
            samples += core.readAudio(48000).size();
        }
        // 60 cuadros de GBA duran 1,0046 s: estéreo a 48 kHz.
        const double expected = 2 * 48000 * 60 / 59.7275;
        QVERIFY2(std::abs(samples - expected) < expected * 0.03, qPrintable(QString::number(samples)));
    }

    void TestFramesFollowTheRealGameSpeed() {
        FramePacer pacer;
        QCOMPARE(pacer.due(1000), 1); // el primero arranca el reloj
        int frames = 0;
        for (int now = 1004; now <= 2000; now += 4) frames += pacer.due(now);
        QVERIFY2(frames >= 59 && frames <= 60, qPrintable(QString::number(frames)));
        // Tras una pausa larga no se corre a alcanzar el tiempo perdido.
        QVERIFY(pacer.due(60000) <= 2);
    }

    void TestLoadROMRejectsMissingFile() {
        EmulatorCore core;
        QVERIFY(!core.loadROM("/tmp/opencode/ppw-archivo-inexistente.gba"));
        QVERIFY(!core.isLoaded());
    }

    void TestLoadROMResetsCoreBeforeReadingMemory() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string rom = writeHomebrewROM(dir.path().toStdString());
        EmulatorCore core;
        QVERIFY(core.loadROM(rom));
        core.stepFrame();
        QCOMPARE(core.read8(0x080000B2), 0x96u);
        QCOMPARE(core.read8(0x08000003), 0xEAu);
    }

    void TestStepFrameProducesFrameWithRemoteSprites() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string rom = writeHomebrewROM(dir.path().toStdString());
        EmulatorCore core;
        QVERIFY(core.loadROM(rom));

        RemotePlayerLayer layer;
        layer.updateLocal(GameState{5, 8, 4, "right", "idle", true});

        const FrameBuffer baselineFrame = core.renderFrame(layer, 8, 4, 1000);
        QVERIFY(baselineFrame.pixels != nullptr);
        QCOMPARE(baselineFrame.width, 240);
        QCOMPARE(baselineFrame.height, 160);
        const std::vector<uint32_t> baseline(
            baselineFrame.pixels, baselineFrame.pixels + baselineFrame.width * baselineFrame.height);

        layer.onPlayerStateUpdate(PlayerState{"other", GameState{9, 9, 4, "down", "idle", true}, 1000});
        const FrameBuffer otherMapFrame = core.renderFrame(layer, 8, 4, 1000);
        QVERIFY(std::equal(baseline.begin(), baseline.end(), otherMapFrame.pixels));

        layer.onPlayerStateUpdate(PlayerState{"same", GameState{5, 9, 4, "down", "idle", true}, 1000});
        const FrameBuffer sameMapFrame = core.renderFrame(layer, 8, 4, 1000);
        size_t changed = 0;
        for (size_t i = 0; i < baseline.size(); ++i) {
            if (sameMapFrame.pixels[i] != baseline[i]) ++changed;
        }
        QCOMPARE(changed, static_cast<size_t>(16 * 16));

        // mGBA no redibuja las líneas que no cambian: los remotos no deben
        // quedar estampados en el frame del juego al moverse o irse.
        layer.removePlayer("same");
        const FrameBuffer afterFrame = core.renderFrame(layer, 8, 4, 1000);
        QVERIFY(std::equal(baseline.begin(), baseline.end(), afterFrame.pixels));
    }

    void TestVerifyHashRejectsMismatch() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string rom = writeHomebrewROM(dir.path().toStdString());
        PackageVerifier verifier;
        QVERIFY(verifier.matches(rom, sha256Of(rom)));
        QVERIFY(!verifier.matches(rom, std::string(64, '0')));
        QVERIFY(!verifier.matches(rom, "no-es-un-hash"));
    }

    void TestSaveStateWritesBackupBeforeOverwrite() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string rom = writeHomebrewROM(dir.path().toStdString());
        EmulatorCore core;
        QVERIFY(core.loadROM(rom));

        const std::string statePath = dir.path().toStdString() + "/partida.state";
        const std::string sentinel = "guardado-anterior";
        {
            std::ofstream out(statePath, std::ios::binary);
            out << sentinel;
        }

        QVERIFY(core.saveState(statePath));

        const std::filesystem::path parent(dir.path().toStdString());
        std::vector<std::filesystem::path> backups;
        for (const auto& entry : std::filesystem::directory_iterator(parent)) {
            if (entry.path().filename().string().rfind("partida.state.bak.", 0) == 0) {
                backups.push_back(entry.path());
            }
        }
        QCOMPARE(backups.size(), 1u);
        std::ifstream backup(backups.front(), std::ios::binary);
        const std::string backupContent((std::istreambuf_iterator<char>(backup)), std::istreambuf_iterator<char>());
        QCOMPARE(backupContent, sentinel);

        std::ifstream updated(statePath, std::ios::binary);
        const std::string updatedContent((std::istreambuf_iterator<char>(updated)), std::istreambuf_iterator<char>());
        QVERIFY(!updatedContent.empty());
        QVERIFY(updatedContent != sentinel);
    }
};

QTEST_MAIN(EmulatorTest)
#include "emulator_test.moc"
