#include "client/rendering/remote_players.h"

namespace {

constexpr uint64_t kInterpolationWindowMs = 100;

} // namespace

void RemotePlayerLayer::updateLocal(const GameState& local) {
    local_ = local;
    hasLocal_ = local.valid;
}

void RemotePlayerLayer::onPlayerStateUpdate(const PlayerState& player) {
    if (!player.state.valid || player.player_id.empty()) {
        return;
    }
    const auto existing = players_.find(player.player_id);
    if (existing != players_.end()) {
        previousPositions_[player.player_id] = {existing->second.state.x, existing->second.state.y};
    }
    players_[player.player_id] = player;
}

void RemotePlayerLayer::removePlayer(const std::string& playerId) {
    players_.erase(playerId);
    previousPositions_.erase(playerId);
}

void RemotePlayerLayer::pruneStale(uint64_t now_ms, uint64_t timeout_ms) {
    for (auto it = players_.begin(); it != players_.end();) {
        const uint64_t ts = it->second.timestamp_ms;
        if (now_ms < ts || now_ms - ts >= timeout_ms) {
            previousPositions_.erase(it->first);
            it = players_.erase(it);
        } else {
            ++it;
        }
    }
}

std::vector<PlayerState> RemotePlayerLayer::visiblePlayers() const {
    std::vector<PlayerState> visible;
    if (!hasLocal_ || !local_.valid) {
        return visible;
    }
    for (const auto& [id, player] : players_) {
        if (player.state.valid && player.state.map_id == local_.map_id) {
            visible.push_back(player);
        }
    }
    return visible;
}

std::pair<double, double> RemotePlayerLayer::interpolate(const PlayerState& player, uint64_t now_ms) const {
    if (now_ms <= player.timestamp_ms) {
        return {static_cast<double>(player.state.x), static_cast<double>(player.state.y)};
    }
    const auto prev = previousPositions_.find(player.player_id);
    if (prev == previousPositions_.end()) {
        return {static_cast<double>(player.state.x), static_cast<double>(player.state.y)};
    }
    const double t = static_cast<double>(now_ms - player.timestamp_ms) / kInterpolationWindowMs;
    const double alpha = t < 1.0 ? t : 1.0;
    return {prev->second.first + (player.state.x - prev->second.first) * alpha,
            prev->second.second + (player.state.y - prev->second.second) * alpha};
}
