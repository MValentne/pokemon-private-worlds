#ifndef PPW_EMULATOR_CORE_H
#define PPW_EMULATOR_CORE_H

#include <cstdint>
#include <string>
#include <vector>

#include "adapters/gba/pokemon-unbound/unbound_adapter.h"
#include "client/rendering/remote_players.h"
#include "client/rendering/sprite_overlay.h"

struct mCore;

// Envoltorio del core GBA de libmgba. La emulación siempre es local.
class EmulatorCore : public IMemoryReader {
public:
    EmulatorCore();
    ~EmulatorCore();

    EmulatorCore(const EmulatorCore&) = delete;
    EmulatorCore& operator=(const EmulatorCore&) = delete;

    bool loadROM(const std::string& path, const std::string& savePath = {});
    uint32_t read8(uint32_t addr) override;
    void setKeys(uint32_t keys);
    void stepFrame();
    FrameBuffer renderFrame(const RemotePlayerLayer& layer, uint16_t localX,
                            uint16_t localY, uint64_t now_ms,
                            const std::string& localGender = {},
                            const std::string& localDirection = {});
    std::string detectAvatarMode(const std::string& gender);
    bool saveState(const std::string& path);
    bool closeROM();
    bool isLoaded() const;

private:
    void ensureFramebuffer();

    mCore* core_ = nullptr;
    bool loaded_ = false;
    std::vector<uint32_t> framebuffer_;
    bool framebufferReady_ = false;
    SpriteAtlas spriteAtlas_;
};

#endif // PPW_EMULATOR_CORE_H
