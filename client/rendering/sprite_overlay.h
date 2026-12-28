#ifndef PPW_CLIENT_RENDERING_SPRITE_OVERLAY_H
#define PPW_CLIENT_RENDERING_SPRITE_OVERLAY_H

#include <vector>
#include <string>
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
// Nombre a dibujar sobre un jugador: (x, y) es el centro del borde inferior.
struct NameLabel {
    std::string name;
    int x = 0;
    int y = 0;
};

class SpriteOverlay {
public:
    static constexpr int kTileSize = 16;

    // Convierte coordenadas de tile a píxel de pantalla con la cámara centrada
    // en el jugador local.
    static std::pair<int, int> tileToScreen(double tileX, double tileY,
                                            double localX, double localY,
                                            int width, int height);

    // Etiquetas de los remotos visibles, en píxeles GBA.
    // 1 donde el juego pinta texto o menús (BG0, la capa de encima en 3.ª gen)
    // en un frame de 240x160; ahí no se dibuja a los demás.
    static std::vector<uint8_t> uiLayerMask(IMemoryReader& reader, uint16_t hofs, uint16_t vofs);

    static std::vector<NameLabel> nameLabels(const RemotePlayerLayer& layer, double localX, double localY,
                                             uint64_t now_ms, int width, int height);
    // El jugador local siempre está en el centro de la pantalla.
    static NameLabel localNameLabel(const std::string& name, int width, int height);

    static void draw(FrameBuffer& frame, const RemotePlayerLayer& layer,
                     double localX, double localY, uint64_t now_ms,
                     const SpriteSnapshot* remoteSprite = nullptr);

    static void drawWithAtlas(FrameBuffer& frame, const RemotePlayerLayer& layer,
                              double localX, double localY, uint64_t now_ms,
                              const SpriteAtlas& atlas,
                              const std::vector<uint8_t>* localMask = nullptr);
};

#endif // PPW_CLIENT_RENDERING_SPRITE_OVERLAY_H
