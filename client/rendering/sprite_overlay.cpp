#include "client/rendering/sprite_overlay.h"

#include <algorithm>
#include <functional>

namespace {

// Color ABGR opaco derivado del id de jugador, siempre distinguishable del negro.
uint32_t playerColor(const std::string& playerId) {
    const size_t hash = std::hash<std::string>{}(playerId);
    const uint32_t r = static_cast<uint32_t>((hash >> 0) & 0x7Fu) | 0x80u;
    const uint32_t g = static_cast<uint32_t>((hash >> 7) & 0x7Fu) | 0x80u;
    const uint32_t b = static_cast<uint32_t>((hash >> 14) & 0x7Fu) | 0x80u;
    return 0xFF000000u | (r) | (g << 8) | (b << 16);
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
        const uint32_t color = playerColor(player.player_id);
        const int x0 = std::max(0, origin.first);
        const int y0 = std::max(0, origin.second);
        const int x1 = std::min(frame.width, origin.first + kTileSize);
        const int y1 = std::min(frame.height, origin.second + kTileSize);
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                frame.pixels[static_cast<size_t>(y) * frame.stride + static_cast<size_t>(x)] = color;
            }
        }
    }
}
