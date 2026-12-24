#ifndef PPW_CLIENT_RENDERING_REMOTE_PLAYERS_H
#define PPW_CLIENT_RENDERING_REMOTE_PLAYERS_H

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "client/networking/session.h"

// Mantiene la presencia de jugadores remotos y calcula qué sprites
// deben dibujarse sobre el frame del emulador (solo en el mismo mapa).
class RemotePlayerLayer {
public:
    void updateLocal(const GameState& local);
    void onPlayerStateUpdate(const PlayerState& player);
    void removePlayer(const std::string& playerId);
    void pruneStale(uint64_t now_ms, uint64_t timeout_ms = 3000);
    std::vector<PlayerState> visiblePlayers() const;
    std::pair<double, double> interpolate(const PlayerState& player, uint64_t now_ms) const;

private:
    GameState local_{};
    bool hasLocal_ = false;
    std::map<std::string, PlayerState> players_;
    std::map<std::string, std::pair<uint16_t, uint16_t>> previousPositions_;
};

#endif // PPW_CLIENT_RENDERING_REMOTE_PLAYERS_H
