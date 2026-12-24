#ifndef PPW_CLIENT_NETWORKING_SESSION_H
#define PPW_CLIENT_NETWORKING_SESSION_H

#include <cstdint>
#include <string>

#include "adapters/gba/pokemon-unbound/unbound_adapter.h"

struct PlayerState {
    std::string player_id;
    GameState state;
    uint64_t timestamp_ms = 0;
};

// Controla el envío de estado local a ~10 Hz solo cuando cambia,
// y serializa los mensajes PLAYER_STATE_UPDATE del protocolo.
class Session {
public:
    bool shouldBroadcast(uint64_t now_ms, const GameState& state, uint64_t min_interval_ms = 100);
    std::string serializeStateUpdate(const PlayerState& player) const;

private:
    bool hasLast_ = false;
    uint64_t lastSentMs_ = 0;
    GameState lastState_{};
};

#endif // PPW_CLIENT_NETWORKING_SESSION_H
