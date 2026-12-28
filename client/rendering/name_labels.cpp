#include "client/rendering/name_labels.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QString>

#include <algorithm>
#include <cmath>

void paintNameLabels(QPainter& painter, const std::vector<NameLabel>& labels, double scale) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font(QStringLiteral("Lato"));
    font.setPixelSize(std::max(11, static_cast<int>(std::lround(5.0 * scale))));
    font.setBold(true);
    const QFontMetricsF metrics(font);
    // Blanco con contorno oscuro: se lee sobre cualquier mapa sin taparlo.
    const QPen outline(QColor(0x1d, 0x10, 0x20), std::max(2.0, scale), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    for (const NameLabel& label : labels) {
        const QString text = QString::fromStdString(label.name);
        QPainterPath path;
        path.addText(label.x * scale - metrics.horizontalAdvance(text) / 2.0,
                     label.y * scale - metrics.descent(), font, text);
        painter.strokePath(path, outline);
        painter.fillPath(path, Qt::white);
    }
    painter.restore();
}
