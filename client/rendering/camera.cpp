#include "client/rendering/camera.h"

#include <cstdlib>

namespace {
constexpr int kTile = 16;
// El juego cambia la casilla un frame antes de mover el fondo: solo tras
// varios frames quietos se da por terminado el paso.
constexpr int kRestFrames = 8;

// Diferencia entre dos lecturas de un registro de scroll, que da la vuelta.
int scrollDelta(uint16_t now, uint16_t before) {
    const int delta = (now - before) & 0xFF;
    return delta >= 128 ? delta - 256 : delta;
}
} // namespace

std::pair<double, double> CameraTracker::update(const GameState& local, uint16_t scrollX, uint16_t scrollY) {
    const int targetX = local.x * kTile, targetY = local.y * kTile;
    bool snap = !hasLast_ || local.map_id != map_;
    if (!snap) {
        const int dx = scrollDelta(scrollX, lastScrollX_), dy = scrollDelta(scrollY, lastScrollY_);
        pixelX_ += dx;
        pixelY_ += dy;
        const bool stepStarted = local.x != lastX_ || local.y != lastY_;
        stillFrames_ = dx == 0 && dy == 0 && !stepStarted ? stillFrames_ + 1 : 0;
        // La cámara nunca va más de una casilla por detrás: si no, es un warp.
        snap = stillFrames_ >= kRestFrames || std::abs(targetX - pixelX_) > kTile ||
               std::abs(targetY - pixelY_) > kTile;
    }
    if (snap) {
        pixelX_ = targetX;
        pixelY_ = targetY;
    }
    hasLast_ = true;
    map_ = local.map_id;
    lastX_ = local.x;
    lastY_ = local.y;
    lastScrollX_ = scrollX;
    lastScrollY_ = scrollY;
    return {static_cast<double>(pixelX_) / kTile, static_cast<double>(pixelY_) / kTile};
}
