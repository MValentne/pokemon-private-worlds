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

};

QTEST_MAIN(PresenceTest)
#include "presence_test.moc"
