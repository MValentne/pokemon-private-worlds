#include <QtTest/QtTest>

#include <QJsonDocument>
#include <QJsonObject>

#include <string>

#include "adapters/gba/pokemon-unbound/unbound_adapter.h"
#include "client/networking/session.h"
#include "client/rendering/remote_players.h"

namespace {

GameState makeState(uint32_t mapId, uint16_t x, uint16_t y) {
    return GameState{mapId, x, y, "down", "idle", true};
}

} // namespace

class PresenceTest : public QObject {
    Q_OBJECT

private slots:
    void TestRemotePlayerRenderedOnlyOnSameMap() {
        RemotePlayerLayer layer;
        layer.updateLocal(makeState(3, 10, 20));
        layer.onPlayerStateUpdate(PlayerState{"a", makeState(3, 12, 20), 1000});
        layer.onPlayerStateUpdate(PlayerState{"b", makeState(9, 12, 20), 1000});
        GameState invalid = makeState(3, 100, 100);
        invalid.valid = false;
        layer.onPlayerStateUpdate(PlayerState{"c", invalid, 1000});

        const auto visible = layer.visiblePlayers();
        QCOMPARE(visible.size(), 1u);
        QCOMPARE(visible.front().player_id, std::string("a"));
    }

    void TestStalePlayerRemovedAfterTimeout() {
        RemotePlayerLayer layer;
        layer.updateLocal(makeState(3, 10, 20));
        layer.onPlayerStateUpdate(PlayerState{"a", makeState(3, 12, 20), 1000});
        layer.onPlayerStateUpdate(PlayerState{"b", makeState(3, 14, 20), 4500});

        layer.pruneStale(5000, 3000);
        const auto visible = layer.visiblePlayers();
        QCOMPARE(visible.size(), 1u);
        QCOMPARE(visible.front().player_id, std::string("b"));
    }

    void TestLocalStateBroadcastThrottled() {
        Session session;
        const GameState state = makeState(3, 10, 20);
        QVERIFY(session.shouldBroadcast(1000, state, 100));
        QVERIFY(!session.shouldBroadcast(1050, state, 100));
        QVERIFY(!session.shouldBroadcast(1099, state, 100));
        QVERIFY(session.shouldBroadcast(1100, state, 100));

        GameState moved = makeState(3, 11, 20);
        moved.gender = "female";
        moved.avatar_mode = "surf";
        QVERIFY(!session.shouldBroadcast(1110, moved, 100));
        QVERIFY(session.shouldBroadcast(1200, moved, 100));

        const std::string json = session.serializeStateUpdate(PlayerState{"p1", moved, 1200});
        const QJsonObject obj = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
        QCOMPARE(obj.value("player_id").toString().toStdString(), std::string("p1"));
        QCOMPARE(obj.value("map_id").toInt(), 3);
        QCOMPARE(obj.value("x").toInt(), 11);
        QCOMPARE(obj.value("y").toInt(), 20);
        QCOMPARE(obj.value("gender").toString().toStdString(), std::string("female"));
        QCOMPARE(obj.value("avatar_mode").toString().toStdString(), std::string("surf"));
        QCOMPARE(obj.value("timestamp_ms").toDouble(), 1200.0);
    }

    void TestPlayerLeftRemovesPresence() {
        RemotePlayerLayer layer;
        layer.updateLocal(makeState(3, 10, 20));
        layer.onPlayerStateUpdate(PlayerState{"a", makeState(3, 12, 20), 1000});
        layer.removePlayer("a");
        QVERIFY(layer.visiblePlayers().empty());
    }

    void TestTileStepIsInterpolatedOverItsDurationDespiteHeartbeats() {
        RemotePlayerLayer layer;
        layer.updateLocal(makeState(3, 10, 20), 0);
        GameState walking = makeState(3, 12, 20);
        walking.movement = "moving";
        walking.avatar_mode = "walk";
        layer.onPlayerStateUpdate(PlayerState{"a", walking, 1000});
        walking.x = 13;
        layer.onPlayerStateUpdate(PlayerState{"a", walking, 2000});

        // Caminar tarda 256 ms por casilla; un latido repetido no lo corta.
        layer.onPlayerStateUpdate(PlayerState{"a", walking, 2100});
        const PlayerState latest = layer.visiblePlayers().front();
        QCOMPARE(layer.interpolate(latest, 2128).first, 12.5);
        QCOMPARE(layer.interpolate(latest, 2256).first, 13.0);
        QCOMPARE(layer.interpolate(latest, 9000).first, 13.0);
    }

    void TestRunningStepsAreFasterAndTeleportsSnap() {
        RemotePlayerLayer layer;
        layer.updateLocal(makeState(3, 10, 20), 0);
        GameState running = makeState(3, 12, 20);
        running.avatar_mode = "run";
        layer.onPlayerStateUpdate(PlayerState{"a", running, 1000});
        running.x = 13;
        layer.onPlayerStateUpdate(PlayerState{"a", running, 2000});
        QCOMPARE(layer.interpolate(layer.visiblePlayers().front(), 2064).first, 12.5);

        running.x = 30; // warp: no se desliza por el mapa
        layer.onPlayerStateUpdate(PlayerState{"a", running, 3000});
        QCOMPARE(layer.interpolate(layer.visiblePlayers().front(), 3000).first, 30.0);
    }

    void TestMotionClockRunsContinuouslyAndStops() {
        RemotePlayerLayer layer;
        layer.updateLocal(makeState(3, 10, 20), 0);
        GameState state = makeState(3, 12, 20);
        layer.onPlayerStateUpdate(PlayerState{"a", state, 1000});
        QVERIFY(!layer.motion("a", 1000).moving);

        state.x = 13;
        state.movement = "moving";
        layer.onPlayerStateUpdate(PlayerState{"a", state, 2000});
        state.x = 14;
        layer.onPlayerStateUpdate(PlayerState{"a", state, 2256});
        const auto motion = layer.motion("a", 2300);
        QVERIFY(motion.moving);
        QVERIFY(motion.stepping);
        QCOMPARE(motion.elapsed_ms, static_cast<uint64_t>(300));

        state.movement = "idle";
        layer.onPlayerStateUpdate(PlayerState{"a", state, 2400});
        QVERIFY(layer.motion("a", 2400).moving); // termina el paso en curso
        QVERIFY(!layer.motion("a", 3000).moving);

        state.movement = "moving"; // contra una pared: se mueve sin avanzar
        layer.onPlayerStateUpdate(PlayerState{"a", state, 4000});
        QVERIFY(layer.motion("a", 4100).moving);
        QVERIFY(!layer.motion("a", 4100).stepping);
    }

    void TestLocalCameraScrollsWithTheLocalStep() {
        RemotePlayerLayer layer;
        layer.updateLocal(makeState(3, 10, 20), 1000);
        QCOMPARE(layer.cameraPosition(1000).first, 10.0);
        GameState next = makeState(3, 11, 20);
        next.avatar_mode = "walk";
        layer.updateLocal(next, 2000);
        layer.updateLocal(next, 2016);
        QCOMPARE(layer.cameraPosition(2128).first, 10.5);
        QCOMPARE(layer.cameraPosition(2256).first, 11.0);
        layer.updateLocal(makeState(4, 2, 2), 2300); // cambio de mapa
        QCOMPARE(layer.cameraPosition(2300).first, 2.0);
    }
};

QTEST_MAIN(PresenceTest)
#include "presence_test.moc"
