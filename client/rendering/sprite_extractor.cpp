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
    if (gender != "male" && gender != "female") return nullptr;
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
    if (gender != "male" && gender != "female") return;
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
    for (uint32_t i = 0; i < 256u; ++i) {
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

bool loadCharacterDirections(IMemoryReader& reader,
                             uint32_t gfxTableAddr,
                             uint32_t index,
                             uint32_t paletteTableAddr,
                             const std::string& gender,
                             const std::string& avatarMode,
                             SpriteAtlas& atlas) {
    const uint32_t infoPtr = readReaderLE32(reader, gfxTableAddr + index * 4u);
    if (!isValidRomPtr(infoPtr)) return false;

    const uint16_t palTag = readReaderLE16(reader, infoPtr + 2u);
    const uint16_t size = readReaderLE16(reader, infoPtr + 6u);
    const int width = static_cast<int16_t>(readReaderLE16(reader, infoPtr + 8u));
    const int height = static_cast<int16_t>(readReaderLE16(reader, infoPtr + 10u));
    const uint32_t imagesPtr = readReaderLE32(reader, infoPtr + 0x1Cu);
    if (width <= 0 || height <= 0 || width > 64 || height > 64 ||
        static_cast<int>(size) != (width * height) / 2 || !isValidRomPtr(imagesPtr)) {
        return false;
    }

    std::vector<uint8_t> palette;
    if (!findPaletteByTag(reader, paletteTableAddr, palTag, palette)) {
        return false;
    }

    // Orden estándar Gen III (FireRed/Unbound): frame 0 = down, 1 = up, 2 = left.
    constexpr std::array<const char*, 3> kDirs = {{"down", "up", "left"}};
    std::vector<uint8_t> tiles(size);
    for (uint32_t f = 0; f < 3u; ++f) {
        const uint32_t framePtr = readReaderLE32(reader, imagesPtr + f * 8u);
        const uint16_t frameSize = readReaderLE16(reader, imagesPtr + f * 8u + 4u);
        if (!isValidRomPtr(framePtr) || frameSize != size) {
            return false;
        }
        for (size_t b = 0; b < size; ++b) {
            tiles[b] = static_cast<uint8_t>(reader.read8(framePtr + static_cast<uint32_t>(b)) & 0xFFu);
        }
        SpriteSnapshot snap = GbaSpriteExtractor::decode4bppFrame(
            width, height, tiles.data(), tiles.size(), palette.data(), palette.size());
        if (!snap.valid()) return false;
        if (std::string(kDirs[f]) == "left") {
            atlas.storePreloaded(gender, "right", snap.flippedHorizontal(), avatarMode);
        }
        atlas.storePreloaded(gender, kDirs[f], std::move(snap), avatarMode);
    }
    return true;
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

bool GbaSpriteExtractor::loadPlayerModesFromROM(IMemoryReader& reader,
                                                 uint32_t gfxTableAddr,
                                                 uint32_t paletteTableAddr,
                                                 SpriteAtlas& atlas) {
    if (!isValidRomPtr(gfxTableAddr) || !isValidRomPtr(paletteTableAddr)) return false;
    static constexpr std::array<const char*, 7> kModes = {{
        "walk", "mach_bike", "acro_bike", "surf", "field_move", "fishing", "watering"
    }};
    SpriteAtlas loaded;
    for (uint32_t i = 0; i < kModes.size(); ++i) {
        if (!loadCharacterDirections(reader, gfxTableAddr, i, paletteTableAddr,
                                     "male", kModes[i], loaded) ||
            !loadCharacterDirections(reader, gfxTableAddr, i + 7u, paletteTableAddr,
                                     "female", kModes[i], loaded)) return false;
    }
    atlas = std::move(loaded);
    return true;
}

std::string GbaSpriteExtractor::detectAvatarMode(const SpriteSnapshot& current,
                                                  const std::string& gender,
                                                  const SpriteAtlas& atlas) {
    if (!current.valid()) return {};
    static constexpr std::array<const char*, 3> kModes = {{"mach_bike", "acro_bike", "surf"}};
    std::string bestMode;
    double bestScore = 0.0;
    double bestWalkScore = 0.0;
    const auto similarity = [&current](const SpriteSnapshot* candidate) {
        if (!candidate || candidate->width != current.width || candidate->height != current.height) return 0.0;
        size_t matches = 0;
        for (size_t i = 0; i < current.pixels.size(); ++i) {
            if (current.pixels[i] == candidate->pixels[i]) ++matches;
        }
        return static_cast<double>(matches) / static_cast<double>(current.pixels.size());
    };
    for (const char* mode : kModes) {
        for (const char* direction : {"down", "up", "left", "right"}) {
            bestWalkScore = std::max(bestWalkScore, similarity(atlas.resolve(gender, direction, "walk")));
            const double score = similarity(atlas.resolve(gender, direction, mode));
            if (score > bestScore) {
                bestScore = score;
                bestMode = mode;
            }
        }
    }
    // Walking poses can share most pixels with bike/surf variants. Require
    // both an absolute match and a meaningful margin over the walking atlas.
    return bestScore >= 0.78 && bestScore >= bestWalkScore + 0.04
               ? bestMode
               : std::string{};
}
