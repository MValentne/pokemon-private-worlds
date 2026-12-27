#include <QtTest/QtTest>
#include <QTemporaryDir>

#include <fstream>
#include <string>
#include <vector>

#include "emulator/core.h"
#include "link/link_pipe.h"

namespace {
// ROM homebrew mínima: nunca se usa una ROM comercial.
std::string writeHomebrewROM(const std::string& dir) {
    const std::string path = dir + "/homebrew-test.gba";
    std::vector<uint8_t> bytes(4096, 0);
    bytes[0] = 0xEA;
    bytes[3] = 0xEA;
    bytes[0xB2] = 0x96;
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return path;
}

void deliver(LinkPipe& from, LinkPipe& to) {
    for (const LinkPacket& packet : from.takeOutgoing()) to.receive(packet);
}
} // namespace

class LinkCableTest : public QObject {
    Q_OBJECT
private slots:
    void TestTheCableNeedsAGame() {
        EmulatorCore core;
        LinkPipe pipe(0, 2);
        QVERIFY(!core.connectCable(&pipe));
    }

    void TestIdleSkippingIsOffOnlyWhileTheCableIsPlugged() {
        QTemporaryDir dir;
        EmulatorCore core;
        QVERIFY(core.loadROM(writeHomebrewROM(dir.path().toStdString())));
        const bool before = core.skipsIdleLoops();
        LinkPipe pipe(0, 2);
        QVERIFY(core.connectCable(&pipe));
        QVERIFY(!core.skipsIdleLoops());
        core.disconnectCable();
        QCOMPARE(core.skipsIdleLoops(), before);
    }

    void TestAWaitingGameDoesNotAdvance() {
        QTemporaryDir dir;
        EmulatorCore core;
        QVERIFY(core.loadROM(writeHomebrewROM(dir.path().toStdString())));
        LinkPipe pipe(0, 2), peer(1, 2);
        QVERIFY(core.connectCable(&pipe));
        QVERIFY(core.stepFrame()); // sin enlace no se espera a nadie
        pipe.transfer(0xB9A0);
        deliver(pipe, peer);
        peer.transfer(0xB9A0);
        deliver(peer, pipe);
        pipe.transfer(0x8FFF);
        for (int i = 0; i < 18; ++i) pipe.transfer(0); // dos ciclos sin datos del otro
        QVERIFY(!core.stepFrame());
        core.disconnectCable();
        QVERIFY(core.stepFrame());
    }

    // Unbound ya tiene el puerto en modo multijugador antes de enchufar el cable.
    void TestEachSideKeepsItsRoleWhenThePortWasAlreadyInUse() {
        QTemporaryDir dir;
        EmulatorCore core;
        QVERIFY(core.loadROM(writeHomebrewROM(dir.path().toStdString())));
        const auto listen = [&core]() {
            core.store16(0x04000134, 0);
            core.store8(0x04000129, 0x20);
            core.store8(0x04000129, 0x60);
            return core.load8(0x04000128) & 0x3C; // secundario, conectado e identificador
        };
        listen();
        for (const int id : {0, 1, 0}) {
            LinkPipe pipe(id, 2);
            QVERIFY(core.connectCable(&pipe));
            QCOMPARE(listen(), id == 0 ? 0x08 : 0x1C);
            core.disconnectCable();
        }
    }

    void TestClosingTheGameUnplugsTheCable() {
        QTemporaryDir dir;
        const std::string rom = writeHomebrewROM(dir.path().toStdString());
        EmulatorCore core;
        QVERIFY(core.loadROM(rom));
        LinkPipe pipe(1, 2);
        QVERIFY(core.connectCable(&pipe));
        QVERIFY(core.closeROM());
        QVERIFY(!core.cableConnected());
        QVERIFY(core.loadROM(rom));
        QVERIFY(core.stepFrame());
    }
};

QTEST_GUILESS_MAIN(LinkCableTest)
#include "link_cable_test.moc"
