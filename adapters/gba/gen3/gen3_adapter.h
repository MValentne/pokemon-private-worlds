#ifndef PPW_ADAPTERS_GBA_GEN3_ADAPTER_H
#define PPW_ADAPTERS_GBA_GEN3_ADAPTER_H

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
    std::string gender = "unknown";
    // Estado visual independiente de las coordenadas: walk/run/mach_bike/
    // surf/field_move/fishing.
    std::string avatar_mode = "walk";
    // Aspecto elegido en los juegos que ofrecen varios; 0 = el de su género.
    uint16_t look = 0;
};

class IGameAdapter {
public:
    virtual ~IGameAdapter() = default;
    virtual GameState readGameState() = 0;
    virtual bool isCompatible(const std::string& romSHA256) = 0;
};

// Lectura de memoria del emulador; permite probar el adaptador con fixtures
// sin cargar una ROM en los tests.
class IMemoryReader {
public:
    virtual ~IMemoryReader() = default;
    virtual uint32_t read8(uint32_t addr) = 0;
};

// Direcciones de un juego concreto de 3.ª generación. Salen del catálogo
// (client/games/catalog.json) y se verifican empíricamente con cada ROM.
struct GameMemory {
    uint32_t saveBlock1Ptr = 0; // gSaveBlock1Ptr (IWRAM)
    uint32_t saveBlock2Ptr = 0; // gSaveBlock2Ptr (IWRAM)
    uint32_t heldKeys = 0;      // gMain.heldKeys
    bool runsByDefault = false; // con true, B hace caminar en vez de correr
    uint32_t look = 0;          // u16 con el aspecto elegido; 0 si el juego no lo tiene
};

// Disposición común a la 3.ª generación:
//   *gSaveBlock1Ptr + 0x00 = pos (s16 x, s16 y), + 0x04 = mapGroup, mapNum.
//   *gSaveBlock2Ptr + 0x08 = playerGender.
class Gen3Adapter : public IGameAdapter {
public:
    static constexpr uint16_t KEY_B = 0x0002;

    Gen3Adapter(IMemoryReader& memory, GameMemory addresses, std::string romSHA256);

    GameState readGameState() override;
    bool isCompatible(const std::string& romSHA256) override;

private:
    uint32_t read8(uint32_t addr);
    uint16_t read16(uint32_t addr);
    uint32_t read32(uint32_t addr);

    IMemoryReader& memory_;
    GameMemory addresses_;
    std::string expectedSHA256_;
    std::string lastDirection_ = "none";
};

#endif // PPW_ADAPTERS_GBA_GEN3_ADAPTER_H
