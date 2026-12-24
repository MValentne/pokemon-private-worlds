#include <QtTest/QtTest>

#include <cstdint>
#include <vector>

#include "client/rendering/remote_players.h"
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
        const uint32_t color = storage[static_cast<size_t>(origin.second) * frame.stride + origin.first];
        QCOMPARE(color == 0u, false);
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                QCOMPARE(storage[static_cast<size_t>(origin.second + y) * frame.stride + (origin.first + x)], color);
            }
        }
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
};

QTEST_MAIN(SpriteOverlayTest)
#include "sprite_overlay_test.moc"
