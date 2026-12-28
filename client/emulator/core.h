#ifndef PPW_EMULATOR_CORE_H
#define PPW_EMULATOR_CORE_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "adapters/gba/gen3/gen3_adapter.h"
#include "client/rendering/remote_players.h"
#include "client/rendering/sprite_overlay.h"
#include "link/direct_start.h"

struct mCore;
class LinkCable;
class LinkPipe;

// Envoltorio del core GBA de libmgba. La emulación siempre es local.
class EmulatorCore : public IMemoryReader, public GameBus {
public:
    EmulatorCore();
    ~EmulatorCore();

    EmulatorCore(const EmulatorCore&) = delete;
    EmulatorCore& operator=(const EmulatorCore&) = delete;

    // Con perfil se precargan de la ROM los gráficos de los jugadores.
    bool loadROM(const std::string& path, const std::string& savePath = {},
                 const PlayerSprites* sprites = nullptr);
    uint32_t read8(uint32_t addr) override;
    uint8_t load8(uint32_t addr) override { return static_cast<uint8_t>(read8(addr)); }
    void store8(uint32_t addr, uint8_t value) override;
    void setKeys(uint32_t keys);
    // false si no avanzó: con el cable puesto se espera al otro jugador.
    bool stepFrame();
    // Cable virtual. pipe debe vivir hasta disconnectCable() o closeROM().
    bool connectCable(LinkPipe* pipe);
    void disconnectCable();
    bool cableConnected() const;
    bool skipsIdleLoops() const;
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
    // Cómo saber que se ve el mapa: gMain.callback2 vale `overworld`.
    void setMapCheck(uint32_t callback2, uint32_t overworld) { callback2_ = callback2; overworld_ = overworld; }
    // false en pantallas completas (mochila, reloj, combate): ahí no hay nadie.
    bool onMap() { return !callback2_ || load32(callback2_) == overworld_; }
    // Si en el último frame compuesto el juego tapa ese píxel con texto o menú.
    bool coveredByUI(int x, int y) const {
        const size_t at = static_cast<size_t>(y) * 240u + static_cast<size_t>(x);
        return x >= 0 && x < 240 && y >= 0 && at < uiMask_.size() && uiMask_[at];
    }
    bool saveState(const std::string& path);
    bool closeROM();
    bool isLoaded() const;

private:
    void ensureFramebuffer();

    mCore* core_ = nullptr;
    LinkPipe* pipe_ = nullptr;
    std::unique_ptr<LinkCable> cable_;
    bool loaded_ = false;
    std::vector<uint32_t> framebuffer_; // lo escribe mGBA
    std::vector<uint32_t> composed_;    // copia donde se dibujan los remotos
    std::vector<uint8_t> uiMask_;
    uint32_t callback2_ = 0, overworld_ = 0;
    bool framebufferReady_ = false;
    SpriteAtlas spriteAtlas_;
    double audioPosition_ = 0.0; // fracción de muestra entre dos lecturas
};

#endif // PPW_EMULATOR_CORE_H
