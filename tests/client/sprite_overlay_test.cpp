#include <QtTest/QtTest>
#include <QImage>
#include <QPainter>

#include "client/rendering/name_labels.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>

#include "client/games/catalog.h"
#include "client/rendering/remote_players.h"
#include "client/rendering/sprite_extractor.h"
#include "client/rendering/sprite_overlay.h"

namespace {

const GameProfile& unbound() { return *findGameById("pokemon_unbound"); }

// Los modos de Unbound sobre tablas sintéticas en otra dirección.
PlayerSprites unboundSprites(uint32_t gfxTable, uint32_t paletteTable) {
    PlayerSprites sprites = unbound().sprites;
    sprites.gfxTable = gfxTable;
    sprites.paletteTable = paletteTable;
    return sprites;
}

struct FixtureRom : IMemoryReader {
    explicit FixtureRom(std::vector<uint8_t> data) : rom(std::move(data)) {}
    uint32_t read8(uint32_t addr) override {
        const size_t offset = addr - 0x08000000u;
        return offset < rom.size() ? rom[offset] : 0u;
    }
    std::vector<uint8_t> rom;
};

FrameBuffer makeFrame(std::vector<uint32_t>& storage, int width, int height) {
    storage.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0u);
    return FrameBuffer{storage.data(), static_cast<size_t>(width), width, height};
}

size_t countChanged(const std::vector<uint32_t>& storage, uint32_t background = 0u) {
    size_t n = 0;
    for (uint32_t px : storage) {
        if (px != background) ++n;
    }
    return n;
}

// ROM sintética con la estructura real: 5 modos por género, cada cuadro
// relleno con un byte propio y una tabla de 24 animaciones.
struct AnimatedRom : IMemoryReader {
    std::vector<uint8_t> rom = std::vector<uint8_t>(0x80000, 0u);
    std::map<uint32_t, uint8_t> ram;
    static constexpr uint32_t kGfx = 0x08000100u, kPal = 0x08000200u;

    uint32_t read8(uint32_t addr) override {
        if (addr >= 0x08000000u && addr < 0x08000000u + rom.size()) return rom[addr - 0x08000000u];
        const auto it = ram.find(addr);
        return it == ram.end() ? 0u : it->second;
    }
    void put16(uint32_t addr, uint32_t v) {
        rom[addr - 0x08000000u] = v & 0xFF;
        rom[addr - 0x08000000u + 1] = (v >> 8) & 0xFF;
    }
    void put32(uint32_t addr, uint32_t v) { put16(addr, v); put16(addr + 2, v >> 16); }
    static uint8_t fill(uint32_t entry, uint32_t frame) { return static_cast<uint8_t>(32 * (entry % 7) + frame + 1); }

    AnimatedRom() {
        put32(kPal, 0x08000300u);
        put16(kPal + 4u, 0x1100u);
        for (uint32_t c = 1; c < 16u; ++c) put16(0x08000300u + c * 2u, c * 0x421u);
        for (uint32_t index = 0; index < 14u; ++index) {
            const uint32_t info = 0x08000400u + index * 0x40u, images = 0x08001000u + index * 0x100u;
            const uint32_t anims = 0x08002000u + index * 0x100u;
            put32(kGfx + index * 4u, info);
            put16(info + 2u, 0x1100u); put16(info + 6u, 0x200u);
            put16(info + 8u, 32u); put16(info + 10u, 32u);
            put32(info + 0x18u, anims); put32(info + 0x1Cu, images);
            for (uint32_t f = 0; f < 20u; ++f) {
                const uint32_t tiles = 0x08010000u + index * 0x2800u + f * 0x200u;
                put32(images + f * 8u, tiles); put16(images + f * 8u + 4u, 0x200u);
                std::fill_n(rom.begin() + (tiles - 0x08000000u), 0x200u, fill(index, f));
            }
            // anim d (0..3 = S,N,W,E): quieto = cuadro d; "caminar" (4+d, 8+d) y
            // "correr" (20+d) alternan dos cuadros propios; Este es Oeste espejado.
            for (uint32_t a = 0; a < 24u; ++a) {
                const uint32_t cmds = 0x08004000u + index * 0x800u + a * 0x20u;
                put32(anims + a * 4u, cmds);
                const uint32_t d = a % 4u, side = d == 3u ? 2u : d, flip = d == 3u ? 0x400000u : 0u;
                if (a < 4u) {
                    put32(cmds, side | (16u << 16) | flip);
                    put32(cmds + 4u, 0xFFFFu);
                } else {
                    const uint32_t first = a >= 20u ? 9u + side : 3u + side;
                    put32(cmds, first | (8u << 16) | flip);
                    put32(cmds + 4u, side | (8u << 16) | flip);
                    put32(cmds + 8u, 0xFFFEu);
                }
            }
        }
    }
    // Coloca el OBJ del jugador (32x32 en 104,56) mostrando un cuadro.
    void showPlayer(uint32_t entry, uint32_t frame, bool hflip) {
        ram.clear();
        const auto w = [this](uint32_t addr, uint32_t v) { ram[addr] = v & 0xFF; ram[addr + 1] = v >> 8; };
        for (uint32_t i = 0; i < 128u; ++i) w(0x07000000u + i * 8u, 0x0200u); // ocultos
        w(0x07000000u, 56u);
        w(0x07000002u, 104u | (2u << 14) | (hflip ? 0x1000u : 0u));
        w(0x07000004u, 4u);
        for (uint32_t b = 0; b < 0x200u; ++b) ram[0x06010000u + 4u * 32u + b] = fill(entry, frame);
    }
};

static uint32_t frameColor(const SpriteSnapshot* sprite) { return sprite ? sprite->pixels[0] : 0u; }

} // namespace

class SpriteOverlayTest : public QObject {
    Q_OBJECT

private slots:
    void TestRemoteSpritesDrawnOnlyOnSameMap() {
        std::vector<uint32_t> storage;
        FrameBuffer frame = makeFrame(storage, 240, 160);

        RemotePlayerLayer layer;
        layer.updateLocal(GameState{5, 8, 4, "right", "idle", true});
        layer.onPlayerStateUpdate(PlayerState{"p1", GameState{5, 9, 4, "down", "idle", true}, 1000});
        layer.onPlayerStateUpdate(PlayerState{"p2", GameState{9, 9, 4, "down", "idle", true}, 1000});
        GameState invalid = GameState{5, 9, 4, "down", "idle", true};
        invalid.valid = false;
        layer.onPlayerStateUpdate(PlayerState{"p3", invalid, 1000});

        SpriteOverlay::draw(frame, layer, 8, 4, 1000);
        QCOMPARE(countChanged(storage), static_cast<size_t>(16 * 16));

        const auto origin = SpriteOverlay::tileToScreen(9, 4, 8, 4, 240, 160);
        const uint32_t borderColor = storage[static_cast<size_t>(origin.second) * frame.stride + origin.first];
        QCOMPARE(borderColor == 0u, false);
        bool sawDistinctPixel = false;
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                const uint32_t px = storage[static_cast<size_t>(origin.second + y) * frame.stride + (origin.first + x)];
                QCOMPARE(px == 0u, false);
                if (px != borderColor) sawDistinctPixel = true;
            }
        }
        QVERIFY(sawDistinctPixel);
        QCOMPARE(storage[0], 0u);
    }

    void TestSpriteOverlayClipOutOfBounds() {
        std::vector<uint32_t> storage;
        FrameBuffer frame = makeFrame(storage, 100, 100);

        RemotePlayerLayer layer;
        layer.updateLocal(GameState{5, 8, 4, "right", "idle", true});
        layer.onPlayerStateUpdate(PlayerState{"far", GameState{5, 100, 4, "down", "idle", true}, 1000});
        SpriteOverlay::draw(frame, layer, 8, 4, 1000);
        QCOMPARE(countChanged(storage), static_cast<size_t>(0));

        layer.onPlayerStateUpdate(PlayerState{"edge", GameState{5, 11, 4, "down", "idle", true}, 1000});
        SpriteOverlay::draw(frame, layer, 8, 4, 1000);
        // Sprite empieza en x=90 y se recorta en el borde x=100: 10 columnas * 16 filas.
        QCOMPARE(countChanged(storage), static_cast<size_t>(10 * 16));
        for (int y = 0; y < 100; ++y) {
            for (int x = 0; x < 90; ++x) {
                QCOMPARE(storage[static_cast<size_t>(y) * frame.stride + x], 0u);
            }
        }
    }

    void TestExtractPlayerSpriteFromSyntheticOAM() {
        std::vector<uint8_t> oam(GbaSpriteExtractor::kOamSize, 0u);
        std::vector<uint8_t> vram(GbaSpriteExtractor::kObjVramSize, 0u);
        std::vector<uint8_t> palette(GbaSpriteExtractor::kObjPaletteSize, 0u);

        // DISPCNT: OBJ habilitado (0x1000) + mapeo 1D (0x0040).
        const uint16_t dispcnt = 0x1040u;

        // Banco 2, índice 1 = rojo puro BGR555 (0x001F), índice 2 = azul puro (0x7C00).
        const size_t bankOffset = 2u * 16u * 2u;
        palette[bankOffset + 2u] = 0x1Fu;
        palette[bankOffset + 3u] = 0x00u;
        palette[bankOffset + 4u] = 0x00u;
        palette[bankOffset + 5u] = 0x7Cu;

        // Sprite 0: 8x8 en el centro (debe ignorarse por tamaño de ícono/sombra).
        oam[0] = 72u; // y=72
        oam[2] = 116u; // x=116

        // Sprite 1: 16x32 vertical centrado en (112, 56), tile base 0, banco 2.
        const uint16_t attr0 = static_cast<uint16_t>(56u | (2u << 14)); // vertical
        const uint16_t attr1 = static_cast<uint16_t>(112u | (2u << 14)); // 16x32
        const uint16_t attr2 = static_cast<uint16_t>(0u | (2u << 12)); // banco 2
        oam[8] = static_cast<uint8_t>(attr0 & 0xFFu);
        oam[9] = static_cast<uint8_t>((attr0 >> 8) & 0xFFu);
        oam[10] = static_cast<uint8_t>(attr1 & 0xFFu);
        oam[11] = static_cast<uint8_t>((attr1 >> 8) & 0xFFu);
        oam[12] = static_cast<uint8_t>(attr2 & 0xFFu);
        oam[13] = static_cast<uint8_t>((attr2 >> 8) & 0xFFu);

        // Tile 0 (esquina superior izquierda): píxel (0,0) = índice 1 (rojo), (1,0) = 0 (transparente).
        vram[0] = 0x01u;
        // Tile 7 (esquina inferior derecha, 2*4 - 1 = 7): píxel (7,7) = índice 2 (azul).
        vram[7u * 32u + 7u * 4u + 3u] = 0x20u;

        // Con OBJ deshabilitado no devuelve nada.
        QVERIFY(!GbaSpriteExtractor::extractFromBuffers(0x0040u, oam.data(), oam.size(),
                                                        vram.data(), vram.size(),
                                                        palette.data(), palette.size()).valid());

        const SpriteSnapshot snap = GbaSpriteExtractor::extractFromBuffers(
            dispcnt, oam.data(), oam.size(), vram.data(), vram.size(),
            palette.data(), palette.size());
        QVERIFY(snap.valid());
        QCOMPARE(snap.width, 16);
        QCOMPARE(snap.height, 32);
        QCOMPARE(snap.pixels[0], 0xFF0000FFu); // rojo en RGBX (R=0xFF)
        QCOMPARE(snap.pixels[1], 0u);          // transparente
        QCOMPARE(snap.pixels[31u * 16u + 15u], 0xFFFF0000u); // azul en RGBX (B=0xFF)
    }

    void TestRemoteDrawsCapturedSpriteBottomAligned() {
        std::vector<uint32_t> storage;
        FrameBuffer frame = makeFrame(storage, 240, 160);

        SpriteSnapshot snap;
        snap.width = 16;
        snap.height = 32;
        snap.pixels.assign(16u * 32u, 0u);
        snap.pixels[0] = 0xFF112233u;               // cabeza arriba izquierda
        snap.pixels[31u * 16u + 15u] = 0xFF445566u; // pie abajo derecha

        RemotePlayerLayer layer;
        layer.updateLocal(GameState{5, 8, 4, "down", "idle", true});
        layer.onPlayerStateUpdate(PlayerState{"p1", GameState{5, 9, 4, "down", "idle", true}, 1000});

        SpriteOverlay::draw(frame, layer, 8, 4, 1000, &snap);
        const auto origin = SpriteOverlay::tileToScreen(9, 4, 8, 4, 240, 160);
        const int drawY = origin.second + SpriteOverlay::kTileSize - snap.height;
        QCOMPARE(storage[static_cast<size_t>(drawY) * frame.stride + origin.first], 0xFF112233u);
        QCOMPARE(storage[static_cast<size_t>(drawY + 31) * frame.stride + (origin.first + 15)], 0xFF445566u);
    }

    // Un remoto más arriba que el jugador local queda detrás; más abajo, delante.
    void TestRemotesBehindTheLocalPlayerAreHiddenByThem() {
        SpriteSnapshot sprite;
        sprite.width = 16;
        sprite.height = 32;
        sprite.pixels.assign(16u * 32u, 0xFF00FF00u);
        SpriteAtlas atlas;
        atlas.store("male", "down", sprite);

        // Objeto 16x32 centrado, como el jugador local, con un solo píxel opaco abajo.
        std::vector<uint8_t> memory(0x400, 0u);
        const auto put16 = [&](size_t at, uint16_t v) {
            memory[at] = static_cast<uint8_t>(v & 0xFFu);
            memory[at + 1] = static_cast<uint8_t>(v >> 8);
        };
        struct Video : IMemoryReader {
            std::vector<uint8_t>* oam;
            uint32_t read8(uint32_t a) override {
                if (a >= 0x07000000u && a < 0x07000400u) return (*oam)[a - 0x07000000u];
                return a == 0x06010000u + 7u * 32u + 7u * 4u + 3u ? 0x20u : 0u; // píxel (15,31)
            }
        } video;
        video.oam = &memory;
        for (size_t i = 0; i < 128; ++i) put16(i * 8, 0x0200u); // ocultos
        put16(0, static_cast<uint16_t>(56u | (2u << 14)));
        put16(2, static_cast<uint16_t>(112u | (2u << 14)));
        put16(4, 0u);
        const auto mask = GbaSpriteExtractor::localPlayerMask(video);
        const size_t covered = 87u * 240u + 127u;
        QCOMPARE(int(mask[covered]), 1);
        QCOMPARE(int(std::count(mask.begin(), mask.end(), 1)), 1);

        for (const int remoteY : {3, 4, 5}) {
            std::vector<uint32_t> storage;
            FrameBuffer frame = makeFrame(storage, 240, 160);
            RemotePlayerLayer layer;
            layer.updateLocal(GameState{5, 8, 4, "down", "idle", true, "male"});
            layer.onPlayerStateUpdate(PlayerState{
                "p", GameState{5, 8, static_cast<uint16_t>(remoteY), "down", "idle", true, "male"}, 1000});
            std::vector<uint8_t> local(240u * 160u, 0u);
            const size_t at = 75u * 240u + 120u; // dentro de los tres remotos
            local[at] = 1u;
            SpriteOverlay::drawWithAtlas(frame, layer, 8, 4, 1000, atlas, &local);
            QCOMPARE(storage[at], remoteY <= 4 ? 0u : 0xFF00FF00u);
        }
    }

    void TestSpriteAtlasPreventsWrongGenderOrDirectionClone() {
        SpriteSnapshot femaleLeft;
        femaleLeft.width = 16;
        femaleLeft.height = 32;
        femaleLeft.pixels.assign(16u * 32u, 0u);
        femaleLeft.pixels[0] = 0xFFAA00AAu;

        SpriteAtlas atlas;
        atlas.store("female", "left", femaleLeft);

        QVERIFY(atlas.resolve("female", "left") != nullptr);
        QCOMPARE(atlas.resolve("female", "left")->pixels[0], 0xFFAA00AAu);

        // Mismo género, dirección horizontal opuesta: espeja left -> right.
        const SpriteSnapshot* femaleRight = atlas.resolve("female", "right");
        QVERIFY(femaleRight != nullptr);
        QCOMPARE(femaleRight->pixels[15], 0xFFAA00AAu);
        QCOMPARE(femaleRight->pixels[0], 0u);

        // Nunca clona el sprite femenino para un jugador masculino ni para up/down no capturado.
        QVERIFY(atlas.resolve("male", "left") == nullptr);
        QVERIFY(atlas.resolve("male", "right") == nullptr);
        QVERIFY(atlas.resolve("female", "up") == nullptr);
        QVERIFY(atlas.resolve("female", "down") == nullptr);
        QVERIFY(atlas.resolve("unknown", "left") == nullptr);

        std::vector<uint32_t> storage;
        FrameBuffer frame = makeFrame(storage, 240, 160);
        RemotePlayerLayer layer;
        layer.updateLocal(GameState{5, 8, 4, "left", "idle", true, "female"});
        layer.onPlayerStateUpdate(PlayerState{"same", GameState{5, 9, 4, "left", "idle", true, "female"}, 1000});
        layer.onPlayerStateUpdate(PlayerState{"other", GameState{5, 10, 4, "left", "idle", true, "male"}, 1000});
        SpriteOverlay::drawWithAtlas(frame, layer, 8, 4, 1000, atlas);

        const auto sameOrigin = SpriteOverlay::tileToScreen(9, 4, 8, 4, 240, 160);
        const int sameDrawY = sameOrigin.second + SpriteOverlay::kTileSize - 32;
        QCOMPARE(storage[static_cast<size_t>(sameDrawY) * frame.stride + sameOrigin.first], 0xFFAA00AAu);

        // El jugador masculino usa fallback 16x16 (no se dibuja el píxel femenino en drawY = -16).
        const auto otherOrigin = SpriteOverlay::tileToScreen(10, 4, 8, 4, 240, 160);
        const int otherDrawY = otherOrigin.second + SpriteOverlay::kTileSize - 32;
        QCOMPARE(storage[static_cast<size_t>(otherDrawY) * frame.stride + otherOrigin.first], 0u);
        QVERIFY(storage[static_cast<size_t>(otherOrigin.second) * frame.stride + otherOrigin.first] != 0u);
    }

    void TestSpriteAtlasClearsPoisonedGenderOnSwitch() {
        SpriteSnapshot preview;
        preview.width = 16;
        preview.height = 32;
        preview.pixels.assign(16u * 32u, 0xFFCC00CCu);

        SpriteSnapshot confirmed;
        confirmed.width = 16;
        confirmed.height = 32;
        confirmed.pixels.assign(16u * 32u, 0xFF00CCFFu);

        SpriteAtlas atlas;
        // Simula captura durante la creación de personaje cuando playerGender aún vale 0 (male).
        atlas.store("male", "down", preview);
        QVERIFY(atlas.resolve("male", "down") != nullptr);

        // Al confirmarse como female, se descarta el slot male envenenado.
        atlas.store("female", "down", confirmed);
        QVERIFY(atlas.resolve("male", "down") == nullptr);
        QVERIFY(atlas.resolve("female", "down") != nullptr);
        QCOMPARE(atlas.resolve("female", "down")->pixels[0], 0xFF00CCFFu);
    }

    void TestLoadPairFromSyntheticROM() {
        class FakeRomReader : public IMemoryReader {
        public:
            std::vector<uint8_t> rom = std::vector<uint8_t>(0x8000, 0u);
            uint32_t read8(uint32_t addr) override {
                if (addr >= 0x08000000u && addr < 0x08000000u + rom.size()) {
                    return rom[addr - 0x08000000u];
                }
                return 0u;
            }
            void put16(uint32_t addr, uint16_t v) {
                const size_t o = addr - 0x08000000u;
                rom[o] = static_cast<uint8_t>(v & 0xFFu);
                rom[o + 1] = static_cast<uint8_t>(v >> 8);
            }
            void put32(uint32_t addr, uint32_t v) {
                const size_t o = addr - 0x08000000u;
                for (int i = 0; i < 4; ++i) rom[o + i] = static_cast<uint8_t>((v >> (8 * i)) & 0xFFu);
            }
        } reader;

        constexpr uint32_t kGfxTable = 0x08000100u;
        constexpr uint32_t kPalTable = 0x08000200u;
        constexpr uint32_t kPalData = 0x08000300u;
        constexpr uint32_t kMaleInfo = 0x08000400u;
        constexpr uint32_t kFemaleInfo = 0x08000440u;
        constexpr uint32_t kMaleImages = 0x08000500u;
        constexpr uint32_t kFemaleImages = 0x08000540u;

        // Paleta tag 0x1100: índice 1 = rojo, índice 2 = verde.
        reader.put32(kPalTable, kPalData);
        reader.put16(kPalTable + 4u, 0x1100u);
        reader.put16(kPalData + 2u, 0x001Fu); // rojo BGR555
        reader.put16(kPalData + 4u, 0x03E0u); // verde BGR555

        auto writeChar = [&](uint32_t infoAddr, uint32_t imagesAddr, uint32_t tilesBase, uint8_t colorIdx) {
            reader.put16(infoAddr + 2u, 0x1100u); // palTag
            reader.put16(infoAddr + 6u, 0x0200u); // size 32x32 4bpp
            reader.put16(infoAddr + 8u, 32u);
            reader.put16(infoAddr + 10u, 32u);
            reader.put32(infoAddr + 0x1Cu, imagesAddr);
            for (uint32_t f = 0; f < 3u; ++f) {
                const uint32_t frameAddr = tilesBase + f * 0x200u;
                reader.put32(imagesAddr + f * 8u, frameAddr);
                reader.put16(imagesAddr + f * 8u + 4u, 0x0200u);
                // Marca el píxel (0,0) del tile 0 con colorIdx distinto por frame.
                reader.rom[(frameAddr - 0x08000000u)] = colorIdx;
                reader.rom[(frameAddr - 0x08000000u) + 1u] = static_cast<uint8_t>(f + 1u);
            }
        };

        reader.put32(kGfxTable + 0u * 4u, kMaleInfo);
        reader.put32(kGfxTable + 7u * 4u, kFemaleInfo);
        writeChar(kMaleInfo, kMaleImages, 0x08001000u, 1u);
        writeChar(kFemaleInfo, kFemaleImages, 0x08002000u, 2u);

        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPairFromROM(reader, kGfxTable, 0u, 7u, kPalTable, atlas));
        QVERIFY(atlas.hasPreloaded());

        for (const char* dir : {"down", "up", "left", "right"}) {
            QVERIFY(atlas.resolve("male", dir) != nullptr);
            QVERIFY(atlas.resolve("female", dir) != nullptr);
        }
        // Male tiene rojo (R=0xFF) y Female tiene verde (G=0xFF).
        QCOMPARE(atlas.resolve("male", "down")->pixels[0], 0xFF0000FFu);
        QCOMPARE(atlas.resolve("female", "down")->pixels[0], 0xFF00FF00u);
        // Right es espejado horizontal de Left.
        QCOMPARE(atlas.resolve("male", "left")->pixels[0], 0xFF0000FFu);
        QCOMPARE(atlas.resolve("male", "right")->pixels[31], 0xFF0000FFu);
    }

    void TestAnimationCyclesFramesFromTheROMTables() {
        AnimatedRom reader;
        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, unboundSprites(AnimatedRom::kGfx, AnimatedRom::kPal), atlas));

        const uint32_t stand = frameColor(atlas.resolve("male", "down", "walk"));
        const uint32_t step = frameColor(atlas.animationFrame("male", "down", "walk", 0));
        QVERIFY(step != 0u && step != stand);
        QCOMPARE(frameColor(atlas.animationFrame("male", "down", "walk", 140)), stand); // 8 ticks ≈ 134 ms
        QCOMPARE(frameColor(atlas.animationFrame("male", "down", "walk", 280)), step);  // en bucle
        const uint32_t run = frameColor(atlas.animationFrame("male", "down", "run", 0));
        QVERIFY(run != 0u && run != step && run != stand);
        QVERIFY(atlas.animationFrame("female", "right", "mach_bike", 0) != nullptr);
        QVERIFY(atlas.resolve("female", "down", "surf") != nullptr);
        QVERIFY(atlas.animationFrame("unknown", "down", "walk", 0) == nullptr);
    }

    void TestAChosenLookReplacesTheGenderGraphics() {
        AnimatedRom reader;
        PlayerSprites sprites = unboundSprites(AnimatedRom::kGfx, AnimatedRom::kPal);
        // Un aspecto cuyos gráficos son los de ella, en el orden de sus entradas.
        sprites.looks = {{0x205, AnimatedRom::kGfx + 7u * 4u}};
        for (auto& mode : sprites.modes) mode.lookEntry = mode.femaleEntry - 7u;
        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, sprites, atlas));

        GameState state{5, 9, 4, "down", "idle", true, "male"};
        QCOMPARE(atlas.characterOf(state), std::string("male"));
        state.look = 0x999; // desconocido: se dibuja según su género
        QCOMPARE(atlas.characterOf(state), std::string("male"));
        state.look = 0x205;
        const std::string who = atlas.characterOf(state);
        QVERIFY(who != "male");
        QCOMPARE(atlas.resolve(who, "down", "surf")->pixels, atlas.resolve("female", "down", "surf")->pixels);
        reader.showPlayer(8, 0, false);
        QCOMPARE(GbaSpriteExtractor::readLocalPose(reader, atlas, who)->mode, std::string("mach_bike"));
    }

    void TestSurfAndFieldMoveUseTheirOwnGraphicsEntries() {
        AnimatedRom reader;
        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, unboundSprites(AnimatedRom::kGfx, AnimatedRom::kPal), atlas));
        // Entrada 2 = surf y 3 = movimiento de campo (verificado en la ROM real).
        reader.showPlayer(2, 0, false);
        auto pose = GbaSpriteExtractor::readLocalPose(reader, atlas, "male");
        QVERIFY(pose.has_value());
        QCOMPARE(pose->mode, std::string("surf"));
        reader.showPlayer(8, 0, false);
        QCOMPARE(GbaSpriteExtractor::readLocalPose(reader, atlas, "female")->mode, std::string("mach_bike"));
        reader.showPlayer(3, 0, false);
        QCOMPARE(GbaSpriteExtractor::readLocalPose(reader, atlas, "male")->mode, std::string("field_move"));
    }

    void TestLocalPoseReportsRealFacingAndMode() {
        AnimatedRom reader;
        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, unboundSprites(AnimatedRom::kGfx, AnimatedRom::kPal), atlas));

        reader.showPlayer(0, 2, true); // quieto mirando al este
        auto pose = GbaSpriteExtractor::readLocalPose(reader, atlas, "male");
        QVERIFY(pose.has_value());
        QCOMPARE(pose->direction, std::string("right"));
        QCOMPARE(pose->mode, std::string("walk"));

        reader.showPlayer(0, 10, false); // paso de carrera hacia arriba
        pose = GbaSpriteExtractor::readLocalPose(reader, atlas, "male");
        QCOMPARE(pose->mode, std::string("run"));
        QCOMPARE(pose->direction, std::string("up"));

        reader.showPlayer(6, 0, false); // gráfico que no es del jugador
        QVERIFY(!GbaSpriteExtractor::readLocalPose(reader, atlas, "male").has_value());
    }

    void TestEveryFrameOfAPlayerSheetKeepsItsMode() {
        AnimatedRom reader;
        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, unboundSprites(AnimatedRom::kGfx, AnimatedRom::kPal), atlas));
        // Un cuadro que ninguna animación usa (p. ej. la rueda levantada de la
        // bici): se sabe el modo, pero no hacia dónde mira.
        reader.showPlayer(1, 15, false);
        const auto pose = GbaSpriteExtractor::readLocalPose(reader, atlas, "male");
        QVERIFY(pose.has_value());
        QCOMPARE(pose->mode, std::string("mach_bike"));
        QVERIFY(pose->direction.empty());
    }

    void TestTheTextLayerIsKnownPixelByPixel() {
        AnimatedRom reader; // su RAM hace de registros y VRAM
        const auto w = [&](uint32_t a, uint16_t v) { reader.ram[a] = v & 0xFF; reader.ram[a + 1] = v >> 8; };
        w(0x04000000u, 0x0100u);   // BG0 encendido
        w(0x04000008u, 0x1F08u);   // gráficos en 0x06008000, mapa en 0x0600F800
        w(0x0600F800u + 2u * 33u, 1u); // casilla (1, 1): tile 1
        reader.ram[0x06008000u + 32u] = 0x0Fu; // solo su primer píxel es opaco

        auto mask = SpriteOverlay::uiLayerMask(reader, 0, 0);
        QCOMPARE(mask.size(), static_cast<size_t>(240 * 160));
        QCOMPARE(int(mask[8 * 240 + 8]), 1);
        QCOMPARE(int(mask[8 * 240 + 9]), 0); // transparente: ahí sí se ve al jugador
        QCOMPARE(int(mask[0]), 0);

        mask = SpriteOverlay::uiLayerMask(reader, 8, 8); // el desplazamiento cuenta
        QCOMPARE(int(mask[0]), 1);

        w(0x04000000u, 0x0000u); // capa apagada
        QCOMPARE(int(SpriteOverlay::uiLayerMask(reader, 0, 0)[8 * 240 + 8]), 0);
    }

    void TestOverlayAnimatesMovingRemotePlayers() {
        AnimatedRom reader;
        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, unboundSprites(AnimatedRom::kGfx, AnimatedRom::kPal), atlas));

        RemotePlayerLayer layer;
        layer.updateLocal(GameState{5, 8, 4, "down", "idle", true});
        GameState remote{5, 9, 4, "down", "moving", true, "male", "run"};
        layer.onPlayerStateUpdate(PlayerState{"a", remote, 1000});
        remote.y = 5;
        layer.onPlayerStateUpdate(PlayerState{"a", remote, 2000});

        const auto pixelAt = [&](uint64_t now) {
            std::vector<uint32_t> storage;
            FrameBuffer frame = makeFrame(storage, 240, 160);
            SpriteOverlay::drawWithAtlas(frame, layer, 8, 4, now, atlas);
            const auto pos = layer.interpolate(layer.visiblePlayers().front(), now);
            const auto origin = SpriteOverlay::tileToScreen(pos.first, pos.second, 8, 4, 240, 160);
            return storage[static_cast<size_t>(origin.second) * frame.stride + static_cast<size_t>(origin.first)];
        };
        QCOMPARE(pixelAt(2000), frameColor(atlas.animationFrame("male", "down", "run", 1000)));
        QCOMPARE(pixelAt(2100), frameColor(atlas.animationFrame("male", "down", "run", 1100)));
        // Contra una pared (sin avanzar) el juego camina en el sitio.
        QCOMPARE(pixelAt(2600), frameColor(atlas.animationFrame("male", "down", "walk", 1600)));
        remote.movement = "idle";
        layer.onPlayerStateUpdate(PlayerState{"a", remote, 3000});
        QCOMPARE(pixelAt(3500), frameColor(atlas.resolve("male", "down", "walk")));
    }

    void TestSurfingRemotePlayerRidesAnAnimatedMount() {
        AnimatedRom reader;
        // SpriteTemplate de la montura: paleta, anims (+8) e imágenes (+0xC).
        constexpr uint32_t kTemplate = 0x08060000u, kAnims = 0x08060100u, kImages = 0x08060200u;
        reader.put16(kTemplate + 2u, 0x1100u);
        reader.put32(kTemplate + 8u, kAnims);
        reader.put32(kTemplate + 12u, kImages);
        for (uint32_t f = 0; f < 6u; ++f) {
            const uint32_t tiles = 0x08061000u + f * 0x200u;
            reader.put32(kImages + f * 8u, tiles);
            reader.put16(kImages + f * 8u + 4u, 0x200u);
            std::fill_n(reader.rom.begin() + (tiles - 0x08000000u), 0x200u, static_cast<uint8_t>(0xAA + f * 0x11));
        }
        for (uint32_t d = 0; d < 4u; ++d) {
            const uint32_t cmds = 0x08060300u + d * 0x20u, first = d == 3u ? 4u : d * 2u;
            const uint32_t flip = d == 3u ? 0x400000u : 0u;
            reader.put32(kAnims + d * 4u, cmds);
            reader.put32(cmds, first | (48u << 16) | flip);
            reader.put32(cmds + 4u, (first + 1u) | (48u << 16) | flip);
            reader.put32(cmds + 8u, 0xFFFEu);
        }

        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, unboundSprites(AnimatedRom::kGfx, AnimatedRom::kPal), atlas));
        QVERIFY(GbaSpriteExtractor::loadSurfMount(reader, kTemplate, AnimatedRom::kPal, atlas));
        const uint32_t mount = frameColor(atlas.animationFrame("mount", "down", "surf", 0));
        QVERIFY(mount != 0u);
        QVERIFY(frameColor(atlas.animationFrame("mount", "down", "surf", 900)) != mount);

        const auto draw = [&](const std::string& mode, const std::string& gender = "male") {
            RemotePlayerLayer layer;
            layer.updateLocal(GameState{5, 8, 4, "down", "idle", true});
            layer.onPlayerStateUpdate(PlayerState{"a", GameState{5, 9, 4, "down", "idle", true, gender, mode}, 0});
            std::vector<uint32_t> storage;
            FrameBuffer frame = makeFrame(storage, 240, 160);
            SpriteOverlay::drawWithAtlas(frame, layer, 8, 4, 0, atlas);
            return storage;
        };
        const auto origin = SpriteOverlay::tileToScreen(9, 4, 8, 4, 240, 160);
        // La montura asoma 8 px por debajo del jinete (cuyo pie es origin.y + 15).
        const size_t below = static_cast<size_t>(origin.second + 20) * 240u + static_cast<size_t>(origin.first);
        QCOMPARE(draw("surf")[below], mount);
        QCOMPARE(draw("walk")[below], 0u);

        // Con paleta propia para ella, la jugadora monta la suya.
        reader.put32(AnimatedRom::kPal + 8u, 0x08000340u);
        reader.put16(AnimatedRom::kPal + 12u, 0x1110u);
        for (uint32_t c = 1; c < 16u; ++c) reader.put16(0x08000340u + c * 2u, c * 0x21u);
        QVERIFY(GbaSpriteExtractor::loadSurfMount(reader, kTemplate, AnimatedRom::kPal, atlas, 0x1110u, "mount_female"));
        const uint32_t hers = frameColor(atlas.animationFrame("mount_female", "down", "surf", 0));
        QVERIFY(hers != 0u && hers != mount);
        QCOMPARE(draw("surf", "female")[below], hers);
        QCOMPARE(draw("surf")[below], mount);
    }

    void TestNameLabelsFollowPlayersOnTheSameMap() {
        RemotePlayerLayer layer;
        layer.updateLocal(GameState{5, 8, 4, "down", "idle", true});
        const auto add = [&](const char* id, const char* name, GameState state) {
            layer.onPlayerStateUpdate(PlayerState{id, state, 0, name});
        };
        add("a", "Misty", GameState{5, 9, 4, "down", "idle", true});
        add("b", "Brock", GameState{9, 9, 4, "down", "idle", true});  // otro mapa
        add("c", "", GameState{5, 7, 4, "down", "idle", true});       // sin nombre
        add("d", "Lejos", GameState{5, 60, 4, "down", "idle", true}); // fuera de pantalla

        const auto labels = SpriteOverlay::nameLabels(layer, 8, 4, 0, 240, 160);
        QCOMPARE(labels.size(), static_cast<size_t>(1));
        QCOMPARE(labels[0].name, std::string("Misty"));
        // Centrada sobre la casilla y por encima de la cabeza del sprite 32x32.
        const auto origin = SpriteOverlay::tileToScreen(9, 4, 8, 4, 240, 160);
        QCOMPARE(labels[0].x, origin.first + 8);
        // Por encima del cuadro entero del sprite: ninguna animación lo pisa.
        QCOMPARE(labels[0].y, origin.second - 16);

        const auto own = SpriteOverlay::localNameLabel("Ash", 240, 160);
        QCOMPARE(own.x, 120);
        QCOMPARE(own.y, labels[0].y);
    }

    void TestNameLabelsArePaintedAboveTheirAnchorAtAnyScale() {
        QImage image(480, 320, QImage::Format_RGB32);
        image.fill(Qt::green);
        {
            QPainter painter(&image);
            paintNameLabels(painter, {NameLabel{"Ash", 120, 58}}, 2.0);
        }
        int painted = 0, below = 0, top = image.height(), bottom = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixel(x, y) == qRgb(0, 255, 0)) continue;
                ++painted;
                top = std::min(top, y);
                bottom = std::max(bottom, y);
                if (y > 116 || x < 180 || x > 300) ++below;
            }
        }
        QVERIFY(painted > 50);
        QCOMPARE(below, 0);
        QVERIFY2(bottom - top <= 14, "la etiqueta no debe superar 7 px de GBA de alto");
    }

    void TestLoadAllPlayerModesFromSyntheticROM() {
        class FakeRomReader : public IMemoryReader {
        public:
            std::vector<uint8_t> rom = std::vector<uint8_t>(0x8000, 0u);
            uint32_t read8(uint32_t addr) override {
                if (addr >= 0x08000000u && addr < 0x08000000u + rom.size())
                    return rom[addr - 0x08000000u];
                return 0u;
            }
            void put16(uint32_t addr, uint16_t value) {
                const size_t offset = addr - 0x08000000u;
                rom[offset] = static_cast<uint8_t>(value & 0xFFu);
                rom[offset + 1u] = static_cast<uint8_t>(value >> 8);
            }
            void put32(uint32_t addr, uint32_t value) {
                for (int i = 0; i < 4; ++i)
                    rom[addr - 0x08000000u + static_cast<size_t>(i)] = static_cast<uint8_t>(value >> (i * 8));
            }
        } reader;

        constexpr uint32_t kGfxTable = 0x08000100u;
        constexpr uint32_t kPalTable = 0x08000200u;
        constexpr uint32_t kPalData = 0x08000300u;
        reader.put32(kPalTable, kPalData);
        reader.put16(kPalTable + 4u, 0x1100u);
        for (uint16_t color = 1; color < 16u; ++color)
            reader.put16(kPalData + color * 2u, static_cast<uint16_t>(color * 0x421u));

        for (uint32_t index = 0; index < 14u; ++index) {
            const uint32_t info = 0x08000400u + index * 0x40u;
            const uint32_t images = 0x08000A00u + index * 0x20u;
            reader.put32(kGfxTable + index * 4u, info);
            reader.put16(info + 2u, 0x1100u);
            reader.put16(info + 6u, 0x0200u);
            reader.put16(info + 8u, 32u);
            reader.put16(info + 10u, 32u);
            reader.put32(info + 0x1Cu, images);
            for (uint32_t direction = 0; direction < 3u; ++direction) {
                const uint32_t tiles = 0x08001000u + index * 0x600u + direction * 0x200u;
                reader.put32(images + direction * 8u, tiles);
                reader.put16(images + direction * 8u + 4u, 0x0200u);
                const uint8_t pixelIndex = static_cast<uint8_t>((index % 14u) + 1u);
                std::fill_n(reader.rom.begin() + static_cast<std::ptrdiff_t>(tiles - 0x08000000u),
                            0x0200u, static_cast<uint8_t>(pixelIndex | (pixelIndex << 4)));
            }
        }

        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, unboundSprites(kGfxTable, kPalTable), atlas));
        QVERIFY(atlas.hasPreloaded());
        QVERIFY(atlas.resolve("male", "down", "mach_bike") != nullptr);
        QVERIFY(atlas.resolve("female", "up", "surf") != nullptr);
        const SpriteSnapshot* bike = atlas.resolve("male", "down", "mach_bike");
        QVERIFY(bike->pixels != atlas.resolve("male", "down", "walk")->pixels);
    }

    void TestNarrowWalkingSpritesLoadEvenWhenTheGameReservesMoreSpace() {
        // Emerald: el jugador a pie es 16x32 (256 bytes por cuadro) aunque su
        // ficha declare 512.
        std::vector<uint8_t> rom(0x1000, 0);
        const auto put32 = [&](uint32_t at, uint32_t v) { for (int i = 0; i < 4; ++i) rom[at + i] = static_cast<uint8_t>(v >> (8 * i)); };
        const auto put16 = [&](uint32_t at, uint16_t v) { rom[at] = v & 0xFF; rom[at + 1] = v >> 8; };
        constexpr uint32_t kBase = 0x08000000;
        put32(0x000, kBase + 0x100);            // tabla de gráficos
        put16(0x102, 0x1100);                   // paletteTag
        put16(0x106, 512);                      // size
        put16(0x108, 16); put16(0x10A, 32);
        put32(0x11C, kBase + 0x200);            // images
        for (int f = 0; f < 3; ++f) { put32(0x200 + f * 8, kBase + 0x400 + f * 0x100); put16(0x204 + f * 8, 256); }
        put32(0x300, kBase + 0x340); put16(0x304, 0x1100);
        put16(0x342, 0x001F);                   // color 1
        for (int b = 0; b < 0x300; ++b) rom[0x400 + b] = 0x11;
        FixtureRom reader(rom);
        PlayerSprites sprites;
        sprites.gfxTable = kBase;
        sprites.paletteTable = kBase + 0x300;
        sprites.modes = {PlayerModeSprites{"walk", 0, 0, 4, true, StandFrames::Sheet}};
        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, sprites, atlas));
        const auto* down = atlas.resolve("female", "down", "walk");
        QVERIFY(down != nullptr);
        QCOMPARE(down->width, 16);
        QCOMPARE(down->height, 32);
    }

    void TestLoadAndClassifyModesFromLocalUnboundROM() {
        const char* romPath = std::getenv("PPW_UNBOUND_ROM");
        if (!romPath || !*romPath) QSKIP("Set PPW_UNBOUND_ROM to a user-owned Unbound ROM for this local integration check.");

        std::ifstream input(romPath, std::ios::binary);
        QVERIFY(input.good());
        class FileRomReader : public IMemoryReader {
        public:
            explicit FileRomReader(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}
            uint32_t read8(uint32_t addr) override {
                if (addr < 0x08000000u) return 0u;
                const size_t offset = static_cast<size_t>(addr - 0x08000000u);
                return offset < bytes_.size() ? bytes_[offset] : 0u;
            }
        private:
            std::vector<uint8_t> bytes_;
        } reader(std::vector<uint8_t>(std::istreambuf_iterator<char>(input), {}));

        SpriteAtlas atlas;
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, unbound().sprites, atlas));
        static const char* const genders[] = {"male", "female"};
        static const char* const modes[] = {
            "walk", "run", "mach_bike", "surf", "field_move", "fishing"
        };
        static const char* const directions[] = {"down", "up", "left", "right"};
        for (const char* gender : genders) {
            for (const char* mode : modes) {
                for (const char* direction : directions) {
                    const SpriteSnapshot* sprite = atlas.resolve(gender, direction, mode);
                    QVERIFY2(sprite && sprite->valid(), mode);
                }
            }
            for (const char* direction : directions) {
                // Quieto mira hacia donde dice su dirección: el cuadro sale de esa animación.
                for (const char* mode : {"walk", "mach_bike", "surf", "fishing"}) {
                    bool facing = false;
                    for (uint64_t ms = 0; ms < 2000; ms += 10) {
                        facing = facing || atlas.animationFrame(gender, direction, mode, ms)->pixels ==
                                               atlas.resolve(gender, direction, mode)->pixels;
                    }
                    QVERIFY2(facing, qPrintable(QString("%1 %2 %3").arg(gender, mode, direction)));
                }
                for (const char* mode : {"walk", "run", "mach_bike"}) {
                    // Los pasos cambian de cuadro a lo largo del ciclo.
                    QVERIFY2(atlas.animationFrame(gender, direction, mode, 0)->pixels !=
                                 atlas.animationFrame(gender, direction, mode, 70)->pixels ||
                             atlas.animationFrame(gender, direction, mode, 0)->pixels !=
                                 atlas.animationFrame(gender, direction, mode, 140)->pixels, mode);
                }
            }
        }

        QVERIFY(GbaSpriteExtractor::loadSurfMount(
            reader, unbound().sprites.surfMountTemplate, unbound().sprites.paletteTable, atlas));
        for (const char* direction : directions) {
            QVERIFY(atlas.animationFrame("mount", direction, "surf", 0)->pixels !=
                    atlas.animationFrame("mount", direction, "surf", 900)->pixels);
        }

        RemotePlayerLayer layer;
        GameState local;
        local.valid = true;
        local.map_id = 1u;
        local.x = 10u;
        local.y = 10u;
        layer.updateLocal(local);
        GameState remote = local;
        remote.gender = "female";
        remote.direction = "down";
        remote.movement = "moving";
        remote.avatar_mode = "surf";
        layer.onPlayerStateUpdate(PlayerState{"remote", remote, 1000u});
        std::vector<uint32_t> framebuffer(240u * 160u, 0u);
        FrameBuffer frame{framebuffer.data(), 240u, 240, 160};
        SpriteOverlay::drawWithAtlas(frame, layer, 10u, 10u, 1000u, atlas);
        QVERIFY(countChanged(framebuffer) > 0u);
    }
};

QTEST_MAIN(SpriteOverlayTest)
#include "sprite_overlay_test.moc"
