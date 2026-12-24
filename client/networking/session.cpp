#include "client/networking/session.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace {

bool sameGameState(const GameState& a, const GameState& b) {
    return a.valid == b.valid && a.map_id == b.map_id && a.x == b.x && a.y == b.y &&
           a.direction == b.direction && a.movement == b.movement;
}

} // namespace

bool Session::shouldBroadcast(uint64_t now_ms, const GameState& state, uint64_t min_interval_ms) {
    if (!state.valid) {
        return false;
    }
    const bool changed = !hasLast_ || !sameGameState(lastState_, state);
    if (!changed && (now_ms < lastSentMs_ || now_ms - lastSentMs_ < min_interval_ms)) {
        return false;
    }
    hasLast_ = true;
    lastSentMs_ = now_ms;
    lastState_ = state;
    return true;
}

std::string Session::serializeStateUpdate(const PlayerState& player) const {
    QJsonObject obj;
    obj.insert("player_id", QString::fromStdString(player.player_id));
    obj.insert("map_id", static_cast<qint64>(player.state.map_id));
    obj.insert("x", player.state.x);
    obj.insert("y", player.state.y);
    obj.insert("direction", QString::fromStdString(player.state.direction));
    obj.insert("movement", QString::fromStdString(player.state.movement));
    obj.insert("timestamp_ms", static_cast<qint64>(player.timestamp_ms));
    return QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString();
}
