#ifndef PPW_CLIENT_RENDERING_SPRITE_OVERLAY_H
#define PPW_CLIENT_RENDERING_SPRITE_OVERLAY_H

#include <cstddef>
#include <cstdint>
#include <utility>

#include "client/rendering/remote_players.h"
#include "client/rendering/sprite_extractor.h"

// Frame GBA en formato mColor de mGBA (32 bits, 240x160).
struct FrameBuffer {
    uint32_t* pixels = nullptr;
    size_t stride = 0;
    int width = 0;
    int height = 0;
};

// Dibuja sprites de los jugadores remotos visibles sobre un frame del emulador.
class SpriteOverlay {
public:
    static constexpr int kTileSize = 16;

    // Convierte coordenadas de tile a píxel de pantalla con la cámara centrada
    // en el jugador local.
    static std::pair<int, int> tileToScreen(double tileX, double tileY,
                                            uint16_t localX, uint16_t localY,
                                            int width, int height);

    static void draw(FrameBuffer& frame, const RemotePlayerLayer& layer,
                     uint16_t localX, uint16_t localY, uint64_t now_ms,
                     const SpriteSnapshot* remoteSprite = nullptr);

    static void drawWithAtlas(FrameBuffer& frame, const RemotePlayerLayer& layer,
                              uint16_t localX, uint16_t localY, uint64_t now_ms,
                              const SpriteAtlas& atlas);
};

#endif // PPW_CLIENT_RENDERING_SPRITE_OVERLAY_H
