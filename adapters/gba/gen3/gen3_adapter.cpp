#include "adapters/gba/gen3/gen3_adapter.h"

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

Gen3Adapter::Gen3Adapter(IMemoryReader& memory, GameMemory addresses, std::string romSHA256)
    : memory_(memory), addresses_(addresses), expectedSHA256_(std::move(romSHA256)) {}

bool Gen3Adapter::isCompatible(const std::string& romSHA256) {
    return isSHA256Hex(expectedSHA256_) && isSHA256Hex(romSHA256) &&
           equalIgnoreCase(expectedSHA256_, romSHA256);
}

uint32_t Gen3Adapter::read8(uint32_t addr) { return memory_.read8(addr) & 0xFFu; }

uint16_t Gen3Adapter::read16(uint32_t addr) {
    return static_cast<uint16_t>(read8(addr) | (read8(addr + 1) << 8));
}

uint32_t Gen3Adapter::read32(uint32_t addr) {
    return read8(addr) | (read8(addr + 1) << 8) | (read8(addr + 2) << 16) |
           (read8(addr + 3) << 24);
}

GameState Gen3Adapter::readGameState() {
    GameState state;
    const uint32_t sb1 = read32(addresses_.saveBlock1Ptr);
    if (sb1 < kEWRAMStart || sb1 > kEWRAMEnd - 0x0C) return state;

    const int8_t mapGroup = static_cast<int8_t>(read8(sb1 + 0x04));
    const int8_t mapNum = static_cast<int8_t>(read8(sb1 + 0x05));
    const int8_t warpId = static_cast<int8_t>(read8(sb1 + 0x06));
    const uint16_t x = read16(sb1 + 0x00);
    const uint16_t y = read16(sb1 + 0x02);
    if (mapGroup < 0 || mapNum < 0 || x > kMaxCoord || y > kMaxCoord) return state;

    const uint16_t keys = read16(addresses_.heldKeys);
    const uint16_t dirKeys = keys & (kKeyRight | kKeyLeft | kKeyUp | kKeyDown);
    if (dirKeys & kKeyRight) lastDirection_ = "right";
    else if (dirKeys & kKeyLeft) lastDirection_ = "left";
    else if (dirKeys & kKeyUp) lastDirection_ = "up";
    else if (dirKeys & kKeyDown) lastDirection_ = "down";
    state.direction = lastDirection_;
    state.movement = dirKeys ? "moving" : "idle";
    const bool running = ((keys & KEY_B) != 0u) != addresses_.runsByDefault;
    state.avatar_mode = dirKeys && running ? "run" : "walk";

    state.map_id = (static_cast<uint32_t>(mapGroup) << 8) | static_cast<uint32_t>(mapNum);
    state.x = x;
    state.y = y;

    const uint32_t sb2 = read32(addresses_.saveBlock2Ptr);
    if (sb2 >= kEWRAMStart && sb2 <= kEWRAMEnd - 0x0C) {
        // SaveBlock2.playerGender (layout FireRed/pokeemerald): 0 = male, 1 = female.
        const uint32_t genderByte = read8(sb2 + 0x08);
        if (genderByte == 0u) state.gender = "male";
        else if (genderByte == 1u) state.gender = "female";
        else state.gender = "unknown";
    } else {
        state.gender = "unknown";
    }

    if (addresses_.look) state.look = read16(addresses_.look);

    (void)warpId;
    state.valid = true;
    return state;
}
