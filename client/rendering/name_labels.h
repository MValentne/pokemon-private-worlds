#ifndef PPW_CLIENT_RENDERING_NAME_LABELS_H
#define PPW_CLIENT_RENDERING_NAME_LABELS_H

#include <vector>

#include "client/rendering/sprite_overlay.h"

class QPainter;

// Dibuja los nombres sobre la imagen ya escalada, para que se lean nítidos.
// `scale` es cuántos píxeles de pantalla ocupa un píxel de GBA.
void paintNameLabels(QPainter& painter, const std::vector<NameLabel>& labels, double scale);

#endif // PPW_CLIENT_RENDERING_NAME_LABELS_H
