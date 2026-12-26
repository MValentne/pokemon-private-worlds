#ifndef PPW_CLIENT_RENDERING_CAMERA_H
#define PPW_CLIENT_RENDERING_CAMERA_H

#include <cstdint>
#include <utility>

#include "adapters/gba/pokemon-unbound/unbound_adapter.h"

// Posición de la cámara en casillas, con precisión de píxel: parte de la
// casilla del jugador y sigue el desplazamiento de fondo que el juego aplica,
// para que los remotos queden fijos sobre el mapa mientras uno camina.
class CameraTracker {
public:
    // Una llamada por frame emulado, con los registros BGxHOFS/BGxVOFS del mapa.
    std::pair<double, double> update(const GameState& local, uint16_t scrollX, uint16_t scrollY);

private:
    bool hasLast_ = false;
    uint32_t map_ = 0;
    uint16_t lastX_ = 0, lastY_ = 0;
    uint16_t lastScrollX_ = 0, lastScrollY_ = 0;
    int pixelX_ = 0, pixelY_ = 0;
    int stillFrames_ = 0;
};

#endif // PPW_CLIENT_RENDERING_CAMERA_H
