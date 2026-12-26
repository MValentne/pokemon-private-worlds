#ifndef PPW_CLIENT_NETWORKING_SESSION_H
#define PPW_CLIENT_NETWORKING_SESSION_H

#include <cstdint>
#include <string>

#include "adapters/gba/pokemon-unbound/unbound_adapter.h"

struct PlayerState {
    std::string player_id;
    GameState state;
    uint64_t timestamp_ms = 0;
    std::string name; // lo pone el servidor al reenviar
};

// Envía estado a ~10 Hz como máximo (incluye heartbeat para mantener presencia)
// y serializa los mensajes PLAYER_STATE_UPDATE del protocolo.
class Session {
public:
    void reset();
    bool shouldBroadcast(uint64_t now_ms, const GameState& state, uint64_t min_interval_ms = 100);
    std::string serializeStateUpdate(const PlayerState& player) const;

private:
    bool hasLast_ = false;
    uint64_t lastSentMs_ = 0;
};

#endif // PPW_CLIENT_NETWORKING_SESSION_H
