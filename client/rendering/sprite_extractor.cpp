#include "client/rendering/sprite_extractor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace {

constexpr int kGbaScreenW = 240;
constexpr int kGbaScreenH = 160;
constexpr int kOamEntryCount = 128;
constexpr int kOamEntryBytes = 8;

uint16_t readLE16(const uint8_t* data, size_t size, size_t offset) {
    if (offset + 1 >= size) return 0u;
    return static_cast<uint16_t>(data[offset]) |
           (static_cast<uint16_t>(data[offset + 1]) << 8);
}

uint16_t readReaderLE16(IMemoryReader& reader, uint32_t addr) {
    const uint32_t lo = reader.read8(addr) & 0xFFu;
    const uint32_t hi = reader.read8(addr + 1u) & 0xFFu;
    return static_cast<uint16_t>(lo | (hi << 8));
}

uint32_t bgr555ToRgbx(uint16_t raw) {
    const uint32_t r5 = raw & 0x1Fu;
    const uint32_t g5 = (raw >> 5) & 0x1Fu;
    const uint32_t b5 = (raw >> 10) & 0x1Fu;
    const uint32_t r = (r5 << 3) | (r5 >> 2);
    const uint32_t g = (g5 << 3) | (g5 >> 2);
    const uint32_t b = (b5 << 3) | (b5 >> 2);
    return 0xFF000000u | r | (g << 8) | (b << 16);
}

std::pair<int, int> objDimensions(uint16_t attr0, uint16_t attr1) {
    const int shape = (attr0 >> 14) & 0x3;
    const int size = (attr1 >> 14) & 0x3;
    static constexpr std::array<std::array<std::pair<int, int>, 4>, 3> kSizes = {{
        {{{8, 8}, {16, 16}, {32, 32}, {64, 64}}},   // cuadrado
        {{{16, 8}, {32, 8}, {32, 16}, {64, 32}}},   // horizontal
        {{{8, 16}, {8, 32}, {16, 32}, {32, 64}}},   // vertical
    }};
    if (shape >= 3) return {0, 0};
    return kSizes[static_cast<size_t>(shape)][static_cast<size_t>(size)];
}

int decodeScreenX(uint16_t attr1) {
    int x = attr1 & 0x1FF;
    if (x >= 256) x -= 512;
    return x;
}

int decodeScreenY(uint16_t attr0) {
    int y = attr0 & 0xFF;
    if (y >= 160) y -= 256;
    return y;
}

SpriteSnapshot decodeObj(uint16_t dispcnt, uint16_t attr0, uint16_t attr1, uint16_t attr2,
                         int width, int height,
                         const uint8_t* objVram, size_t vramSize,
                         const uint8_t* objPalette, size_t paletteSize,
                         size_t& opaquePixels) {
    SpriteSnapshot out;
    out.width = width;
    out.height = height;
    out.pixels.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0u);
    opaquePixels = 0;

    const bool mapping1D = (dispcnt & 0x0040u) != 0u;
    const bool affine = (attr0 & 0x0100u) != 0u;
    const bool hFlip = !affine && ((attr1 & 0x1000u) != 0u);
    const bool vFlip = !affine && ((attr1 & 0x2000u) != 0u);
    const bool is8bpp = (attr0 & 0x2000u) != 0u;

    const int tilesX = width / 8;
    const int baseTile = attr2 & 0x03FF;
    const int palBank = (attr2 >> 12) & 0xF;

    for (int py = 0; py < height; ++py) {
        const int sy = vFlip ? (height - 1 - py) : py;
        const int ty = sy / 8;
        const int ly = sy % 8;
        for (int px = 0; px < width; ++px) {
            const int sx = hFlip ? (width - 1 - px) : px;
            const int tx = sx / 8;
            const int lx = sx % 8;

            uint8_t colorIndex = 0;
            if (is8bpp) {
                const int tileIndex = mapping1D ? (baseTile + ty * tilesX * 2 + tx * 2)
                                                : (baseTile + ty * 32 + tx * 2);
                const size_t addr = static_cast<size_t>(tileIndex) * 32u +
                                    static_cast<size_t>(ly) * 8u + static_cast<size_t>(lx);
                if (addr < vramSize) {
                    colorIndex = objVram[addr];
                }
                if (colorIndex == 0) continue;
                const uint16_t raw = readLE16(objPalette, paletteSize,
                                              static_cast<size_t>(colorIndex) * 2u);
                out.pixels[static_cast<size_t>(py) * static_cast<size_t>(width) +
                           static_cast<size_t>(px)] = bgr555ToRgbx(raw);
                ++opaquePixels;
            } else {
                const int tileIndex = mapping1D ? (baseTile + ty * tilesX + tx)
                                                : (baseTile + ty * 32 + tx);
                const size_t byteAddr = static_cast<size_t>(tileIndex) * 32u +
                                        static_cast<size_t>(ly) * 4u +
                                        static_cast<size_t>(lx / 2);
                if (byteAddr < vramSize) {
                    const uint8_t packed = objVram[byteAddr];
                    colorIndex = (lx % 2 == 0) ? (packed & 0x0Fu) : ((packed >> 4) & 0x0Fu);
                }
                if (colorIndex == 0) continue;
                const size_t palOffset = static_cast<size_t>(palBank * 16 + colorIndex) * 2u;
                const uint16_t raw = readLE16(objPalette, paletteSize, palOffset);
                out.pixels[static_cast<size_t>(py) * static_cast<size_t>(width) +
                           static_cast<size_t>(px)] = bgr555ToRgbx(raw);
                ++opaquePixels;
            }
        }
    }
    return out;
}

} // namespace

SpriteSnapshot GbaSpriteExtractor::extractFromBuffers(uint16_t dispcnt,
                                                      const uint8_t* oam, size_t oamSize,
                                                      const uint8_t* objVram, size_t vramSize,
                                                      const uint8_t* objPalette, size_t paletteSize) {
    if (!oam || !objVram || !objPalette) return SpriteSnapshot{};
    if ((dispcnt & 0x1000u) == 0u) return SpriteSnapshot{}; // OBJ deshabilitado.

    // El avatar local en FireRed/Unbound se centra en la pantalla 240x160.
    // Buscamos un OBJ de tamaño de personaje (16x16..32x32) cuyo centro-inferior
    // esté cerca de (120, 88), ignorando sombras/íconos 8x8.
    constexpr int kExpectedCenterX = kGbaScreenW / 2;
    constexpr int kExpectedBottomY = kGbaScreenH / 2 + 8;
    constexpr int kMaxDistX = 24;
    constexpr int kMaxDistY = 24;

    int bestScore = std::numeric_limits<int>::max();
    SpriteSnapshot bestSprite;

    const int maxEntries = static_cast<int>(std::min<size_t>(kOamEntryCount, oamSize / kOamEntryBytes));
    for (int i = 0; i < maxEntries; ++i) {
        const size_t base = static_cast<size_t>(i * kOamEntryBytes);
        const uint16_t attr0 = readLE16(oam, oamSize, base);
        const uint16_t attr1 = readLE16(oam, oamSize, base + 2u);
        const uint16_t attr2 = readLE16(oam, oamSize, base + 4u);

        // Bits 8..9 == 0b10 significa OBJ deshabilitado/oculto.
        if (((attr0 >> 8) & 0x3u) == 0x2u) continue;

        const auto dims = objDimensions(attr0, attr1);
        const int w = dims.first;
        const int h = dims.second;
        if (w < 16 || h < 16 || w > 32 || h > 32) continue;

        const int x = decodeScreenX(attr1);
        const int y = decodeScreenY(attr0);
        const int centerX = x + w / 2;
        const int bottomY = y + h;
        const int dx = std::abs(centerX - kExpectedCenterX);
        const int dy = std::abs(bottomY - kExpectedBottomY);
        if (dx > kMaxDistX || dy > kMaxDistY) continue;

        size_t opaque = 0;
        SpriteSnapshot candidate = decodeObj(dispcnt, attr0, attr1, attr2, w, h,
                                             objVram, vramSize, objPalette, paletteSize,
                                             opaque);
        if (opaque == 0) continue;

        // Prioriza sprites con altura 32 (típicos de personaje en Gen III) y
        // menor distancia al centro esperado.
        int score = dx * dx + dy * dy;
        if (h == 32) score -= 16;
        if (score < bestScore) {
            bestScore = score;
            bestSprite = std::move(candidate);
        }
    }

    return bestSprite;
}

std::vector<uint8_t> GbaSpriteExtractor::localPlayerMask(IMemoryReader& reader) {
    std::vector<uint8_t> mask(static_cast<size_t>(kGbaScreenW * kGbaScreenH), 0u);
    for (uint32_t i = 0; i < kOamEntryCount; ++i) {
        const uint32_t entry = kOamAddr + i * kOamEntryBytes;
        const uint16_t attr0 = readReaderLE16(reader, entry);
        const uint16_t attr1 = readReaderLE16(reader, entry + 2u);
        if (((attr0 >> 8) & 0x3u) == 0x2u || (attr0 & 0x2000u) != 0u) continue; // oculto u 8bpp
        const auto [width, height] = objDimensions(attr0, attr1);
        if ((width != 16 && width != 32) || height != 32) continue;
        // Centrado como el jugador (la montura del surf baja 8 px); un vecino
        // está al menos a una casilla (16 px).
        const int left = decodeScreenX(attr1), top = decodeScreenY(attr0);
        if (std::abs(left + width / 2 - kGbaScreenW / 2) > 8 ||
            std::abs(top + height - (kGbaScreenH / 2 + 8)) > 10) continue;
        const uint32_t tile = readReaderLE16(reader, entry + 4u) & 0x3FFu;
        const bool hFlip = (attr1 & 0x1000u) != 0u;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const int sx = hFlip ? width - 1 - x : x;
                const uint32_t at = kObjVramAddr + tile * 32u +
                    static_cast<uint32_t>((y / 8 * (width / 8) + sx / 8) * 32 + (y % 8) * 4 + (sx % 8) / 2);
                if (((reader.read8(at) >> ((sx & 1) * 4)) & 0xFu) == 0u) continue;
                const int px = left + x, py = top + y;
                if (px >= 0 && px < kGbaScreenW && py >= 0 && py < kGbaScreenH) {
                    mask[static_cast<size_t>(py * kGbaScreenW + px)] = 1u;
                }
            }
        }
    }
    return mask;
}

SpriteSnapshot GbaSpriteExtractor::extractFromMemory(IMemoryReader& reader) {
    const uint16_t dispcnt = readReaderLE16(reader, kDispcntAddr);
    if ((dispcnt & 0x1000u) == 0u) return SpriteSnapshot{};

    std::vector<uint8_t> oam(kOamSize);
    for (size_t i = 0; i < kOamSize; ++i) {
        oam[i] = static_cast<uint8_t>(reader.read8(kOamAddr + static_cast<uint32_t>(i)) & 0xFFu);
    }
    std::vector<uint8_t> vram(kObjVramSize);
    for (size_t i = 0; i < kObjVramSize; ++i) {
        vram[i] = static_cast<uint8_t>(reader.read8(kObjVramAddr + static_cast<uint32_t>(i)) & 0xFFu);
    }
    std::vector<uint8_t> palette(kObjPaletteSize);
    for (size_t i = 0; i < kObjPaletteSize; ++i) {
        palette[i] = static_cast<uint8_t>(reader.read8(kObjPaletteAddr + static_cast<uint32_t>(i)) & 0xFFu);
    }

    return extractFromBuffers(dispcnt, oam.data(), oam.size(),
                              vram.data(), vram.size(),
                              palette.data(), palette.size());
}

SpriteSnapshot SpriteSnapshot::flippedHorizontal() const {
    if (!valid()) return SpriteSnapshot{};
    SpriteSnapshot out;
    out.width = width;
    out.height = height;
    out.pixels.resize(pixels.size());
    for (int y = 0; y < height; ++y) {
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(width);
        for (int x = 0; x < width; ++x) {
            out.pixels[row + static_cast<size_t>(width - 1 - x)] = pixels[row + static_cast<size_t>(x)];
        }
    }
    return out;
}

namespace {

bool isCharacter(const std::string& key) {
    return key == "male" || key == "female" || key.rfind("look_", 0) == 0;
}

} // namespace

std::string SpriteAtlas::characterOf(const GameState& state) const {
    if (state.look) {
        std::string key = lookKey(state.look);
        if (frames_.count(makeKey(key, "down", "walk"))) return key;
    }
    return state.gender;
}

std::string SpriteAtlas::makeKey(const std::string& gender, const std::string& direction,
                                 const std::string& avatarMode) {
    return gender + ":" + avatarMode + ":" + direction;
}

void SpriteAtlas::store(const std::string& gender, const std::string& direction, SpriteSnapshot sprite) {
    if (!sprite.valid()) return;
    if (gender != "male" && gender != "female") return;
    if (direction != "down" && direction != "up" && direction != "left" && direction != "right") return;
    // Si el género local cambia (p. ej. al confirmar personaje tras la intro),
    // descartamos capturas previas para no envenenar el otro género con frames
    // de vista previa.
    if (!activeGender_.empty() && activeGender_ != gender) {
        clear();
    }
    activeGender_ = gender;
    const std::string key = makeKey(gender, direction, "walk");
    frames_[key] = std::move(sprite);
    mirroredCache_.erase(key);
    if (direction == "left") mirroredCache_.erase(makeKey(gender, "right", "walk"));
    else if (direction == "right") mirroredCache_.erase(makeKey(gender, "left", "walk"));
}

const SpriteSnapshot* SpriteAtlas::resolve(const std::string& gender, const std::string& direction) const {
    return resolve(gender, direction, "walk");
}

const SpriteSnapshot* SpriteAtlas::resolve(const std::string& gender, const std::string& direction,
                                           const std::string& avatarMode) const {
    if (!isCharacter(gender)) return nullptr;
    const std::string dir = (direction == "down" || direction == "up" ||
                             direction == "left" || direction == "right")
                                ? direction
                                : "down";
    const std::string mode = avatarMode == "run" ? "walk" : avatarMode;
    const std::string key = makeKey(gender, dir, mode);
    if (const auto it = frames_.find(key); it != frames_.end()) {
        return &it->second;
    }
    // Solo se espeja horizontalmente left <-> right dentro del mismo género.
    if (dir == "left" || dir == "right") {
        if (const auto mit = mirroredCache_.find(key); mit != mirroredCache_.end()) {
            return &mit->second;
        }
        const std::string opposite = (dir == "left") ? "right" : "left";
        if (const auto oit = frames_.find(makeKey(gender, opposite, mode)); oit != frames_.end()) {
            SpriteSnapshot flipped = oit->second.flippedHorizontal();
            if (flipped.valid()) {
                auto [inserted, ok] = mirroredCache_.emplace(key, std::move(flipped));
                (void)ok;
                return &inserted->second;
            }
        }
    }
    return nullptr;
}

void SpriteAtlas::storePreloaded(const std::string& gender, const std::string& direction,
                                 SpriteSnapshot sprite, const std::string& avatarMode) {
    if (!sprite.valid()) return;
    if (!isCharacter(gender)) return;
    if (direction != "down" && direction != "up" && direction != "left" && direction != "right") return;
    const std::string key = makeKey(gender, direction, avatarMode);
    frames_[key] = std::move(sprite);
    mirroredCache_.erase(key);
    if (direction == "left") mirroredCache_.erase(makeKey(gender, "right", avatarMode));
    else if (direction == "right") mirroredCache_.erase(makeKey(gender, "left", avatarMode));
    preloaded_ = true;
}

void SpriteAtlas::clear() {
    activeGender_.clear();
    preloaded_ = false;
    frames_.clear();
    mirroredCache_.clear();
    animations_.clear();
    poses_.clear();
}

void SpriteAtlas::storeAnimation(const std::string& gender, const std::string& direction,
                                 const std::string& avatarMode, std::vector<AnimStep> steps) {
    if (!steps.empty()) animations_[makeKey(gender, direction, avatarMode)] = std::move(steps);
}

const SpriteSnapshot* SpriteAtlas::animationFrame(const std::string& gender, const std::string& direction,
                                                  const std::string& avatarMode, uint64_t elapsedMs) const {
    const auto found = animations_.find(makeKey(gender, direction, avatarMode));
    if (found == animations_.end()) return nullptr;
    uint64_t total = 0;
    for (const auto& step : found->second) total += static_cast<uint64_t>(step.ticks);
    uint64_t tick = (elapsedMs * 60u / 1000u) % total;
    for (const auto& step : found->second) {
        if (tick < static_cast<uint64_t>(step.ticks)) return &step.sprite;
        tick -= static_cast<uint64_t>(step.ticks);
    }
    return &found->second.back().sprite;
}

namespace {

std::string poseKey(const std::string& gender, const std::vector<uint8_t>& tiles, bool hFlip) {
    return gender + (hFlip ? ":1:" : ":0:") + std::string(tiles.begin(), tiles.end());
}

} // namespace

void SpriteAtlas::storePose(const std::string& gender, const std::vector<uint8_t>& tiles, bool hFlip,
                            AvatarPose pose) {
    poses_.emplace(poseKey(gender, tiles, hFlip), std::move(pose));
}

std::optional<AvatarPose> SpriteAtlas::identify(const std::string& gender, const std::vector<uint8_t>& tiles,
                                                bool hFlip) const {
    const auto found = poses_.find(poseKey(gender, tiles, hFlip));
    if (found == poses_.end()) return std::nullopt;
    return found->second;
}

namespace {

constexpr uint32_t kRomStart = 0x08000000u;
constexpr uint32_t kRomEnd = 0x0A000000u;

bool isValidRomPtr(uint32_t addr) {
    return addr >= kRomStart && addr < kRomEnd && (addr & 3u) == 0u;
}

uint32_t readReaderLE32(IMemoryReader& reader, uint32_t addr) {
    return (reader.read8(addr) & 0xFFu) |
           ((reader.read8(addr + 1u) & 0xFFu) << 8) |
           ((reader.read8(addr + 2u) & 0xFFu) << 16) |
           ((reader.read8(addr + 3u) & 0xFFu) << 24);
}

bool findPaletteByTag(IMemoryReader& reader, uint32_t paletteTableAddr,
                      uint16_t targetTag, std::vector<uint8_t>& outPalette) {
    if (!isValidRomPtr(paletteTableAddr)) return false;
    for (uint32_t i = 0; i < 1024u; ++i) {
        const uint32_t entryAddr = paletteTableAddr + i * 8u;
        const uint32_t palPtr = readReaderLE32(reader, entryAddr);
        const uint16_t tag = readReaderLE16(reader, entryAddr + 4u);
        if (palPtr == 0u && tag == 0u) break;
        if (tag == targetTag && isValidRomPtr(palPtr)) {
            outPalette.resize(32u);
            for (size_t b = 0; b < 32u; ++b) {
                outPalette[b] = static_cast<uint8_t>(reader.read8(palPtr + static_cast<uint32_t>(b)) & 0xFFu);
            }
            return true;
        }
    }
    return false;
}

struct CharacterGraphics {
    int width = 0;
    int height = 0;
    uint16_t size = 0;
    uint32_t anims = 0;
    uint32_t images = 0;
    std::vector<uint8_t> palette;
};

bool readGraphics(IMemoryReader& reader, uint32_t gfxTableAddr, uint32_t index,
                  uint32_t paletteTableAddr, CharacterGraphics& gfx) {
    const uint32_t infoPtr = readReaderLE32(reader, gfxTableAddr + index * 4u);
    if (!isValidRomPtr(infoPtr)) return false;

    const uint16_t palTag = readReaderLE16(reader, infoPtr + 2u);
    gfx.size = readReaderLE16(reader, infoPtr + 6u);
    gfx.width = static_cast<int16_t>(readReaderLE16(reader, infoPtr + 8u));
    gfx.height = static_cast<int16_t>(readReaderLE16(reader, infoPtr + 10u));
    gfx.anims = readReaderLE32(reader, infoPtr + 0x18u);
    gfx.images = readReaderLE32(reader, infoPtr + 0x1Cu);
    if (gfx.width <= 0 || gfx.height <= 0 || gfx.width > 64 || gfx.height > 64 ||
        static_cast<int>(gfx.size) < (gfx.width * gfx.height) / 2 || !isValidRomPtr(gfx.images)) {
        return false;
    }
    // El tamaño declarado puede reservar más que un cuadro (Emerald, 16x32).
    gfx.size = static_cast<uint16_t>((gfx.width * gfx.height) / 2);
    return findPaletteByTag(reader, paletteTableAddr, palTag, gfx.palette);
}

bool readFrame(IMemoryReader& reader, const CharacterGraphics& gfx, uint32_t frame,
               std::vector<uint8_t>& tiles, SpriteSnapshot& sprite) {
    const uint32_t framePtr = readReaderLE32(reader, gfx.images + frame * 8u);
    const uint16_t frameSize = readReaderLE16(reader, gfx.images + frame * 8u + 4u);
    if (!isValidRomPtr(framePtr) || frameSize != gfx.size) return false;
    tiles.resize(gfx.size);
    for (size_t b = 0; b < gfx.size; ++b) {
        tiles[b] = static_cast<uint8_t>(reader.read8(framePtr + static_cast<uint32_t>(b)) & 0xFFu);
    }
    sprite = GbaSpriteExtractor::decode4bppFrame(gfx.width, gfx.height, tiles.data(), tiles.size(),
                                                 gfx.palette.data(), gfx.palette.size());
    return sprite.valid();
}

constexpr std::array<const char*, 4> kAnimDirections = {{"down", "up", "left", "right"}};

// Recorre una tabla AnimCmd (cuadro:16, duración:6, hFlip:1) hasta su primer
// comando de control. Registra cada cuadro como pose reconocible.
bool loadAnimation(IMemoryReader& reader, const CharacterGraphics& gfx, uint32_t animIndex,
                   const std::string& gender, const std::string& mode, const std::string& direction,
                   std::vector<AnimStep>& steps, SpriteAtlas* poses) {
    if (!isValidRomPtr(gfx.anims)) return false;
    const uint32_t cmds = readReaderLE32(reader, gfx.anims + animIndex * 4u);
    if (!isValidRomPtr(cmds)) return false;
    std::vector<uint8_t> tiles;
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint32_t cmd = readReaderLE32(reader, cmds + i * 4u);
        const uint16_t frame = static_cast<uint16_t>(cmd & 0xFFFFu);
        if (frame >= 0xFFF0u) break; // END, JUMP o LOOP
        const int ticks = static_cast<int>((cmd >> 16) & 0x3Fu);
        const bool hFlip = (cmd & 0x400000u) != 0u;
        SpriteSnapshot sprite;
        if (ticks == 0 || !readFrame(reader, gfx, frame, tiles, sprite)) return false;
        if (poses) poses->storePose(gender, tiles, hFlip, AvatarPose{mode, direction});
        steps.push_back(AnimStep{hFlip ? sprite.flippedHorizontal() : std::move(sprite), ticks});
    }
    return !steps.empty();
}

bool loadCharacterDirections(IMemoryReader& reader,
                             uint32_t gfxTableAddr,
                             uint32_t index,
                             uint32_t paletteTableAddr,
                             const std::string& gender,
                             const std::string& avatarMode,
                             SpriteAtlas& atlas) {
    CharacterGraphics gfx;
    if (!readGraphics(reader, gfxTableAddr, index, paletteTableAddr, gfx)) return false;

    // Orden estándar Gen III (FireRed/Unbound): frame 0 = down, 1 = up, 2 = left.
    std::vector<uint8_t> tiles;
    for (uint32_t f = 0; f < 3u; ++f) {
        SpriteSnapshot snap;
        if (!readFrame(reader, gfx, f, tiles, snap)) return false;
        atlas.storePose(gender, tiles, false, AvatarPose{avatarMode, kAnimDirections[f]});
        if (f == 2u) {
            atlas.storePose(gender, tiles, true, AvatarPose{avatarMode, "right"});
            atlas.storePreloaded(gender, "right", snap.flippedHorizontal(), avatarMode);
        }
        atlas.storePreloaded(gender, kAnimDirections[f], std::move(snap), avatarMode);
    }
    return true;
}

// Animaciones de un modo: `anim` es la de abajo y le siguen arriba, izquierda y
// derecha. Con directional=false hay una sola. Son opcionales: si faltan, el
// modo se dibuja quieto.
void loadModeAnimations(IMemoryReader& reader, uint32_t gfxTableAddr, uint32_t index,
                        uint32_t paletteTableAddr, const std::string& gender,
                        const PlayerModeSprites& mode, SpriteAtlas& atlas) {
    CharacterGraphics gfx;
    if (!readGraphics(reader, gfxTableAddr, index, paletteTableAddr, gfx)) return;
    for (uint32_t d = 0; d < 4u; ++d) {
        std::vector<AnimStep> steps;
        if (loadAnimation(reader, gfx, mode.directional ? mode.anim + d : mode.anim, gender, mode.mode,
                          kAnimDirections[d], steps, &atlas)) {
            if (mode.stand == StandFrames::Anim) {
                atlas.storePreloaded(gender, kAnimDirections[d], steps.back().sprite, mode.mode);
            }
            atlas.storeAnimation(gender, kAnimDirections[d], mode.mode, std::move(steps));
        }
    }
}

// Un personaje dibujable: los dos géneros y, si el juego los tiene, los aspectos.
struct Character {
    std::string key;
    uint32_t gfxTable = 0;
    bool female = false;
    bool look = false;

    uint32_t entry(const PlayerModeSprites& mode) const {
        return look ? mode.lookEntry : female ? mode.femaleEntry : mode.maleEntry;
    }
};

std::vector<Character> characters(const PlayerSprites& sprites) {
    std::vector<Character> all{{"male", sprites.gfxTable, false, false}, {"female", sprites.gfxTable, true, false}};
    for (const auto& look : sprites.looks) all.push_back({SpriteAtlas::lookKey(look.value), look.gfx, false, true});
    return all;
}

// Cuadros que ninguna animación normal usa (rueda levantada, saltos): se
// reconoce el modo, no la orientación. Cada hoja termina donde empieza otra.
void registerRemainingFrames(IMemoryReader& reader, const PlayerSprites& sprites, SpriteAtlas& atlas) {
    constexpr uint32_t kMaxFrames = 64u;
    struct Sheet {
        std::string gender;
        std::string mode;
        CharacterGraphics gfx;
    };
    std::vector<Sheet> sheets;
    for (const auto& character : characters(sprites)) {
        for (const auto& mode : sprites.modes) {
            Sheet sheet{character.key, mode.mode, {}};
            if (readGraphics(reader, character.gfxTable, character.entry(mode), sprites.paletteTable, sheet.gfx)) {
                sheets.push_back(std::move(sheet));
            }
        }
    }
    std::vector<uint8_t> tiles;
    for (const auto& sheet : sheets) {
        uint32_t end = sheet.gfx.images + kMaxFrames * 8u;
        for (const auto& other : sheets) {
            if (other.gfx.images > sheet.gfx.images) end = std::min(end, other.gfx.images);
        }
        SpriteSnapshot sprite;
        for (uint32_t f = 0; sheet.gfx.images + f * 8u < end && readFrame(reader, sheet.gfx, f, tiles, sprite); ++f) {
            for (const bool hFlip : {false, true}) {
                atlas.storePose(sheet.gender, tiles, hFlip, AvatarPose{sheet.mode, {}});
            }
        }
    }
}

} // namespace

SpriteSnapshot GbaSpriteExtractor::decode4bppFrame(int width, int height,
                                                   const uint8_t* tiles, size_t tilesSize,
                                                   const uint8_t* palette, size_t paletteSize) {
    if (!tiles || !palette || width <= 0 || height <= 0 ||
        (width % 8) != 0 || (height % 8) != 0) {
        return SpriteSnapshot{};
    }
    size_t opaque = 0;
    SpriteSnapshot snap = decodeObj(0x1040u, 0u, 0u, 0u, width, height,
                                    tiles, tilesSize, palette, paletteSize, opaque);
    return (opaque > 0) ? snap : SpriteSnapshot{};
}

bool GbaSpriteExtractor::loadPairFromROM(IMemoryReader& reader,
                                         uint32_t gfxTableAddr,
                                         uint32_t maleIndex,
                                         uint32_t femaleIndex,
                                         uint32_t paletteTableAddr,
                                         SpriteAtlas& atlas) {
    if (!isValidRomPtr(gfxTableAddr) || !isValidRomPtr(paletteTableAddr)) {
        return false;
    }
    SpriteAtlas loaded;
    if (!loadCharacterDirections(reader, gfxTableAddr, maleIndex, paletteTableAddr, "male", "walk", loaded)) {
        return false;
    }
    if (!loadCharacterDirections(reader, gfxTableAddr, femaleIndex, paletteTableAddr, "female", "walk", loaded)) {
        return false;
    }
    atlas = std::move(loaded);
    return true;
}

bool GbaSpriteExtractor::loadPlayerModesFromROM(IMemoryReader& reader, const PlayerSprites& sprites,
                                                 SpriteAtlas& atlas) {
    const uint32_t palTable = sprites.paletteTable;
    if (!isValidRomPtr(sprites.gfxTable) || !isValidRomPtr(palTable)) return false;
    SpriteAtlas loaded;
    for (const auto& character : characters(sprites)) {
        // Las poses quietas se registran antes que los pasos: comparten cuadros
        // y deben contar como "walk".
        for (const auto& mode : sprites.modes) {
            if (mode.stand != StandFrames::Sheet) continue;
            const bool ok = loadCharacterDirections(reader, character.gfxTable, character.entry(mode),
                                                    palTable, character.key, mode.mode, loaded);
            // Sin caminar no hay nada que mostrar; el resto es opcional.
            if (!ok && mode.mode == "walk" && !character.look) return false;
        }
        for (const auto& mode : sprites.modes) {
            loadModeAnimations(reader, character.gfxTable, character.entry(mode), palTable, character.key,
                               mode, loaded);
        }
    }
    registerRemainingFrames(reader, sprites, loaded);
    atlas = std::move(loaded);
    return true;
}

bool GbaSpriteExtractor::loadSurfMount(IMemoryReader& reader, uint32_t templateAddr,
                                       uint32_t paletteTableAddr, SpriteAtlas& atlas, uint16_t paletteTag,
                                       const std::string& slot) {
    if (!isValidRomPtr(templateAddr)) return false;
    CharacterGraphics gfx;
    gfx.width = 32;
    gfx.height = 32;
    gfx.size = 32u * 32u / 2u;
    gfx.anims = readReaderLE32(reader, templateAddr + 8u);
    gfx.images = readReaderLE32(reader, templateAddr + 12u);
    if (!isValidRomPtr(gfx.images) ||
        !findPaletteByTag(reader, paletteTableAddr,
                          paletteTag ? paletteTag : readReaderLE16(reader, templateAddr + 2u), gfx.palette)) {
        return false;
    }
    for (uint32_t d = 0; d < 4u; ++d) {
        std::vector<AnimStep> steps;
        if (!loadAnimation(reader, gfx, d, slot, "surf", kAnimDirections[d], steps, nullptr)) return false;
        atlas.storeAnimation(slot, kAnimDirections[d], "surf", std::move(steps));
    }
    return true;
}

std::optional<AvatarPose> GbaSpriteExtractor::readLocalPose(IMemoryReader& reader, const SpriteAtlas& atlas,
                                                            const std::string& gender) {
    for (uint32_t i = 0; i < kOamEntryCount; ++i) {
        const uint32_t entry = kOamAddr + i * kOamEntryBytes;
        const uint16_t attr0 = readReaderLE16(reader, entry);
        const uint16_t attr1 = readReaderLE16(reader, entry + 2u);
        if (((attr0 >> 8) & 0x3u) == 0x2u || (attr0 & 0x2000u) != 0u) continue; // oculto u 8bpp
        const auto dims = objDimensions(attr0, attr1);
        const int width = dims.first;
        if ((width != 16 && width != 32) || dims.second != 32) continue;
        // El jugador está centrado: centro x=120, base y=88.
        if (std::abs(decodeScreenX(attr1) + width / 2 - kGbaScreenW / 2) > 24 ||
            std::abs(decodeScreenY(attr0) + 32 - (kGbaScreenH / 2 + 8)) > 24) continue;
        const uint32_t tile = readReaderLE16(reader, entry + 4u) & 0x3FFu;
        std::vector<uint8_t> tiles(static_cast<size_t>(width) * 32u / 2u);
        for (size_t b = 0; b < tiles.size(); ++b) {
            tiles[b] = static_cast<uint8_t>(reader.read8(kObjVramAddr + tile * 32u + static_cast<uint32_t>(b)));
        }
        if (auto pose = atlas.identify(gender, tiles, (attr1 & 0x1000u) != 0u)) return pose;
    }
    return std::nullopt;
}
