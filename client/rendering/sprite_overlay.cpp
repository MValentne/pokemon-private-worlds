#include "client/rendering/sprite_overlay.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

// Color RGBX derivado del id de jugador, distinguible del fondo negro.
uint32_t playerColor(const std::string& playerId) {
    uint32_t hash = 2166136261u;
    for (unsigned char byte : playerId) {
        hash = (hash ^ byte) * 16777619u;
    }
    const uint32_t r = static_cast<uint32_t>((hash >> 0) & 0x7Fu) | 0x80u;
    const uint32_t g = static_cast<uint32_t>((hash >> 7) & 0x7Fu) | 0x80u;
    const uint32_t b = static_cast<uint32_t>((hash >> 14) & 0x7Fu) | 0x80u;
    return 0xFF000000u | (r) | (g << 8) | (b << 16);
}

uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000u | r | (static_cast<uint32_t>(g) << 8) |
           (static_cast<uint32_t>(b) << 16);
}

void drawAvatar(FrameBuffer& frame, int originX, int originY,
                const std::string& direction, uint32_t outfit) {
    // Pixel art original del proyecto: borde de equipo y una silueta simple.
    // El tile conserva el color identificador para que el jugador siga siendo
    // legible en fondos claros u oscuros.
    constexpr std::array<const char*, 16> avatar = {{
        "................",
        "......1111......",
        ".....122221.....",
        ".....122221.....",
        ".....122221.....",
        "......3333......",
        "....1133311.....",
        "...144333441....",
        "...144333441....",
        "...144333441....",
        "....13333331....",
        ".....355553.....",
        ".....355553.....",
        ".....66..66.....",
        ".....66..66.....",
        "................",
    }};
    const uint32_t dark = rgb(28, 31, 43);
    const uint32_t skin = rgb(244, 194, 145);
    const uint32_t accent = rgb(244, 220, 116);
    const uint32_t boots = rgb(67, 48, 45);
    const auto pixelColor = [&](char pixel) {
        switch (pixel) {
        case '1': return dark;
        case '2': return skin;
        case '3': return outfit;
        case '4': return rgb(235, 235, 224);
        case '5': return accent;
        case '6': return boots;
        default: return 0u;
        }
    };

    const uint32_t tile = outfit;
    for (int y = 0; y < SpriteOverlay::kTileSize; ++y) {
        for (int x = 0; x < SpriteOverlay::kTileSize; ++x) {
            const int px = originX + x;
            const int py = originY + y;
            if (px < 0 || py < 0 || px >= frame.width || py >= frame.height) continue;
            uint32_t color = tile;
            if (x == 0 || y == 0 || x == SpriteOverlay::kTileSize - 1 ||
                y == SpriteOverlay::kTileSize - 1) {
                color = rgb(24, 28, 40);
            } else {
                color = pixelColor(avatar[static_cast<size_t>(y)][x]);
                if (color == 0u) color = tile;
            }
            frame.pixels[static_cast<size_t>(py) * frame.stride +
                         static_cast<size_t>(px)] = color;
        }
    }

    // Un punto de mirada distinto hace visible la orientación provisional.
    int eyeX = 7;
    int eyeY = 4;
    if (direction == "left") eyeX = 6;
    else if (direction == "right") eyeX = 9;
    else if (direction == "up") eyeY = 3;
    else if (direction == "down") eyeY = 5;
    const int px = originX + eyeX;
    const int py = originY + eyeY;
    if (px >= 0 && py >= 0 && px < frame.width && py < frame.height) {
        frame.pixels[static_cast<size_t>(py) * frame.stride +
                     static_cast<size_t>(px)] = dark;
    }
}

void drawPixels(FrameBuffer& frame, int drawX, int drawY, const SpriteSnapshot& sprite) {
    for (int y = 0; y < sprite.height; ++y) {
        const int py = drawY + y;
        if (py < 0 || py >= frame.height) continue;
        for (int x = 0; x < sprite.width; ++x) {
            const uint32_t color = sprite.pixels[static_cast<size_t>(y) * static_cast<size_t>(sprite.width) +
                                                 static_cast<size_t>(x)];
            if (color == 0u) continue;
            const int px = drawX + x;
            if (px < 0 || px >= frame.width) continue;
            frame.pixels[static_cast<size_t>(py) * frame.stride + static_cast<size_t>(px)] = color;
        }
    }
}

void drawSnapshot(FrameBuffer& frame, int tileOriginX, int tileOriginY,
                  const SpriteSnapshot& sprite, uint32_t badgeColor) {
    // Ancla la base del sprite al borde inferior del tile (16x32 / 32x32 en Gen III).
    const int drawX = tileOriginX + (SpriteOverlay::kTileSize - sprite.width) / 2;
    const int drawY = tileOriginY + SpriteOverlay::kTileSize - sprite.height;

    drawPixels(frame, drawX, drawY, sprite);

    // Marcador mínimo sobre la cabeza para distinguir al jugador remoto del local.
    const int markerX = tileOriginX + SpriteOverlay::kTileSize / 2;
    const int markerY = drawY - 2;
    if (markerY >= 0 && markerY < frame.height) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int px = markerX + dx;
            if (px >= 0 && px < frame.width) {
                frame.pixels[static_cast<size_t>(markerY) * frame.stride + static_cast<size_t>(px)] = badgeColor;
            }
        }
    }
}

} // namespace

std::pair<int, int> SpriteOverlay::tileToScreen(double tileX, double tileY,
                                                double localX, double localY,
                                                int width, int height) {
    const int x = static_cast<int>(std::lround((tileX - localX) * kTileSize)) + (width - kTileSize) / 2;
    const int y = static_cast<int>(std::lround((tileY - localY) * kTileSize)) + (height - kTileSize) / 2;
    return {x, y};
}

void SpriteOverlay::drawWithAtlas(FrameBuffer& frame, const RemotePlayerLayer& layer,
                                  double localX, double localY, uint64_t now_ms,
                                  const SpriteAtlas& atlas) {
    if (!frame.pixels || frame.stride < static_cast<size_t>(frame.width) ||
        frame.width <= 0 || frame.height <= 0) {
        return;
    }
    for (const auto& player : layer.visiblePlayers()) {
        const auto pos = layer.interpolate(player, now_ms);
        const auto origin = tileToScreen(pos.first, pos.second, localX, localY,
                                         frame.width, frame.height);
        const std::string& mode = player.state.avatar_mode;
        const PlayerMotion motion = layer.motion(player.player_id, now_ms);
        const SpriteSnapshot* sprite = nullptr;
        if (motion.moving) {
            // Sin avanzar (contra una pared) el juego camina en el sitio.
            const bool slow = mode == "run" && !motion.stepping;
            sprite = atlas.animationFrame(player.state.gender, player.state.direction,
                                          slow ? std::string("walk") : mode, motion.elapsed_ms);
        }
        if (!sprite) sprite = atlas.resolve(player.state.gender, player.state.direction, mode);
        const bool useSnapshot = sprite && sprite->valid();
        const int spriteW = useSnapshot ? sprite->width : kTileSize;
        const int spriteH = useSnapshot ? sprite->height : kTileSize;
        const int drawX = useSnapshot ? (origin.first + (kTileSize - spriteW) / 2) : origin.first;
        const int drawY = useSnapshot ? (origin.second + kTileSize - spriteH) : origin.second;
        const int x0 = std::max(0, drawX);
        const int y0 = std::max(0, drawY);
        const int x1 = std::min(frame.width, drawX + spriteW);
        const int y1 = std::min(frame.height, drawY + spriteH);
        if (x0 >= x1 || y0 >= y1) continue;
        const uint32_t color = playerColor(player.player_id);
        if (useSnapshot) {
            // Surfeando no hay pasos: jinete y montura se mecen juntos (±1 px
            // cada 4 frames, como en FireRed).
            int bob = 0;
            if (mode == "surf") {
                const int phase = static_cast<int>((now_ms * 60u / 1000u / 4u) % 8u);
                bob = phase < 4 ? phase : 8 - phase;
                if (const auto* mount = atlas.animationFrame("mount", player.state.direction, "surf", now_ms)) {
                    drawPixels(frame, origin.first + (kTileSize - mount->width) / 2,
                               origin.second + kTileSize - mount->height + 8 + bob, *mount);
                }
            }
            drawSnapshot(frame, origin.first, origin.second + bob, *sprite, color);
        } else {
            drawAvatar(frame, origin.first, origin.second, player.state.direction, color);
        }
    }
}

void SpriteOverlay::draw(FrameBuffer& frame, const RemotePlayerLayer& layer,
                         double localX, double localY, uint64_t now_ms,
                         const SpriteSnapshot* remoteSprite) {
    if (!frame.pixels || frame.stride < static_cast<size_t>(frame.width) ||
        frame.width <= 0 || frame.height <= 0) {
        return;
    }
    const bool useSnapshot = remoteSprite && remoteSprite->valid();
    for (const auto& player : layer.visiblePlayers()) {
        const auto pos = layer.interpolate(player, now_ms);
        const auto origin = tileToScreen(pos.first, pos.second, localX, localY,
                                         frame.width, frame.height);
        const int spriteW = useSnapshot ? remoteSprite->width : kTileSize;
        const int spriteH = useSnapshot ? remoteSprite->height : kTileSize;
        const int drawX = useSnapshot ? (origin.first + (kTileSize - spriteW) / 2) : origin.first;
        const int drawY = useSnapshot ? (origin.second + kTileSize - spriteH) : origin.second;
        const int x0 = std::max(0, drawX);
        const int y0 = std::max(0, drawY);
        const int x1 = std::min(frame.width, drawX + spriteW);
        const int y1 = std::min(frame.height, drawY + spriteH);
        if (x0 >= x1 || y0 >= y1) continue;
        const uint32_t color = playerColor(player.player_id);
        if (useSnapshot) {
            drawSnapshot(frame, origin.first, origin.second, *remoteSprite, color);
        } else {
            drawAvatar(frame, origin.first, origin.second, player.state.direction, color);
        }
    }
}

namespace {
// La cabeza del sprite 32x32 empieza unos píxeles bajo su borde superior, que
// queda 16 px sobre la casilla.
constexpr int kNameAboveTile = 13;
} // namespace

std::vector<NameLabel> SpriteOverlay::nameLabels(const RemotePlayerLayer& layer, double localX, double localY,
                                                 uint64_t now_ms, int width, int height) {
    std::vector<NameLabel> labels;
    for (const auto& player : layer.visiblePlayers()) {
        if (player.name.empty()) continue;
        const auto pos = layer.interpolate(player, now_ms);
        const auto origin = tileToScreen(pos.first, pos.second, localX, localY, width, height);
        const NameLabel label{player.name, origin.first + kTileSize / 2, origin.second - kNameAboveTile};
        if (label.x >= 0 && label.x < width && label.y > 0 && label.y < height) labels.push_back(label);
    }
    return labels;
}

NameLabel SpriteOverlay::localNameLabel(const std::string& name, int width, int height) {
    return NameLabel{name, width / 2, (height - kTileSize) / 2 - kNameAboveTile};
}
