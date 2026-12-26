#ifndef PPW_CLIENT_UI_SCENE_H
#define PPW_CLIENT_UI_SCENE_H

#include <QPainter>
#include <QPaintEvent>
#include <QPixmap>
#include <QWidget>

// Pantalla con el paisaje de fondo. Escala por enteros para no deformar los
// píxeles y guarda el resultado: solo se recalcula al cambiar la escala.
class Scene {
public:
    static int scaleFor(const QSize& art, const QSize& area) {
        const int horizontal = (area.width() + art.width() - 1) / art.width();
        const int vertical = (area.height() + art.height() - 1) / art.height();
        return qMax(1, qMax(horizontal, vertical));
    }

    // Centra la luna (mitad del dibujo) sin dejar bordes vacíos.
    static int offsetFor(int scaledWidth, int areaWidth) {
        return qBound(areaWidth - scaledWidth, (areaWidth - scaledWidth) / 2, 0);
    }

    // Pinta desde `left`, el borde derecho del panel. Se ancla arriba: si
    // sobra alto se pierden árboles, no la luna.
    void paint(QWidget* widget, int left) {
        const QSize area(widget->width() - left, widget->height());
        if (area.isEmpty()) return;
        if (art_.isNull()) art_.load(QStringLiteral(":/ui/dusk.png"));
        if (art_.isNull()) return;
        const int scale = scaleFor(art_.size(), area);
        if (scaled_.isNull() || scale != scale_) {
            scale_ = scale;
            scaled_ = art_.scaled(art_.size() * scale);
        }
        QPainter painter(widget);
        painter.setClipRect(QRect(QPoint(left, 0), area));
        painter.drawPixmap(left + offsetFor(scaled_.width(), area.width()), 0, scaled_);
    }

private:
    QPixmap art_, scaled_;
    int scale_ = 0;
};

#endif
