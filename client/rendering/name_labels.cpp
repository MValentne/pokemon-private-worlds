#include "client/rendering/name_labels.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QRectF>
#include <QString>

#include <algorithm>
#include <cmath>

void paintNameLabels(QPainter& painter, const std::vector<NameLabel>& labels, double scale) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font = painter.font();
    font.setPixelSize(std::max(9, static_cast<int>(std::lround(7.0 * scale))));
    font.setBold(true);
    painter.setFont(font);
    const QFontMetricsF metrics(font);
    for (const NameLabel& label : labels) {
        const QString text = QString::fromStdString(label.name);
        const double width = metrics.horizontalAdvance(text) + 2.0 * scale;
        const QRectF box(label.x * scale - width / 2.0, label.y * scale - metrics.height(),
                         width, metrics.height());
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 160));
        painter.drawRoundedRect(box, scale, scale);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, text);
    }
    painter.restore();
}
