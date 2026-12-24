#include <QtTest/QtTest>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <vector>

#include "client/rendering/remote_players.h"
#include "client/rendering/sprite_extractor.h"
#include "client/rendering/sprite_overlay.h"

namespace {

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

    void TestSpriteAtlasResolvesAvatarModesAndDetectsVehicle() {
        SpriteAtlas atlas;
        SpriteSnapshot walk;
        walk.width = 2;
        walk.height = 2;
        walk.pixels = {1u, 1u, 1u, 1u};
        SpriteSnapshot bike;
        bike.width = 2;
        bike.height = 2;
        bike.pixels = {2u, 2u, 2u, 2u};
        atlas.storePreloaded("male", "down", walk);
        atlas.storePreloaded("male", "down", bike, "mach_bike");
        QVERIFY(atlas.resolve("male", "down", "run") != nullptr);
        QCOMPARE(atlas.resolve("male", "down", "run")->pixels[0], 1u);
        QCOMPARE(atlas.resolve("male", "down", "mach_bike")->pixels[0], 2u);
        QCOMPARE(GbaSpriteExtractor::detectAvatarMode(bike, "male", atlas), std::string("mach_bike"));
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
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(reader, kGfxTable, kPalTable, atlas));
        QVERIFY(atlas.hasPreloaded());
        QVERIFY(atlas.resolve("male", "down", "mach_bike") != nullptr);
        QVERIFY(atlas.resolve("female", "up", "surf") != nullptr);
        const SpriteSnapshot* bike = atlas.resolve("male", "down", "mach_bike");
        QCOMPARE(GbaSpriteExtractor::detectAvatarMode(*bike, "male", atlas), std::string("mach_bike"));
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
        QVERIFY(GbaSpriteExtractor::loadPlayerModesFromROM(
            reader, UnboundAdapter::ADDR_GFX_TABLE, UnboundAdapter::ADDR_PAL_TABLE, atlas));
        static const char* const genders[] = {"male", "female"};
        static const char* const modes[] = {
            "walk", "mach_bike", "acro_bike", "surf", "field_move", "fishing", "watering"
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
                const SpriteSnapshot* walking = atlas.resolve(gender, direction, "walk");
                QVERIFY(walking && walking->valid());
                QVERIFY(GbaSpriteExtractor::detectAvatarMode(*walking, gender, atlas).empty());
                for (const char* mode : {"mach_bike", "acro_bike", "surf"}) {
                    const SpriteSnapshot* sprite = atlas.resolve(gender, direction, mode);
                    QVERIFY(sprite && sprite->valid());
                    QCOMPARE(GbaSpriteExtractor::detectAvatarMode(*sprite, gender, atlas), std::string(mode));
                }
            }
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
