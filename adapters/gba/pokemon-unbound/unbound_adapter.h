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
    std::string gender = "unknown";
    // Estado visual independiente de las coordenadas: walk/run/mach_bike/
    // surf/field_move/fishing.
    std::string avatar_mode = "walk";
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

// Direcciones verificadas empíricamente para Unbound 2.1.1+ (ver
// docs/reverse-engineering/unbound.md). IWRAM:
//   0x03005008 = gSaveBlock1Ptr, 0x0300500C = gSaveBlock2Ptr,
//   0x03003118 = gMain.heldKeys.
// EWRAM (0x02000000..0x02040000): *gSaveBlock1Ptr + 0x00 = pos (s16 x, s16 y),
//   + 0x04 = location (s8 mapGroup, s8 mapNum, s8 warpId, u8 pad, s16 x, s16 y).
class UnboundAdapter : public IGameAdapter {
public:
    static constexpr const char* SUPPORTED_ROM_SHA256 =
        "7aa25bbf568f7cfcf6ee1cf2e9e6ff637350b3d0705c2375cabb6baa7d9739f7";
    static constexpr uint32_t ADDR_SAVE_BLOCK1_PTR = 0x03005008;
    static constexpr uint32_t ADDR_SAVE_BLOCK2_PTR = 0x0300500C;
    static constexpr uint32_t ADDR_HELD_KEYS = 0x03003118;
    static constexpr uint16_t KEY_B = 0x0002;
    static constexpr uint32_t ADDR_GFX_TABLE = 0x088110E0;
    static constexpr uint32_t ADDR_PAL_TABLE = 0x08EB9E9C;
    static constexpr uint32_t ADDR_SURF_MOUNT_TEMPLATE = 0x083A556C;
    static constexpr uint32_t GFX_INDEX_MALE = 0;
    static constexpr uint32_t GFX_INDEX_FEMALE = 7;

    explicit UnboundAdapter(IMemoryReader& memory,
                            std::string expectedSHA256 = SUPPORTED_ROM_SHA256);

    GameState readGameState() override;
    bool isCompatible(const std::string& romSHA256) override;

private:
    uint32_t read8(uint32_t addr);
    uint16_t read16(uint32_t addr);
    uint32_t read32(uint32_t addr);

    IMemoryReader& memory_;
    std::string expectedSHA256_;
    std::string lastDirection_ = "none";
};

#endif // PPW_ADAPTERS_GBA_POKEMON_UNBOUND_UNBOUND_ADAPTER_H
