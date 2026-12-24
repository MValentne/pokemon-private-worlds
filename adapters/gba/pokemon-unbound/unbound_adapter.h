#ifndef PPW_ADAPTERS_GBA_POKEMON_UNBOUND_UNBOUND_ADAPTER_H
#define PPW_ADAPTERS_GBA_POKEMON_UNBOUND_UNBOUND_ADAPTER_H

#include <cstdint>
#include <string>

// Estado de juego independiente del juego; lo produce el adaptador y lo consume
// la capa de presencia. Nunca contiene direcciones de memoria del emulador.
struct GameState {
    uint32_t map_id = 0;
    uint16_t x = 0;
    uint16_t y = 0;
    std::string direction;
    std::string movement;
    bool valid = false;
};

class IGameAdapter {
public:
    virtual ~IGameAdapter() = default;
    virtual GameState readGameState() = 0;
    virtual bool isCompatible(const std::string& romSHA256) = 0;
};

#endif // PPW_ADAPTERS_GBA_POKEMON_UNBOUND_UNBOUND_ADAPTER_H
