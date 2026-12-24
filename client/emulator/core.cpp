#include "emulator/core.h"
#include "application/saves.h"

#include <mgba/core/core.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

namespace {

std::string timestampSuffix() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

} // namespace

EmulatorCore::EmulatorCore() : core_(mCoreCreate(mPLATFORM_GBA)) {
    if (core_ && core_->init(core_)) {
        mCoreInitConfig(core_, "ppw");
    } else {
        core_ = nullptr;
    }
}

EmulatorCore::~EmulatorCore() {
    if (core_) {
        if (loaded_ && core_->unloadROM) {
            core_->unloadROM(core_);
        }
        if (core_->deinit) {
            // mGBA libera el propio mCore dentro de deinit().
            core_->deinit(core_);
        }
    }
}

bool EmulatorCore::loadROM(const std::string& path) {
    if (!core_ || !std::filesystem::is_regular_file(path)) {
        return false;
    }
    if (loaded_) {
        core_->unloadROM(core_);
        loaded_ = false;
    }
    if (!mCoreLoadFile(core_, path.c_str())) {
        return false;
    }
    // Sin reset() la CPU queda en PC=0 y runFrame() entra en la BIOS en bucle.
    if (core_->reset) {
        core_->reset(core_);
    }
    loaded_ = true;
    return true;
}

uint32_t EmulatorCore::read8(uint32_t addr) {
    if (!core_ || !loaded_ || !core_->busRead8) {
        return 0;
    }
    return core_->busRead8(core_, addr);
}

void EmulatorCore::stepFrame() {
    if (core_ && loaded_ && core_->runFrame) {
        core_->runFrame(core_);
    }
}

bool EmulatorCore::saveState(const std::string& path) {
    if (!core_ || !loaded_ || !core_->stateSize || !core_->saveState) {
        return false;
    }
    const size_t size = core_->stateSize(core_);
    if (size == 0) {
        return false;
    }
    std::vector<uint8_t> buffer(size);
    if (!core_->saveState(core_, buffer.data())) {
        return false;
    }

    const std::filesystem::path target(path);
    if (std::filesystem::exists(target) && !backupSave(path)) {
        return false;
    }
    const std::string temp = path + ".tmp." + timestampSuffix();
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }
        out.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        if (!out) {
            std::remove(temp.c_str());
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, target, ec);
    if (ec) {
        std::remove(temp.c_str());
        return false;
    }
    return true;
}

bool EmulatorCore::isLoaded() const {
    return loaded_;
}
