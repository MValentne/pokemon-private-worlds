#include "client/networking/session.h"

#include <QJsonDocument>
#include <QJsonObject>

void Session::reset() {
    hasLast_ = false;
    lastSentMs_ = 0;
}

bool Session::shouldBroadcast(uint64_t now_ms, const GameState& state, uint64_t min_interval_ms) {
    if (!state.valid) {
        return false;
    }
    if (hasLast_ && (now_ms < lastSentMs_ || now_ms - lastSentMs_ < min_interval_ms)) {
        return false;
    }
    hasLast_ = true;
    lastSentMs_ = now_ms;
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
    obj.insert("gender", QString::fromStdString(player.state.gender.empty() ? "unknown" : player.state.gender));
    obj.insert("avatar_mode", QString::fromStdString(player.state.avatar_mode.empty() ? "walk" : player.state.avatar_mode));
    if (player.state.look) obj.insert("look", player.state.look);
    obj.insert("timestamp_ms", static_cast<qint64>(player.timestamp_ms));
    return QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString();
}
