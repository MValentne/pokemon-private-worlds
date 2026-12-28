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

DirectGame E = kEmeraldDirect; // el juego de la prueba en curso

// Jugador caminando libre, con un Pokémon.
FakeBus walking() {
    FakeBus bus;
    bus.store32(E.callback1, E.overworldInput);
    bus.store32(E.callback2, E.overworld);
    bus.store8(E.scriptStatus, DirectStart::kScriptStopped);
    bus.store8(E.partyCount, 1);
    return bus;
}

// Deja el enlace establecido y la actividad en marcha.
void link(DirectStart& direct, FakeBus& bus) {
    bus.store8(E.receivedPlayers, 1);
    for (int i = 0; i < 400; ++i) direct.step(bus, false);
}

void steps(DirectStart& direct, FakeBus& bus, int n) {
    for (int i = 0; i < n; ++i) direct.step(bus, false);
}

uint32_t scriptNative(FakeBus& bus, int index) {
    uint32_t at = bus.load32(E.scriptContext + 8);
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

public:
    explicit DirectStartTest(const DirectGame& game) { E = game; }

private slots:
    void TestOnlyAPlayerWalkingFreelyWithAPartyIsFree() {
        FakeBus bus = walking();
        QVERIFY(DirectStart(E).isFree(bus));
        const std::pair<uint32_t, uint8_t> busy[] = {
            {E.controlsLocked, 1}, {E.scriptStatus, 0}, {E.partyCount, 0}, {E.receivedPlayers, 1}};
        for (const auto& [address, value] : busy) {
            FakeBus other = walking();
            other.store8(address, value);
            QVERIFY2(!DirectStart(E).isFree(other), qPrintable(QString::number(address, 16)));
        }
        FakeBus room = walking();
        room.store32(E.callback1, 0x08086BD9); // sala del cable: las teclas llegan por el enlace
        QVERIFY(!DirectStart(E).isFree(room));
        bus.store32(E.callback2, 0x08038421); // en un combate
        QVERIFY(!DirectStart(E).isFree(bus));
    }

    void TestStartingFreezesThePlayerAndOpensTheLink() {
        for (const bool battle : {false, true}) {
            FakeBus bus = walking();
            DirectStart direct(E);
            direct.start(bus, battle, 0, 2);
            QCOMPARE(direct.phase(), DirectStart::Phase::Linking);
            QCOMPARE(bus.load16(E.linkType), uint16_t(battle ? 0x2233 : 0x1133));
            QCOMPARE(bus.load8(E.controlsLocked), uint8_t(1));
            QCOMPARE(scriptNative(bus, 0), E.savePlayerParty);
            // Tras un combate el juego repone la mochila desde esta copia: sin ella se borra.
            if (battle) {
                QCOMPARE(scriptNative(bus, 1), E.loadPlayerBag);
                QCOMPARE(scriptNative(bus, 2), E.healPlayerParty);
            }
            QCOMPARE(scriptNative(bus, battle ? 3 : 1), E.openLink);
        }
    }

    void TestTheMasterAdvancesTheHandshake() {
        FakeBus bus = walking();
        DirectStart direct(E);
        direct.start(bus, false, 0, 2);
        bus.store32(E.linkStatus, 2 << 2); // dos jugadores a la vista
        direct.step(bus, false);
        QCOMPARE(bus.load8(E.advanceLink), uint8_t(0));
        direct.step(bus, true);
        QCOMPARE(bus.load8(E.advanceLink), uint8_t(1));
    }

    void TestOnceLinkedItStartsTheGameTask() {
        FakeBus bus = walking();
        bus.store8(E.linkPlayers + 3, 0x77);
        // Una tarea ya activa, de prioridad baja.
        bus.store8(E.tasks + 4, 1);
        bus.store8(E.tasks + 5, 0xFE);
        bus.store8(E.tasks + 6, 0xFF);
        bus.store8(E.tasks + 7, 200);
        DirectStart direct(E);
        direct.start(bus, true, 1, 2);
        link(direct, bus);
        QCOMPARE(direct.phase(), DirectStart::Phase::Playing);
        QCOMPARE(bus.load8(E.savedPlayerCount), uint8_t(2));
        QCOMPARE(bus.load8(E.savedMultiplayerId), uint8_t(1));
        QCOMPARE(bus.load8(E.savedLinkPlayers + 3), uint8_t(0x77));
        // El asiento en la ficha local: el combate busca el nombre del rival por ahí.
        QCOMPARE(bus.load16(E.linkPlayers - 0x1C + 0x18), uint16_t(1));
        const uint32_t task = E.tasks + 40;
        QCOMPARE(bus.load32(task), E.battleTask);
        QCOMPARE(bus.load8(task + 4), uint8_t(1));
        // Va antes que la de prioridad 200.
        QCOMPARE(bus.load8(task + 5), uint8_t(0xFE));
        QCOMPARE(bus.load8(task + 6), uint8_t(0));
        QCOMPARE(bus.load8(E.tasks + 5), uint8_t(1));
    }

    // El juego guarda la partida con el «punto de regreso» que anota el mostrador:
    // sin él, al reabrirla el jugador aparece en el primer mapa del juego.
    void TestTheGameSavesWhereThePlayerIsStanding() {
        for (const bool battle : {false, true}) {
            FakeBus bus = walking();
            const uint32_t save = 0x02025A00;
            bus.store32(E.saveBlock1, save);
            bus.store16(save, 17); // posición
            bus.store16(save + 2, 300);
            bus.store8(save + 4, 3); // mapa
            bus.store8(save + 5, 25);
            bus.store32(save + 0x14, 0x00020A04); // salida de un ascensor, por ejemplo
            bus.store32(save + 0x18, 0x00060005);
            DirectStart direct(E);
            direct.start(bus, battle, 0, 2);
            link(direct, bus);
            QCOMPARE(direct.phase(), DirectStart::Phase::Playing);
            QCOMPARE(bus.load16(save + 0x14), uint16_t(25 << 8 | 3));
            QCOMPARE(bus.load8(save + 0x16), uint8_t(0xFF)); // por coordenadas, no por puerta
            QCOMPARE(bus.load16(save + 0x18), uint16_t(17));
            QCOMPARE(bus.load16(save + 0x1A), uint16_t(300));

            // Al terminar recupera el que tenía.
            bus.store32(E.callback2, 0x08038421);
            steps(direct, bus, 5);
            bus.store32(E.callback2, E.overworld);
            bus.store8(E.controlsLocked, 0);
            bus.store8(E.scriptStatus, DirectStart::kScriptStopped);
            steps(direct, bus, 100);
            bus.store8(E.receivedPlayers, 0);
            steps(direct, bus, 100);
            QCOMPARE(direct.phase(), DirectStart::Phase::Done);
            QCOMPARE(bus.load32(save + 0x14), uint32_t(0x00020A04));
            QCOMPARE(bus.load32(save + 0x18), uint32_t(0x00060005));
        }
    }

    // El juego anota el resultado con el nombre de la ficha: vacía, desborda la pila.
    void TestTheTrainerCardsAreFilledFromTheLink() {
        FakeBus bus = walking();
        for (uint32_t i = 0; i < 2; ++i) {
            const uint32_t player = E.linkPlayers + 0x1C * i;
            bus.store32(player + 4, 0xAAAA1000 + i);
            for (uint32_t j = 0; j < 7; ++j) bus.store8(player + 8 + j, static_cast<uint8_t>(0xBB + i));
            bus.store8(player + 15, static_cast<uint8_t>(i)); // sin final: se pone siempre
        }
        DirectStart direct(E);
        direct.start(bus, true, 0, 2);
        link(direct, bus);
        for (uint32_t i = 0; i < 2; ++i) {
            const uint32_t card = E.trainerCards + E.trainerCardSize * i;
            QCOMPARE(bus.load16(card + 0x0E), uint16_t(0x1000 + i));
            QCOMPARE(bus.load8(card + 0x30), uint8_t(0xBB + i));
            QCOMPARE(bus.load8(card + 0x36), uint8_t(0xBB + i));
            QCOMPARE(bus.load8(card + 0x37), uint8_t(0xFF));
        }
    }

    void TestBackOnTheMapItClosesTheLinkThenFinishes() {
        FakeBus bus = walking();
        DirectStart direct(E);
        direct.start(bus, false, 0, 2);
        link(direct, bus);
        steps(direct, bus, 100); // aún no ha salido del mapa
        QCOMPARE(direct.phase(), DirectStart::Phase::Playing);
        bus.store32(E.callback2, 0x0807825D);
        steps(direct, bus, 100);
        bus.store32(E.callback2, E.overworld);
        bus.store8(E.controlsLocked, 0);
        bus.store8(E.scriptStatus, DirectStart::kScriptStopped);
        bus.store32(E.linkCallback, 0x08009F71);
        bus.store32(E.callback1, 0x08086BD9); // así deja el juego la entrada al volver
        steps(direct, bus, 100);
        QCOMPARE(direct.phase(), DirectStart::Phase::Closing);
        QCOMPARE(bus.load32(E.linkCallback), uint32_t(0));
        QCOMPARE(scriptNative(bus, 0), E.setCloseLinkCallback);
        steps(direct, bus, 100);
        QCOMPARE(direct.phase(), DirectStart::Phase::Closing); // el enlace sigue abierto
        bus.store8(E.receivedPlayers, 0);
        steps(direct, bus, 100);
        QCOMPARE(direct.phase(), DirectStart::Phase::Done);
        // El jugador vuelve a manejar a su personaje.
        QCOMPARE(bus.load32(E.callback1), E.overworldInput);
    }

    void TestCancellingWhileWaitingGivesTheControlsBack() {
        FakeBus bus = walking();
        DirectStart direct(E);
        direct.abort(bus); // sin nada empezado no toca el juego
        QVERIFY(bus.load32(E.scriptContext + 8) == 0);
        direct.start(bus, false, 0, 2);
        direct.abort(bus);
        QCOMPARE(scriptNative(bus, 0), E.closeLink);
        QCOMPARE(direct.phase(), DirectStart::Phase::Idle);
    }

    void TestIfTheOtherNeverLinksItGivesTheControlsBack() {
        FakeBus bus = walking();
        DirectStart direct(E);
        direct.start(bus, false, 0, 2);
        steps(direct, bus, 2000);
        QCOMPARE(direct.phase(), DirectStart::Phase::Failed);
        QCOMPARE(scriptNative(bus, 0), E.closeLink);
        QCOMPARE(bus.load8(E.scriptContext + 1), uint8_t(1)); // en ejecución: al terminar libera
    }

    void TestTheBattleStaysLinkedUntilTheOtherPlayerIsTold() {
        if (!E.battleType) QSKIP("Este juego no borra el tipo de combate antes de tiempo.");
        FakeBus bus = walking();
        DirectStart direct(E);
        direct.start(bus, true, 0, 2);
        link(direct, bus);
        QCOMPARE(direct.phase(), DirectStart::Phase::Playing);
        bus.store32(E.callback2, 0x08011101); // en el combate
        bus.store32(E.battleType, 0x2E);
        direct.step(bus, false);
        bus.store32(E.battleType, 0); // sin resultado todavía: no se toca
        direct.step(bus, false);
        QCOMPARE(bus.load32(E.battleType), 0u);
        bus.store8(E.battleOutcome, 2);
        direct.step(bus, false);
        QCOMPARE(bus.load32(E.battleType), 0x2Eu);
        bus.store32(E.battleType, 0); // la limpieza final del juego se respeta
        direct.step(bus, false);
        QCOMPARE(bus.load32(E.battleType), 0u);
    }
};

int main(int argc, char** argv) {
    int failures = 0;
    for (const DirectGame* game : {directGame("pokemon_emerald"), directGame("pokemon_unbound"),
                                   directGame("pokemon_radical_red")}) {
        DirectStartTest test(*game);
        failures += QTest::qExec(&test, argc, argv);
    }
    return failures;
}

#include "direct_start_test.moc"
