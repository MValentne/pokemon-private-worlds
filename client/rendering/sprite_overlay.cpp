#include "client/rendering/sprite_overlay.h"

#include <algorithm>
#include <array>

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

} // namespace

std::pair<int, int> SpriteOverlay::tileToScreen(double tileX, double tileY,
                                                uint16_t localX, uint16_t localY,
                                                int width, int height) {
    const int x = static_cast<int>((tileX - localX) * kTileSize + (width - kTileSize) / 2);
    const int y = static_cast<int>((tileY - localY) * kTileSize + (height - kTileSize) / 2);
    return {x, y};
}

void SpriteOverlay::draw(FrameBuffer& frame, const RemotePlayerLayer& layer,
                         uint16_t localX, uint16_t localY, uint64_t now_ms) {
    if (!frame.pixels || frame.stride < static_cast<size_t>(frame.width) ||
        frame.width <= 0 || frame.height <= 0) {
        return;
    }
    for (const auto& player : layer.visiblePlayers()) {
        const auto pos = layer.interpolate(player, now_ms);
        const auto origin = tileToScreen(pos.first, pos.second, localX, localY,
                                         frame.width, frame.height);
        const int x0 = std::max(0, origin.first);
        const int y0 = std::max(0, origin.second);
        const int x1 = std::min(frame.width, origin.first + kTileSize);
        const int y1 = std::min(frame.height, origin.second + kTileSize);
        if (x0 >= x1 || y0 >= y1) continue;
        drawAvatar(frame, origin.first, origin.second, player.state.direction,
                   playerColor(player.player_id));
    }
}
