#ifndef PPW_CLIENT_RENDERING_SPRITE_EXTRACTOR_H
#define PPW_CLIENT_RENDERING_SPRITE_EXTRACTOR_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "adapters/gba/gen3/gen3_adapter.h"
#include "client/games/profile.h"

// Sprite RGBA/RGBX capturado en tiempo de ejecución desde la memoria de video
// local de GBA (OAM + OBJ VRAM + OBJ Palette RAM). El valor 0x00000000 indica
// píxel transparente. No se distribuye ni se envía por red.
struct SpriteSnapshot {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels; // width * height en formato RGBX de mGBA (0 = transparente).

    bool valid() const {
        return width > 0 && height > 0 &&
               pixels.size() == static_cast<size_t>(width) * static_cast<size_t>(height);
    }

    SpriteSnapshot flippedHorizontal() const;
};

// Un tramo de animación: el cuadro y cuántos frames de juego (1/60 s) dura.
struct AnimStep {
    SpriteSnapshot sprite;
    int ticks = 0;
};

// Lo que un gráfico concreto del jugador dice sobre su estado.
struct AvatarPose {
    std::string mode;      // walk, run, mach_bike, surf, field_move, fishing
    std::string direction; // down, up, left, right
};

// Caché local en memoria de sprites capturados por (gender, direction).
// Nunca reutiliza un sprite de otro género ni de una dirección incompatible
// (solo espeja horizontalmente left <-> right dentro del mismo género).
class SpriteAtlas {
public:
    void store(const std::string& gender, const std::string& direction, SpriteSnapshot sprite);
    void storePreloaded(const std::string& gender, const std::string& direction, SpriteSnapshot sprite,
                        const std::string& avatarMode = "walk");
    const SpriteSnapshot* resolve(const std::string& gender, const std::string& direction) const;
    const SpriteSnapshot* resolve(const std::string& gender, const std::string& direction,
                                  const std::string& avatarMode) const;
    // Clave de sus gráficos: el aspecto elegido si se conoce; si no, el género.
    std::string characterOf(const GameState& state) const;
    static std::string lookKey(uint16_t look) { return "look_" + std::to_string(look); }
    bool hasPreloaded() const { return preloaded_; }

    void storeAnimation(const std::string& gender, const std::string& direction,
                        const std::string& avatarMode, std::vector<AnimStep> steps);
    // Cuadro del ciclo en el instante dado; nullptr si no hay animación cargada.
    const SpriteSnapshot* animationFrame(const std::string& gender, const std::string& direction,
                                         const std::string& avatarMode, uint64_t elapsedMs) const;

    // Índice gráfico -> estado, para reconocer el cuadro que muestra el jugador
    // local. Si dos estados comparten gráfico gana el primero registrado.
    void storePose(const std::string& gender, const std::vector<uint8_t>& tiles, bool hFlip, AvatarPose pose);
    std::optional<AvatarPose> identify(const std::string& gender, const std::vector<uint8_t>& tiles,
                                       bool hFlip) const;
    void clear();

private:
    static std::string makeKey(const std::string& gender, const std::string& direction,
                               const std::string& avatarMode);
    std::string activeGender_;
    bool preloaded_ = false;
    std::map<std::string, SpriteSnapshot> frames_;
    std::map<std::string, std::vector<AnimStep>> animations_;
    std::map<std::string, AvatarPose> poses_;
    mutable std::map<std::string, SpriteSnapshot> mirroredCache_;
};

// Extrae en tiempo de ejecución el sprite OBJ del jugador local centrado en la
// pantalla GBA (240x160). Si la pantalla no muestra un personaje (p. ej. título,
// transición o menú), devuelve un SpriteSnapshot vacío (valid() == false).
class GbaSpriteExtractor {
public:
    static constexpr uint32_t kDispcntAddr = 0x04000000u;
    static constexpr uint32_t kObjPaletteAddr = 0x05000200u;
    static constexpr uint32_t kObjVramAddr = 0x06010000u;
    static constexpr uint32_t kOamAddr = 0x07000000u;

    static constexpr size_t kObjPaletteSize = 512u; // 16 bancos * 16 colores * 2 bytes
    static constexpr size_t kObjVramSize = 32768u;  // 1024 tiles 4bpp * 32 bytes
    static constexpr size_t kOamSize = 1024u;       // 128 entradas * 8 bytes

    // Decodifica un frame 4bpp lineal (mapeo 1D, paleta de 16 colores BGR555).
    static SpriteSnapshot decode4bppFrame(int width, int height,
                                          const uint8_t* tiles, size_t tilesSize,
                                          const uint8_t* palette, size_t paletteSize);

    // Precarga ambos géneros (down/up/left y right espejado) directamente desde
    // las tablas de gráficos y paletas de la ROM local cargada en el core.
    static bool loadPairFromROM(IMemoryReader& reader,
                                uint32_t gfxTableAddr,
                                uint32_t maleIndex,
                                uint32_t femaleIndex,
                                uint32_t paletteTableAddr,
                                SpriteAtlas& atlas);

    // Precarga todos los modos del jugador que describe el perfil del juego.
    static bool loadPlayerModesFromROM(IMemoryReader& reader, const PlayerSprites& sprites,
                                       SpriteAtlas& atlas);

    // Montura de surf (gráfico aparte del jugador), desde su SpriteTemplate.
    // Queda como animación del género ficticio `slot` ("mount", o "mount_female"
    // si ella usa otra paleta), modo "surf".
    static bool loadSurfMount(IMemoryReader& reader, uint32_t templateAddr,
                              uint32_t paletteTableAddr, SpriteAtlas& atlas, uint16_t paletteTag = 0,
                              const std::string& slot = "mount");

    // Modo y orientación reales del jugador local, leídos del gráfico que el
    // juego tiene cargado en su OBJ. Vacío fuera del mapa (menús, combates).
    static std::optional<AvatarPose> readLocalPose(IMemoryReader& reader, const SpriteAtlas& atlas,
                                                   const std::string& gender);

    // 1 en los píxeles (240x160) que pinta el personaje local y su montura, para
    // que quien camine detrás de él quede detrás.
    static std::vector<uint8_t> localPlayerMask(IMemoryReader& reader);

    // Lee DISPCNT, OAM, OBJ VRAM y paleta desde el lector de memoria del core.
    static SpriteSnapshot extractFromMemory(IMemoryReader& reader);

    // Extrae el sprite desde buffers crudos de hardware GBA (facilita pruebas
    // sintéticas sin depender de mGBA ni de archivos de juego).
    static SpriteSnapshot extractFromBuffers(uint16_t dispcnt,
                                             const uint8_t* oam, size_t oamSize,
                                             const uint8_t* objVram, size_t vramSize,
                                             const uint8_t* objPalette, size_t paletteSize);
};

#endif // PPW_CLIENT_RENDERING_SPRITE_EXTRACTOR_H
