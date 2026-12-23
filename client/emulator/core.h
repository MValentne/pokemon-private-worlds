#ifndef PPW_EMULATOR_CORE_H
#define PPW_EMULATOR_CORE_H

#include <cstdint>
#include <string>

struct mCore;

// Envoltorio del core GBA de libmgba. La emulación siempre es local.
class EmulatorCore {
public:
    EmulatorCore();
    ~EmulatorCore();

    EmulatorCore(const EmulatorCore&) = delete;
    EmulatorCore& operator=(const EmulatorCore&) = delete;

    bool loadROM(const std::string& path);
    uint32_t read8(uint32_t addr);
    void stepFrame();
    bool saveState(const std::string& path);
    bool isLoaded() const;

private:
    mCore* core_ = nullptr;
    bool loaded_ = false;
};

#endif // PPW_EMULATOR_CORE_H
