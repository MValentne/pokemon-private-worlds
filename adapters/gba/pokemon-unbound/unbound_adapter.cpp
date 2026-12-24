#include "adapters/gba/pokemon-unbound/unbound_adapter.h"

#include <algorithm>
#include <cctype>

namespace {
constexpr uint32_t kEWRAMStart = 0x02000000;
constexpr uint32_t kEWRAMEnd = 0x02040000;
constexpr uint32_t kMaxCoord = 0x3FF;
constexpr uint16_t kKeyRight = 0x0010;
constexpr uint16_t kKeyLeft = 0x0020;
constexpr uint16_t kKeyUp = 0x0040;
constexpr uint16_t kKeyDown = 0x0080;

bool isSHA256Hex(const std::string& s) {
    if (s.size() != 64) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isxdigit(c) != 0;
    });
}

bool equalIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}
} // namespace

UnboundAdapter::UnboundAdapter(IMemoryReader& memory, std::string expectedSHA256)
    : memory_(memory), expectedSHA256_(std::move(expectedSHA256)) {}

bool UnboundAdapter::isCompatible(const std::string& romSHA256) {
    return isSHA256Hex(expectedSHA256_) && isSHA256Hex(romSHA256) &&
           equalIgnoreCase(expectedSHA256_, romSHA256);
}

uint32_t UnboundAdapter::read8(uint32_t addr) { return memory_.read8(addr) & 0xFFu; }

uint16_t UnboundAdapter::read16(uint32_t addr) {
    return static_cast<uint16_t>(read8(addr) | (read8(addr + 1) << 8));
}

uint32_t UnboundAdapter::read32(uint32_t addr) {
    return read8(addr) | (read8(addr + 1) << 8) | (read8(addr + 2) << 16) |
           (read8(addr + 3) << 24);
}

GameState UnboundAdapter::readGameState() {
    GameState state;
    const uint32_t sb1 = read32(ADDR_SAVE_BLOCK1_PTR);
    if (sb1 < kEWRAMStart || sb1 > kEWRAMEnd - 0x0C) return state;

    const int8_t mapGroup = static_cast<int8_t>(read8(sb1 + 0x04));
    const int8_t mapNum = static_cast<int8_t>(read8(sb1 + 0x05));
    const int8_t warpId = static_cast<int8_t>(read8(sb1 + 0x06));
    const uint16_t x = read16(sb1 + 0x00);
    const uint16_t y = read16(sb1 + 0x02);
    if (mapGroup < 0 || mapNum < 0 || x > kMaxCoord || y > kMaxCoord) return state;

    const uint16_t keys = read16(ADDR_HELD_KEYS);
    const uint16_t dirKeys = keys & (kKeyRight | kKeyLeft | kKeyUp | kKeyDown);
    if (dirKeys & kKeyRight) lastDirection_ = "right";
    else if (dirKeys & kKeyLeft) lastDirection_ = "left";
    else if (dirKeys & kKeyUp) lastDirection_ = "up";
    else if (dirKeys & kKeyDown) lastDirection_ = "down";
    state.direction = lastDirection_;
    state.movement = dirKeys ? "moving" : "idle";
    // Unbound usa carrera por defecto: B mantiene caminar mientras se mueve.
    state.avatar_mode = dirKeys ? ((keys & KEY_B) != 0u ? "walk" : "run") : "walk";

    state.map_id = (static_cast<uint32_t>(mapGroup) << 8) | static_cast<uint32_t>(mapNum);
    state.x = x;
    state.y = y;

    const uint32_t sb2 = read32(ADDR_SAVE_BLOCK2_PTR);
    if (sb2 >= kEWRAMStart && sb2 <= kEWRAMEnd - 0x0C) {
        // SaveBlock2.playerGender (layout FireRed/pokeemerald): 0 = male, 1 = female.
        const uint32_t genderByte = read8(sb2 + 0x08);
        if (genderByte == 0u) state.gender = "male";
        else if (genderByte == 1u) state.gender = "female";
        else state.gender = "unknown";
    } else {
        state.gender = "unknown";
    }

    (void)warpId;
    state.valid = true;
    return state;
}
