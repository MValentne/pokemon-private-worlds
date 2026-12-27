#include <QtTest/QtTest>

#include <map>

#include "link/direct_start.h"

namespace {

// Memoria del juego simulada: solo lo que se escribe o se prepara a mano.
struct FakeBus : GameBus {
    std::map<uint32_t, uint8_t> bytes;
    uint8_t load8(uint32_t a) override { return bytes.count(a) ? bytes[a] : 0; }
    void store8(uint32_t a, uint8_t v) override { bytes[a] = v; }
};

namespace E = emerald;

// Jugador caminando libre, con un Pokémon.
FakeBus walking() {
    FakeBus bus;
    bus.store32(E::kCallback1, E::kOverworldInput);
    bus.store32(E::kCallback2, E::kOverworld);
    bus.store8(E::kScriptStatus, E::kScriptStopped);
    bus.store8(E::kPartyCount, 1);
    return bus;
}

// Deja el enlace establecido y la actividad en marcha.
void link(DirectStart& direct, FakeBus& bus) {
    bus.store8(E::kReceivedPlayers, 1);
    for (int i = 0; i < 400; ++i) direct.step(bus, false);
}

void steps(DirectStart& direct, FakeBus& bus, int n) {
    for (int i = 0; i < n; ++i) direct.step(bus, false);
}

uint32_t scriptNative(FakeBus& bus, int index) {
    uint32_t at = bus.load32(E::kScriptContext + 8);
    for (;;) {
        const uint8_t op = bus.load8(at++);
        if (op == 0x23) {
            if (index-- == 0) return bus.load32(at);
            at += 4;
        } else if (op == 0x02) {
            return 0;
        }
    }
}

} // namespace

class DirectStartTest : public QObject {
    Q_OBJECT

private slots:
    void TestOnlyAPlayerWalkingFreelyWithAPartyIsFree() {
        FakeBus bus = walking();
        QVERIFY(DirectStart::isFree(bus));
        const std::pair<uint32_t, uint8_t> busy[] = {
            {E::kControlsLocked, 1}, {E::kScriptStatus, 0}, {E::kPartyCount, 0}, {E::kReceivedPlayers, 1}};
        for (const auto& [address, value] : busy) {
            FakeBus other = walking();
            other.store8(address, value);
            QVERIFY2(!DirectStart::isFree(other), qPrintable(QString::number(address, 16)));
        }
        FakeBus room = walking();
        room.store32(E::kCallback1, 0x08086BD9); // sala del cable: las teclas llegan por el enlace
        QVERIFY(!DirectStart::isFree(room));
        bus.store32(E::kCallback2, 0x08038421); // en un combate
        QVERIFY(!DirectStart::isFree(bus));
    }

    void TestStartingFreezesThePlayerAndOpensTheLink() {
        for (const bool battle : {false, true}) {
            FakeBus bus = walking();
            DirectStart direct;
            direct.start(bus, battle, 0, 2);
            QCOMPARE(direct.phase(), DirectStart::Phase::Linking);
            QCOMPARE(bus.load16(E::kLinkType), uint16_t(battle ? 0x2233 : 0x1133));
            QCOMPARE(bus.load8(E::kControlsLocked), uint8_t(1));
            QCOMPARE(scriptNative(bus, 0), E::kSavePlayerParty);
            QCOMPARE(scriptNative(bus, 1), battle ? E::kHealPlayerParty : E::kOpenLink);
            QCOMPARE(scriptNative(bus, battle ? 2 : 1), E::kOpenLink);
        }
    }

    void TestTheMasterAdvancesTheHandshake() {
        FakeBus bus = walking();
        DirectStart direct;
        direct.start(bus, false, 0, 2);
        bus.store32(E::kLinkStatus, 2 << 2); // dos jugadores a la vista
        direct.step(bus, false);
        QCOMPARE(bus.load8(E::kAdvanceLink), uint8_t(0));
        direct.step(bus, true);
        QCOMPARE(bus.load8(E::kAdvanceLink), uint8_t(1));
    }

    void TestOnceLinkedItStartsTheGameTask() {
        FakeBus bus = walking();
        bus.store8(E::kLinkPlayers + 3, 0x77);
        // Una tarea ya activa, de prioridad baja.
        bus.store8(E::kTasks + 4, 1);
        bus.store8(E::kTasks + 5, 0xFE);
        bus.store8(E::kTasks + 6, 0xFF);
        bus.store8(E::kTasks + 7, 200);
        DirectStart direct;
        direct.start(bus, true, 1, 2);
        link(direct, bus);
        QCOMPARE(direct.phase(), DirectStart::Phase::Playing);
        QCOMPARE(bus.load8(E::kSavedPlayerCount), uint8_t(2));
        QCOMPARE(bus.load8(E::kSavedMultiplayerId), uint8_t(1));
        QCOMPARE(bus.load8(E::kSavedLinkPlayers + 3), uint8_t(0x77));
        const uint32_t task = E::kTasks + 40;
        QCOMPARE(bus.load32(task), E::kBattleTask);
        QCOMPARE(bus.load8(task + 4), uint8_t(1));
        // Va antes que la de prioridad 200.
        QCOMPARE(bus.load8(task + 5), uint8_t(0xFE));
        QCOMPARE(bus.load8(task + 6), uint8_t(0));
        QCOMPARE(bus.load8(E::kTasks + 5), uint8_t(1));
    }

    void TestBackOnTheMapItClosesTheLinkThenFinishes() {
        FakeBus bus = walking();
        DirectStart direct;
        direct.start(bus, false, 0, 2);
        link(direct, bus);
        steps(direct, bus, 100); // aún no ha salido del mapa
        QCOMPARE(direct.phase(), DirectStart::Phase::Playing);
        bus.store32(E::kCallback2, 0x0807825D);
        steps(direct, bus, 100);
        bus.store32(E::kCallback2, E::kOverworld);
        bus.store8(E::kControlsLocked, 0);
        bus.store8(E::kScriptStatus, E::kScriptStopped);
        bus.store32(E::kLinkCallback, 0x08009F71);
        bus.store32(E::kCallback1, 0x08086BD9); // así deja el juego la entrada al volver
        steps(direct, bus, 100);
        QCOMPARE(direct.phase(), DirectStart::Phase::Closing);
        QCOMPARE(bus.load32(E::kLinkCallback), uint32_t(0));
        QCOMPARE(scriptNative(bus, 0), E::kSetCloseLinkCallback);
        steps(direct, bus, 100);
        QCOMPARE(direct.phase(), DirectStart::Phase::Closing); // el enlace sigue abierto
        bus.store8(E::kReceivedPlayers, 0);
        steps(direct, bus, 100);
        QCOMPARE(direct.phase(), DirectStart::Phase::Done);
        // El jugador vuelve a manejar a su personaje.
        QCOMPARE(bus.load32(E::kCallback1), E::kOverworldInput);
    }

    void TestCancellingWhileWaitingGivesTheControlsBack() {
        FakeBus bus = walking();
        DirectStart direct;
        direct.abort(bus); // sin nada empezado no toca el juego
        QVERIFY(bus.load32(E::kScriptContext + 8) == 0);
        direct.start(bus, false, 0, 2);
        direct.abort(bus);
        QCOMPARE(scriptNative(bus, 0), E::kCloseLink);
        QCOMPARE(direct.phase(), DirectStart::Phase::Idle);
    }

    void TestIfTheOtherNeverLinksItGivesTheControlsBack() {
        FakeBus bus = walking();
        DirectStart direct;
        direct.start(bus, false, 0, 2);
        steps(direct, bus, 2000);
        QCOMPARE(direct.phase(), DirectStart::Phase::Failed);
        QCOMPARE(scriptNative(bus, 0), E::kCloseLink);
        QCOMPARE(bus.load8(E::kScriptContext + 1), uint8_t(1)); // en ejecución: al terminar libera
    }
};

QTEST_APPLESS_MAIN(DirectStartTest)
#include "direct_start_test.moc"
