#include <peakemi/reporting/NearFieldRender.h>

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>

#include <algorithm>
#include <array>
#include <cmath>

namespace peakemi::reporting {

QColor heatColour(double level, double low, double high)
{
    static constexpr std::array<std::array<int, 3>, 5> Stops{{{{0x0B, 0x16, 0x5B}},
                                                              {{0x1F, 0x8F, 0xC9}},
                                                              {{0x3C, 0xC0, 0x6A}},
                                                              {{0xF1, 0xD2, 0x2E}},
                                                              {{0xD6, 0x2D, 0x20}}}};
    const double span = std::max(high - low, 1e-9);
    const double t =
        std::clamp((level - low) / span, 0.0, 1.0) * static_cast<double>(Stops.size() - 1);
    const auto index = std::min(static_cast<std::size_t>(t), Stops.size() - 2);
    const double f = t - static_cast<double>(index);
    const auto mix = [f](int a, int b) { return static_cast<int>(std::lround(a + (b - a) * f)); };
    const auto& a = Stops[index];
    const auto& b = Stops[index + 1];
    return QColor{mix(a[0], b[0]), mix(a[1], b[1]), mix(a[2], b[2])};
}

QImage renderNearFieldMap(const NearFieldMap& map, int width)
{
    QImage photo;
    if (!map.photo.empty()) {
        (void)photo.loadFromData(reinterpret_cast<const uchar*>(map.photo.data()),
                                 static_cast<int>(map.photo.size()));
    }
    constexpr int ScaleWidth = 70;
    const int boardWidth = std::max(100, width - ScaleWidth);
    if (!photo.isNull()) {
        photo = photo.scaledToWidth(boardWidth, Qt::SmoothTransformation);
    } else {
        photo = QImage{boardWidth, boardWidth * 2 / 3, QImage::Format_RGB32};
        photo.fill(QColor{0xE8, 0xE8, 0xE8});
    }
    QImage image{boardWidth + ScaleWidth, photo.height(), QImage::Format_RGB32};
    image.fill(Qt::white);
    QPainter painter{&image};
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.drawImage(QPoint{0, 0}, photo);
    if (map.spots.empty()) {
        return image;
    }

    double low = map.spots.front().level;
    double high = low;
    for (const auto& spot : map.spots) {
        low = std::min(low, spot.level);
        high = std::max(high, spot.level);
    }
    if (high - low < 1.0) {
        high = low + 1.0;
    }

    // Between the spots, inverse-distance weighting on a coarse grid, shown
    // only near the spots: far from all of them there is nothing to say.
    const double w = photo.width();
    const double h = photo.height();
    constexpr int Cell = 8;
    const double reach = 0.22 * std::max(w, h);
    for (int y = 0; y < photo.height(); y += Cell) {
        for (int x = 0; x < photo.width(); x += Cell) {
            const double px = x + Cell / 2.0;
            const double py = y + Cell / 2.0;
            double weights = 0.0;
            double sum = 0.0;
            double nearest = 1e300;
            for (const auto& spot : map.spots) {
                const double dx = px - spot.x * w;
                const double dy = py - spot.y * h;
                const double distance2 = dx * dx + dy * dy;
                nearest = std::min(nearest, std::sqrt(distance2));
                const double weight = 1.0 / std::max(distance2, 1.0);
                weights += weight;
                sum += weight * spot.level;
            }
            if (nearest > reach) {
                continue;
            }
            QColor colour = heatColour(sum / weights, low, high);
            colour.setAlpha(static_cast<int>(150.0 * (1.0 - nearest / reach)));
            painter.fillRect(QRect{x, y, Cell, Cell}, colour);
        }
    }

    // The spots, with their level.
    QFont font = painter.font();
    font.setPointSizeF(std::max(7.0, w / 110.0));
    painter.setFont(font);
    const QFontMetricsF metrics{font};
    for (const auto& spot : map.spots) {
        const QPointF centre{spot.x * w, spot.y * h};
        painter.setPen(QPen{Qt::black, 1.2});
        painter.setBrush(heatColour(spot.level, low, high));
        painter.drawEllipse(centre, 6.0, 6.0);
        const auto label = QString::number(spot.level, 'f', 1);
        const QRectF box{centre + QPointF{8.0, -metrics.height() / 2.0 - 1.0},
                         QSizeF{metrics.horizontalAdvance(label) + 6.0, metrics.height() + 2.0}};
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{255, 255, 255, 210});
        painter.drawRoundedRect(box, 2.0, 2.0);
        painter.setPen(Qt::black);
        painter.drawText(box, Qt::AlignCenter, label);
    }

    // The scale.
    const QRectF scale{w + 10.0, 10.0, 14.0, h - 20.0};
    for (int y = 0; y < static_cast<int>(scale.height()); ++y) {
        const double level = high - (high - low) * y / std::max(1.0, scale.height() - 1.0);
        painter.fillRect(QRectF{scale.left(), scale.top() + y, scale.width(), 1.0},
                         heatColour(level, low, high));
    }
    painter.setPen(Qt::black);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(scale);
    const auto unit = amplitudeUnitKey(map.unit);
    const auto unitText = QString::fromUtf8(unit.data(), static_cast<qsizetype>(unit.size()));
    painter.drawText(QPointF{scale.right() + 3.0, scale.top() + metrics.ascent()},
                     QString::number(high, 'f', 0));
    painter.drawText(QPointF{scale.right() + 3.0, scale.bottom()}, QString::number(low, 'f', 0));
    painter.drawText(QPointF{scale.right() + 3.0, scale.center().y()}, unitText);
    return image;
}

} // namespace peakemi::reporting
