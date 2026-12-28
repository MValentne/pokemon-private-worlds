#include "emulator/core.h"
#include "emulator/link_cable.h"
#include "link/link_pipe.h"
#include "application/saves.h"

#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba-util/audio-buffer.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/input.h>
#undef CXX_GUARD_START
#undef CXX_GUARD_END
#define CXX_GUARD_START
#define CXX_GUARD_END
#include <mgba/internal/gba/renderers/video-software.h>
#undef CXX_GUARD_START
#undef CXX_GUARD_END

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

// Prefijo verificado de struct GBACore (src/gba/core.c): el mCore se asocia
// inicialmente al dummy renderer, que devuelve un buffer nulo; necesitamos el
// software renderer para compositar sprites sobre los píxeles del juego.
struct LocalGBACore {
    struct mCore d;
    struct GBAVideoRenderer dummyRenderer;
    struct GBAVideoSoftwareRenderer renderer;
};

extern "C" void GBAVideoAssociateRenderer(struct GBAVideo*, struct GBAVideoRenderer*);

namespace {

constexpr int kGBAWidth = 240;
constexpr int kGBAHeight = 160;

std::string timestampSuffix() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

// Sin registro propio, mGBA imprime hasta cada DMA y llamada a la BIOS.
void logOnlyProblems(mLogger*, int category, mLogLevel level, const char* format, va_list args) {
    if (!(level & (mLOG_FATAL | mLOG_ERROR | mLOG_WARN))) {
        return;
    }
    std::fprintf(stderr, "mGBA %s: ", mLogCategoryName(category));
    std::vfprintf(stderr, format, args);
    std::fputc('\n', stderr);
}

mLogger logger = {logOnlyProblems, nullptr};

} // namespace

EmulatorCore::EmulatorCore() {
    mLogSetDefaultLogger(&logger);
    core_ = mCoreCreate(mPLATFORM_GBA);
    if (core_ && core_->init(core_)) {
        mCoreInitConfig(core_, "ppw");
    } else {
        core_ = nullptr;
    }
}

EmulatorCore::~EmulatorCore() {
    if (core_) {
        closeROM();
        if (loaded_ && core_->unloadROM) {
            core_->unloadROM(core_);
        }
        if (core_->deinit) {
            // mGBA libera el propio mCore dentro de deinit().
            core_->deinit(core_);
        }
    }
}

bool EmulatorCore::loadROM(const std::string& path, const std::string& savePath,
                           const PlayerSprites* sprites) {
    if (!core_ || !std::filesystem::is_regular_file(path)) {
        return false;
    }
    if (loaded_) {
        if (!closeROM()) return false;
    }
    if (!mCoreLoadFile(core_, path.c_str())) {
        return false;
    }
    // Sin reset() la CPU queda en PC=0 y runFrame() entra en la BIOS en bucle.
    if (core_->reset) {
        core_->reset(core_);
    }
    if (!savePath.empty()) {
        const std::filesystem::path target(savePath);
        std::error_code ec;
        if (!target.parent_path().empty()) {
            std::filesystem::create_directories(target.parent_path(), ec);
        }
        const SaveFileStatus saveStatus = ec ? SaveFileStatus::IOError : validateSaveFile(savePath);
        const bool backupOk = (saveStatus == SaveFileStatus::Missing) ||
                              (saveStatus == SaveFileStatus::Valid && backupSave(savePath));
        if (!backupOk || !mCoreLoadSaveFile(core_, savePath.c_str(), false)) {
            core_->unloadROM(core_);
            return false;
        }
    }
    framebufferReady_ = false;
    spriteAtlas_.clear();
    ensureFramebuffer();
    loaded_ = true;
    // Precarga ambos géneros y las 4 direcciones directamente desde la ROM local
    // (sin assets en el repo). Si falla, se mantiene fallback al atlas OAM/avatar.
    if (sprites) {
        GbaSpriteExtractor::loadPlayerModesFromROM(*this, *sprites, spriteAtlas_);
        GbaSpriteExtractor::loadSurfMount(*this, sprites->surfMountTemplate, sprites->paletteTable,
                                          spriteAtlas_, sprites->surfMountPaletteTag);
        if (sprites->surfMountFemalePaletteTag) {
            GbaSpriteExtractor::loadSurfMount(*this, sprites->surfMountTemplate, sprites->paletteTable,
                                              spriteAtlas_, sprites->surfMountFemalePaletteTag, "mount_female");
        }
    }
    return true;
}

bool EmulatorCore::closeROM() {
    if (!loaded_) {
        return true;
    }
    if (!core_ || !core_->unloadROM) {
        return false;
    }
    // El core escribe el save de cartucho en el VFile asociado; unloadROM
    // unmap/close ese archivo y fuerza el cierre antes de salir o cambiar ROM.
    disconnectCable();
    core_->unloadROM(core_);
    loaded_ = false;
    framebufferReady_ = false;
    spriteAtlas_.clear();
    return true;
}

void EmulatorCore::ensureFramebuffer() {
    if (!core_ || !core_->board || framebufferReady_) {
        return;
    }
    framebuffer_.assign(static_cast<size_t>(kGBAWidth) * static_cast<size_t>(kGBAHeight), 0u);
    auto* gc = reinterpret_cast<LocalGBACore*>(core_);
    gc->renderer.outputBuffer = framebuffer_.data();
    gc->renderer.outputBufferStride = kGBAWidth;
    auto* gba = static_cast<struct GBA*>(core_->board);
    GBAVideoAssociateRenderer(&gba->video, &gc->renderer.d);
    framebufferReady_ = true;
}

void EmulatorCore::store8(uint32_t addr, uint8_t value) {
    if (core_ && loaded_ && core_->busWrite8) core_->busWrite8(core_, addr, value);
}

uint32_t EmulatorCore::read8(uint32_t addr) {
    if (!core_ || !loaded_ || !core_->busRead8) {
        return 0;
    }
    return core_->busRead8(core_, addr);
}

void EmulatorCore::setKeys(uint32_t keys) {
    if (core_ && loaded_ && core_->setKeys) {
        core_->setKeys(core_, keys);
    }
}

bool EmulatorCore::stepFrame() {
    if (!core_ || !loaded_ || !core_->runFrame) return false;
    if (pipe_) {
        if (!pipe_->ready()) return false;
        pipe_->tickFrame();
    }
    ensureFramebuffer();
    core_->runFrame(core_);
    return true;
}

bool EmulatorCore::connectCable(LinkPipe* pipe) {
    if (!core_ || !loaded_ || !pipe || !core_->setPeripheral) return false;
    disconnectCable();
    pipe_ = pipe;
    cable_ = std::make_unique<LinkCable>(core_, *pipe, pipe->localId());
    return true;
}

void EmulatorCore::disconnectCable() {
    cable_.reset();
    pipe_ = nullptr;
}

bool EmulatorCore::cableConnected() const { return cable_ != nullptr; }

bool EmulatorCore::skipsIdleLoops() const {
    return core_ && loaded_ && static_cast<struct GBA*>(core_->board)->idleOptimization != IDLE_LOOP_IGNORE;
}

std::vector<int16_t> EmulatorCore::readAudio(unsigned outputRate) {
    if (!core_ || !loaded_ || !core_->getAudioBuffer || outputRate == 0) return {};
    struct mAudioBuffer* buffer = core_->getAudioBuffer(core_);
    const size_t available = mAudioBufferAvailable(buffer);
    if (available == 0) return {};
    std::vector<int16_t> input(available * 2);
    const size_t read = mAudioBufferRead(buffer, input.data(), available);
    const double step = static_cast<double>(core_->audioSampleRate(core_)) / outputRate;
    if (step <= 0.0) return {};
    std::vector<int16_t> output;
    output.reserve(static_cast<size_t>(read / step + 1) * 2);
    double at = audioPosition_;
    for (; at < static_cast<double>(read); at += step) {
        const size_t index = static_cast<size_t>(at) * 2;
        output.push_back(input[index]);
        output.push_back(input[index + 1]);
    }
    audioPosition_ = at - static_cast<double>(read);
    return output;
}

std::pair<uint16_t, uint16_t> EmulatorCore::mapScroll() const {
    if (!core_ || !loaded_ || !core_->rawRead16) {
        return {0, 0};
    }
    // Registros de solo escritura: el bus no los devuelve, la lectura cruda sí.
    // BG1 es una capa del mapa en los juegos Gen III.
    return {static_cast<uint16_t>(core_->rawRead16(core_, 0x04000014u, -1) & 0x1FFu),
            static_cast<uint16_t>(core_->rawRead16(core_, 0x04000016u, -1) & 0x1FFu)};
}

std::optional<AvatarPose> EmulatorCore::localPose(const GameState& state) {
    if (!core_ || !loaded_ || !spriteAtlas_.hasPreloaded()) return std::nullopt;
    return GbaSpriteExtractor::readLocalPose(*this, spriteAtlas_, spriteAtlas_.characterOf(state));
}

FrameBuffer EmulatorCore::renderFrame(const RemotePlayerLayer& layer, double localX,
                                      double localY, uint64_t now_ms,
                                      const std::string& localGender,
                                      const std::string& localDirection) {
    stepFrame();
    return composeFrame(layer, localX, localY, now_ms, localGender, localDirection);
}

FrameBuffer EmulatorCore::composeFrame(const RemotePlayerLayer& layer, double localX,
                                       double localY, uint64_t now_ms,
                                       const std::string& localGender,
                                       const std::string& localDirection) {
    ensureFramebuffer();
    if (!framebufferReady_) {
        return FrameBuffer{};
    }
    // El renderer solo reescribe las líneas que cambiaron: dibujar sobre su
    // buffer dejaría estelas.
    composed_ = framebuffer_;
    FrameBuffer frame{composed_.data(), static_cast<size_t>(kGBAWidth),
                      kGBAWidth, kGBAHeight};
    if (!spriteAtlas_.hasPreloaded() &&
        (localGender == "male" || localGender == "female") &&
        (localDirection == "down" || localDirection == "up" ||
         localDirection == "left" || localDirection == "right")) {
        SpriteSnapshot localSprite = GbaSpriteExtractor::extractFromMemory(*this);
        if (localSprite.valid()) {
            spriteAtlas_.store(localGender, localDirection, std::move(localSprite));
        }
    }
    uiMask_.clear();
    if (onMap()) {
        uint16_t hofs = 0, vofs = 0;
        if (core_->rawRead16) {
            hofs = static_cast<uint16_t>(core_->rawRead16(core_, 0x04000010u, -1) & 0x1FFu);
            vofs = static_cast<uint16_t>(core_->rawRead16(core_, 0x04000012u, -1) & 0x1FFu);
        }
        uiMask_ = SpriteOverlay::uiLayerMask(*this, hofs, vofs);
        if (!layer.visiblePlayers().empty()) {
            const auto localMask = GbaSpriteExtractor::localPlayerMask(*this);
            SpriteOverlay::drawWithAtlas(frame, layer, localX, localY, now_ms, spriteAtlas_, &localMask);
            // El texto y los menús quedan por encima de los demás.
            for (size_t i = 0; i < uiMask_.size() && i < composed_.size(); ++i) {
                if (uiMask_[i]) composed_[i] = framebuffer_[i];
            }
        }
    }
    return frame;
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
