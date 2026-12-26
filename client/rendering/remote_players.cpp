#include "client/rendering/remote_players.h"

#include <algorithm>
#include <cmath>

namespace {

// Duración de una casilla a 16 ms por frame (el ritmo del bucle del cliente).
// Caminar (16 frames) y correr (8) se midieron en el juego; bici y surf son los
// valores de FireRed y falta confirmarlos en Unbound.
uint64_t stepMs(const std::string& avatarMode) {
    if (avatarMode == "run" || avatarMode == "surf") return 128;
    if (avatarMode == "mach_bike") return 64;
    return 256;
}

} // namespace

std::pair<double, double> RemotePlayerLayer::Track::at(uint64_t now_ms) const {
    if (durationMs == 0 || now_ms >= startMs + durationMs) return {toX, toY};
    const double alpha = now_ms <= startMs ? 0.0 : static_cast<double>(now_ms - startMs) / durationMs;
    return {fromX + (toX - fromX) * alpha, fromY + (toY - fromY) * alpha};
}

void RemotePlayerLayer::advance(Track& track, const GameState& previous, const GameState& next, uint64_t now_ms) {
    const bool wasMoving = track.stepping(now_ms) || previous.movement == "moving";
    const bool sameMap = previous.map_id == next.map_id;
    const int distance = std::abs(static_cast<int>(next.x) - previous.x) +
                         std::abs(static_cast<int>(next.y) - previous.y);
    if (!sameMap || distance > 2) { // warp o cambio de mapa: sin deslizamiento
        track = Track{};
        track.toX = next.x;
        track.toY = next.y;
        track.movingSinceMs = now_ms;
        return;
    }
    if (!wasMoving) track.movingSinceMs = now_ms;
    if (distance == 0) return; // latido: el paso en curso continúa
    const auto current = track.at(now_ms);
    track.fromX = current.first;
    track.fromY = current.second;
    track.toX = next.x;
    track.toY = next.y;
    track.startMs = now_ms;
    track.durationMs = stepMs(next.avatar_mode) * static_cast<uint64_t>(distance);
}

void RemotePlayerLayer::updateLocal(const GameState& local, uint64_t now_ms) {
    if (local.valid) {
        if (hasLocal_) {
            advance(camera_, local_, local, now_ms);
        } else {
            camera_ = Track{};
            camera_.toX = local.x;
            camera_.toY = local.y;
        }
    }
    local_ = local;
    hasLocal_ = local.valid;
}

std::pair<double, double> RemotePlayerLayer::cameraPosition(uint64_t now_ms) const {
    return camera_.at(now_ms);
}

PlayerMotion RemotePlayerLayer::motion(const std::string& playerId, uint64_t now_ms) const {
    PlayerMotion result;
    const auto player = players_.find(playerId);
    const auto track = tracks_.find(playerId);
    if (player == players_.end() || track == tracks_.end()) return result;
    result.stepping = track->second.stepping(now_ms);
    result.moving = result.stepping || player->second.state.movement == "moving";
    if (result.moving && now_ms > track->second.movingSinceMs) {
        result.elapsed_ms = now_ms - track->second.movingSinceMs;
    }
    return result;
}

void RemotePlayerLayer::onPlayerStateUpdate(const PlayerState& player) {
    if (!player.state.valid || player.player_id.empty()) {
        return;
    }
    const auto existing = players_.find(player.player_id);
    Track& track = tracks_[player.player_id];
    if (existing != players_.end()) {
        advance(track, existing->second.state, player.state, player.timestamp_ms);
    } else {
        track.toX = player.state.x;
        track.toY = player.state.y;
        track.movingSinceMs = player.timestamp_ms;
    }
    players_[player.player_id] = player;
}

void RemotePlayerLayer::removePlayer(const std::string& playerId) {
    players_.erase(playerId);
    tracks_.erase(playerId);
}

void RemotePlayerLayer::pruneStale(uint64_t now_ms, uint64_t timeout_ms) {
    for (auto it = players_.begin(); it != players_.end();) {
        const uint64_t ts = it->second.timestamp_ms;
        if (now_ms < ts || now_ms - ts >= timeout_ms) {
            tracks_.erase(it->first);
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
    const auto track = tracks_.find(player.player_id);
    if (track == tracks_.end()) {
        return {static_cast<double>(player.state.x), static_cast<double>(player.state.y)};
    }
    return track->second.at(now_ms);
}
