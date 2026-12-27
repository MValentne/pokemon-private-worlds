#include "link/link_json.h"
#include "link/link_pipe.h"

#include <QtTest/QtTest>

#include <deque>

namespace {
using Pair = std::array<uint16_t, 2>;

void deliver(LinkPipe& from, LinkPipe& to) {
    for (const LinkPacket& packet : from.takeOutgoing()) to.receive(packet);
}

void connectPipes(LinkPipe& master, LinkPipe& slave) {
    master.transfer(0xB9A0);
    deliver(master, slave);
    slave.transfer(0xB9A0);
    deliver(slave, master);
    master.transfer(0x8FFF);
    deliver(master, slave);
    slave.transfer(0xB9A0);
}

// Palabra de orden reconocible: jugador, ciclo y posición.
uint16_t word(int player, int cycle, int slot) { return uint16_t((player + 1) * 0x1000 + cycle * 16 + slot); }

// Un ciclo completo: la transferencia de la suma y las ocho palabras.
std::array<Pair, 9> runCycle(LinkPipe& pipe, int player, int cycle) {
    std::array<Pair, 9> seen{};
    for (int k = 0; k < 9; ++k) {
        const auto data = pipe.transfer(k == 0 ? 0xEEEE : word(player, cycle, k - 1));
        if (!data) return {};
        seen[k] = *data;
    }
    return seen;
}
} // namespace

class LinkPipeTest : public QObject {
    Q_OBJECT
private slots:
    void TestTheFirstHandshakeShowsThePeerOnlyAfterHearingIt() {
        LinkPipe master(0, 2), slave(1, 2);
        QVERIFY(!slave.peerGreeting());
        QCOMPARE(master.transfer(0xB9A0).value(), (Pair{0xB9A0, 0xFFFF}));
        deliver(master, slave);
        QVERIFY(slave.peerGreeting());
        QCOMPARE(slave.transfer(0xB9A0).value(), (Pair{0xB9A0, 0xB9A0}));
        deliver(slave, master);
        QCOMPARE(master.transfer(0x8FFF).value(), (Pair{0x8FFF, 0xB9A0}));
        QVERIFY(!master.handshaking());
        deliver(master, slave);
        QCOMPARE(slave.transfer(0xB9A0).value(), (Pair{0x8FFF, 0xB9A0}));
        QVERIFY(!slave.handshaking());
    }

    void TestTheStartWordNeverTravelsAsAGreeting() {
        LinkPipe master(0, 2), slave(1, 2);
        // Sin haber oído al otro no hay arranque ni saludo con la palabra de arranque.
        QCOMPARE(master.transfer(0x8FFF).value(), (Pair{0x8FFF, 0xFFFF}));
        QVERIFY(master.handshaking());
        QVERIFY(master.takeOutgoing().empty());
        slave.transfer(0xB9A0);
        deliver(slave, master);
        master.transfer(0x8FFF);
        const auto sent = master.takeOutgoing();
        QCOMPARE(sent.size(), size_t(1));
        QVERIFY(sent[0].kind == LinkPacket::Kind::Start);
    }

    void TestBothSidesSeeTheSameWordsDelayed() {
        LinkPipe master(0, 2), slave(1, 2);
        connectPipes(master, slave);
        for (int cycle = 0; cycle < 6; ++cycle) {
            const auto a = runCycle(master, 0, cycle);
            const auto b = runCycle(slave, 1, cycle);
            for (int k = 1; k < 9; ++k) {
                const Pair expected = cycle < 2 ? Pair{0, 0}
                    : Pair{word(0, cycle - 2, k - 1), word(1, cycle - 2, k - 1)};
                QCOMPARE(a[k], expected);
                QCOMPARE(b[k], expected);
            }
            deliver(master, slave);
            deliver(slave, master);
        }
    }

    void TestTheChecksumMatchesTheDeliveredWords() {
        LinkPipe master(0, 1), slave(1, 1);
        connectPipes(master, slave);
        uint16_t previous = 0;
        for (int cycle = 0; cycle < 4; ++cycle) {
            const auto a = runCycle(master, 0, cycle);
            const auto b = runCycle(slave, 1, cycle);
            const uint16_t expected = cycle == 0 ? 0xB9A0 : previous;
            QCOMPARE(a[0], (Pair{expected, expected}));
            QCOMPARE(b[0], a[0]);
            previous = 0;
            for (int k = 1; k < 9; ++k) previous = uint16_t(previous + a[k][0] + a[k][1]);
            deliver(master, slave);
            deliver(slave, master);
        }
    }

    void TestItWaitsForAMissingPacketAndResumes() {
        LinkPipe master(0, 1), slave(1, 1);
        connectPipes(master, slave);
        runCycle(master, 0, 0);
        runCycle(slave, 1, 0);
        QVERIFY(!master.ready());
        QVERIFY(master.transfer(0xEEEE).has_value()); // la suma no depende del otro
        QVERIFY(!master.transfer(word(0, 1, 0)).has_value());
        QVERIFY(!master.transfer(word(0, 1, 0)).has_value());
        deliver(slave, master);
        QCOMPARE(master.transfer(word(0, 1, 0)).value(), (Pair{word(0, 0, 0), word(1, 0, 0)}));
    }

    // Un cuadro puede empezar a mitad de un ciclo y llegar al siguiente.
    void TestAFrameStartedMidCycleNeedsTheNextPacketToo() {
        LinkPipe master(0, 2), slave(1, 2);
        connectPipes(master, slave);
        for (int cycle = 0; cycle < 2; ++cycle) {
            runCycle(slave, 1, cycle);
            runCycle(master, 0, cycle);
        }
        const auto packets = slave.takeOutgoing();
        QCOMPARE(packets.size(), size_t(2));
        master.receive(packets[0]); // solo el ciclo 0
        QVERIFY(master.ready());
        master.transfer(0xEEEE);
        master.transfer(word(0, 2, 0));
        QVERIFY(!master.ready()); // terminar este ciclo puede empezar el 3
        master.receive(packets[1]);
        QVERIFY(master.ready());
    }

    void TestSustainedLatencyOnlySlowsTheLink() {
        LinkPipe master(0, 2), slave(1, 2);
        connectPipes(master, slave);
        // Los paquetes llegan varios pasos tarde: se pierden pasos, no datos.
        std::deque<std::vector<LinkPacket>> toMaster, toSlave;
        LinkPipe* pipes[2] = {&master, &slave};
        int cycle[2] = {0, 0};
        std::vector<Pair> seen[2];
        for (int step = 0; step < 400 && (cycle[0] < 30 || cycle[1] < 30); ++step) {
            for (int i = 0; i < 2; ++i) {
                if (cycle[i] >= 30 || !pipes[i]->ready()) continue;
                const auto data = runCycle(*pipes[i], i, cycle[i]++);
                seen[i].insert(seen[i].end(), data.begin() + 1, data.end());
            }
            toSlave.push_back(master.takeOutgoing());
            toMaster.push_back(slave.takeOutgoing());
            if (toSlave.size() > 5) {
                for (const auto& packet : toSlave.front()) slave.receive(packet);
                for (const auto& packet : toMaster.front()) master.receive(packet);
                toSlave.pop_front();
                toMaster.pop_front();
            }
        }
        QCOMPARE(cycle[0], 30);
        QCOMPARE(cycle[1], 30);
        QVERIFY(seen[0] == seen[1]);
        QCOMPARE(seen[0].back(), (Pair{word(0, 27, 7), word(1, 27, 7)}));
    }

    void TestANewHandshakeEmptiesTheQueue() {
        LinkPipe master(0, 1), slave(1, 1);
        connectPipes(master, slave);
        for (int cycle = 0; cycle < 3; ++cycle) {
            runCycle(master, 0, cycle);
            runCycle(slave, 1, cycle);
            deliver(master, slave);
            deliver(slave, master);
        }
        master.close();
        slave.close();
        QVERIFY(master.handshaking());
        QVERIFY(!slave.peerGreeting());
        connectPipes(master, slave);
        const auto first = runCycle(master, 0, 0);
        QCOMPARE(first[0], (Pair{0xB9A0, 0xB9A0}));
        QCOMPARE(first[1], (Pair{0, 0}));
    }

    void TestItIgnoresPacketsFromAnOlderEpoch() {
        LinkPipe master(0, 1), slave(1, 1);
        connectPipes(master, slave);
        runCycle(slave, 1, 0);
        const auto late = slave.takeOutgoing(); // época 1, llega tarde
        master.close();
        slave.close();
        connectPipes(master, slave);
        for (const auto& packet : late) master.receive(packet);
        runCycle(master, 0, 0);
        QVERIFY(!master.ready());
    }

    void TestTheSlaveCatchesUpAfterAMissedStart() {
        LinkPipe master(0, 1), slave(1, 1);
        slave.transfer(0xB9A0);
        deliver(slave, master);
        master.transfer(0x8FFF);
        master.takeOutgoing(); // el primer arranque no llega
        master.close();
        connectPipes(master, slave);
        QVERIFY(!slave.handshaking());
        runCycle(master, 0, 0);
        runCycle(slave, 1, 0);
        deliver(master, slave);
        deliver(slave, master);
        QVERIFY(master.ready());
        QVERIFY(slave.ready());
    }

    void TestTheDelayCoversOneWayLatencyPlusTwoFrames() {
        QCOMPARE(linkDelayFrames(0), 2);
        QCOMPARE(linkDelayFrames(100), 5);
        QCOMPARE(linkDelayFrames(200), 8);
        QCOMPARE(linkDelayFrames(10000), 60);
    }

    void TestFiveSecondsWithoutDataExpire() {
        LinkWatchdog watchdog;
        QVERIFY(!watchdog.expired(false, 1000));
        QVERIFY(!watchdog.expired(false, 6000));
        QVERIFY(watchdog.expired(false, 6001));
        QVERIFY(!watchdog.expired(true, 7000)); // avanzar reinicia la cuenta
        QVERIFY(!watchdog.expired(false, 20000));
    }

    void TestPacketsSurviveJsonAndGarbageIsRejected() {
        const LinkPacket sent{LinkPacket::Kind::Words, 3, 70000, {1, 2, 3, 4, 5, 6, 7, 0xFFFF}};
        const auto got = linkPacketFromJson(linkPacketToJson(sent));
        QVERIFY(got.has_value());
        QVERIFY(got->kind == sent.kind && got->epoch == 3 && got->cycle == 70000 && got->words == sent.words);

        const QJsonObject good = linkPacketToJson(sent);
        const auto with = [&](const char* key, const QJsonValue& value) {
            QJsonObject bad = good;
            bad.insert(key, value);
            return linkPacketFromJson(bad).has_value();
        };
        QVERIFY(!with("kind", 7));
        QVERIFY(!with("epoch", -1));
        QVERIFY(!with("cycle", "x"));
        QVERIFY(!with("words", QJsonArray{1, 2}));
        QVERIFY(!with("words", QJsonArray{1, 2, 3, 4, 5, 6, 7, 70000}));
        QVERIFY(!linkPacketFromJson(QJsonObject{{"delay", 5}}).has_value());
    }

    void TestAGreetingIsForgottenAfter30Frames() {
        LinkPipe master(0, 2), slave(1, 2);
        master.transfer(0xB9A0);
        deliver(master, slave);
        for (int i = 0; i < 29; ++i) slave.tickFrame();
        QVERIFY(slave.peerGreeting());
        slave.tickFrame();
        QVERIFY(!slave.peerGreeting());
    }
};

QTEST_GUILESS_MAIN(LinkPipeTest)
#include "link_pipe_test.moc"
