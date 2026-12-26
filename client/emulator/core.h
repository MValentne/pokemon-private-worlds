#ifndef PPW_EMULATOR_CORE_H
#define PPW_EMULATOR_CORE_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "adapters/gba/gen3/gen3_adapter.h"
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

    // Con perfil se precargan de la ROM los gráficos de los jugadores.
    bool loadROM(const std::string& path, const std::string& savePath = {},
                 const PlayerSprites* sprites = nullptr);
    uint32_t read8(uint32_t addr) override;
    void setKeys(uint32_t keys);
    void stepFrame();
    // Sonido pendiente, estéreo intercalado y remuestreado a outputRate.
    std::vector<int16_t> readAudio(unsigned outputRate);
    // Avanza un frame y compone los jugadores remotos.
    FrameBuffer renderFrame(const RemotePlayerLayer& layer, double localX,
                            double localY, uint64_t now_ms,
                            const std::string& localGender = {},
                            const std::string& localDirection = {});
    // Compone sin avanzar: para quien ya llamó a stepFrame() y leyó el estado.
    FrameBuffer composeFrame(const RemotePlayerLayer& layer, double localX,
                             double localY, uint64_t now_ms,
                             const std::string& localGender = {},
                             const std::string& localDirection = {});
    std::optional<AvatarPose> localPose(const std::string& gender);
    // Scroll (HOFS, VOFS) del fondo del mapa que se ve en el frame actual.
    std::pair<uint16_t, uint16_t> mapScroll() const;
    bool saveState(const std::string& path);
    bool closeROM();
    bool isLoaded() const;

private:
    void ensureFramebuffer();

    mCore* core_ = nullptr;
    bool loaded_ = false;
    std::vector<uint32_t> framebuffer_; // lo escribe mGBA
    std::vector<uint32_t> composed_;    // copia donde se dibujan los remotos
    bool framebufferReady_ = false;
    SpriteAtlas spriteAtlas_;
    double audioPosition_ = 0.0; // fracción de muestra entre dos lecturas
};

#endif // PPW_EMULATOR_CORE_H
