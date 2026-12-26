#ifndef PPW_APPLICATION_FRAME_PACER_H
#define PPW_APPLICATION_FRAME_PACER_H

#include <cstdint>

// Marca cuántos cuadros tocan según el reloj: la GBA dibuja 59,7275 por segundo
// y el sonido se entrecorta o se atrasa si se emula a otro ritmo.
class FramePacer {
public:
    int due(int64_t nowMs) {
        if (last_ < 0) {
            last_ = nowMs;
            return 1;
        }
        pending_ += static_cast<double>(nowMs - last_) * 59.7275 / 1000.0;
        last_ = nowMs;
        // Tras una pausa no se intenta recuperar el tiempo perdido.
        if (pending_ > 2.0) pending_ = 2.0;
        const int frames = static_cast<int>(pending_);
        pending_ -= frames;
        return frames;
    }

private:
    int64_t last_ = -1;
    double pending_ = 0.0;
};

#endif // PPW_APPLICATION_FRAME_PACER_H
