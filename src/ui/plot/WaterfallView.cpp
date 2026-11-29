#include <peakemi/ui/WaterfallView.h>

#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <array>
#include <cmath>

namespace peakemi::ui {
namespace {

constexpr double Margin = 6.0;
constexpr double AxisHeight = 18.0;
constexpr double ScaleWidth = 54.0;

[[nodiscard]] QString megahertz(Hertz frequency)
{
    return QString::number(static_cast<double>(frequency.value()) / 1e6, 'g', 6);
}

} // namespace

WaterfallView::WaterfallView(QWidget* parent) : QWidget{parent}
{
    setObjectName(QStringLiteral("waterfall"));
    setMouseTracking(true);
    setMinimumHeight(120);
    m_clock.start();
}

void WaterfallView::clear()
{
    m_rows.clear();
    m_image = QImage{};
    update();
}

void WaterfallView::addSweep(const Trace& sweep)
{
    if (sweep.amplitudes.empty()) {
        return;
    }
    // Another span or point count starts again: rows must line up.
    const Hertz start = sweep.axis.frequencyAt(0);
    const Hertz stop = sweep.axis.frequencyAt(sweep.size() - 1);
    if (!m_rows.empty() && (m_rows.front().levels.size() != sweep.amplitudes.size() ||
                            start != m_start || stop != m_stop))
    {
        m_rows.clear();
    }
    m_start = start;
    m_stop = stop;
    if (m_rows.empty()) {
        m_frequencies.clear();
        m_frequencies.reserve(sweep.amplitudes.size());
        for (int i = 0; i < sweep.size(); ++i) {
            m_frequencies.push_back(sweep.axis.frequencyAt(i));
        }
    }
    const auto unit = amplitudeUnitKey(sweep.unit);
    m_unit = QString::fromUtf8(unit.data(), static_cast<qsizetype>(unit.size()));
    m_rows.push_front(Row{.levels = sweep.amplitudes, .atMs = m_clock.elapsed()});
    while (static_cast<int>(m_rows.size()) > MaximumRows) {
        m_rows.pop_back();
    }
    rebuildImage();
    update();
}

QColor WaterfallView::colourFor(double level) const
{
    // Dark blue for the quietest, through cyan, green and yellow, to red.
    static constexpr std::array<std::array<int, 3>, 5> Stops{{{{0x0B, 0x16, 0x5B}},
                                                              {{0x1F, 0x8F, 0xC9}},
                                                              {{0x3C, 0xC0, 0x6A}},
                                                              {{0xF1, 0xD2, 0x2E}},
                                                              {{0xD6, 0x2D, 0x20}}}};
    const double span = std::max(m_high - m_low, 1e-9);
    const double t =
        std::clamp((level - m_low) / span, 0.0, 1.0) * static_cast<double>(Stops.size() - 1);
    const auto index = std::min(static_cast<std::size_t>(t), Stops.size() - 2);
    const double f = t - static_cast<double>(index);
    const auto mix = [f](int a, int b) { return static_cast<int>(std::lround(a + (b - a) * f)); };
    const auto& a = Stops[index];
    const auto& b = Stops[index + 1];
    return QColor{mix(a[0], b[0]), mix(a[1], b[1]), mix(a[2], b[2])};
}

void WaterfallView::rebuildImage()
{
    if (m_rows.empty()) {
        m_image = QImage{};
        return;
    }
    // The colour scale follows what was measured, so a quiet bench still
    // shows its structure.
    m_low = m_rows.front().levels.front();
    m_high = m_low;
    for (const auto& row : m_rows) {
        for (const double level : row.levels) {
            if (std::isfinite(level)) {
                m_low = std::min(m_low, level);
                m_high = std::max(m_high, level);
            }
        }
    }
    const int width = static_cast<int>(m_rows.front().levels.size());
    const int height = static_cast<int>(m_rows.size());
    m_image = QImage{width, height, QImage::Format_RGB32};
    for (int y = 0; y < height; ++y) {
        auto* line = reinterpret_cast<QRgb*>(m_image.scanLine(y));
        const auto& levels = m_rows[static_cast<std::size_t>(y)].levels;
        for (int x = 0; x < width; ++x) {
            line[x] = colourFor(levels[static_cast<std::size_t>(x)]).rgb();
        }
    }
}

QRectF WaterfallView::imageArea() const
{
    return QRectF{Margin,
                  Margin,
                  std::max(1.0, width() - 2 * Margin - ScaleWidth),
                  std::max(1.0, height() - 2 * Margin - AxisHeight)};
}

void WaterfallView::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter{this};
    painter.fillRect(rect(), palette().color(QPalette::Base));
    const QRectF area = imageArea();
    painter.setPen(palette().color(QPalette::Text));
    if (m_image.isNull()) {
        painter.drawText(area,
                         Qt::AlignCenter | Qt::TextWordWrap,
                         tr("Start Live (F7): each sweep becomes a row here, the newest at the "
                            "top, to catch emissions that come and go."));
        return;
    }
    // Each sweep a band of the same height, the newest at the top; a few
    // sweeps fill the area, many shrink to a pixel each.
    const double rowHeight = std::min(8.0, area.height() / m_image.height());
    const QRectF target{area.left(), area.top(), area.width(), rowHeight * m_image.height()};
    painter.drawImage(target, m_image);
    painter.drawRect(area);

    // The frequency axis: start, middle and stop.
    const double baseline = area.bottom() + AxisHeight - 4.0;
    painter.drawText(QPointF{area.left(), baseline}, tr("%1 MHz").arg(megahertz(m_start)));
    const auto stopText = tr("%1 MHz").arg(megahertz(m_stop));
    painter.drawText(QPointF{area.right() - fontMetrics().horizontalAdvance(stopText), baseline},
                     stopText);
    const auto middle = m_frequencies.empty() ? m_start : m_frequencies[m_frequencies.size() / 2];
    const auto middleText = tr("%1 MHz").arg(megahertz(middle));
    painter.drawText(
        QPointF{area.center().x() - fontMetrics().horizontalAdvance(middleText) / 2.0, baseline},
        middleText);

    // The colour scale, loudest at the top.
    const QRectF scale{area.right() + 8.0, area.top(), 10.0, area.height()};
    for (int y = 0; y < static_cast<int>(scale.height()); ++y) {
        const double level = m_high - (m_high - m_low) * y / std::max(1.0, scale.height() - 1);
        painter.fillRect(QRectF{scale.left(), scale.top() + y, scale.width(), 1.0},
                         colourFor(level));
    }
    painter.drawRect(scale);
    painter.drawText(QPointF{scale.right() + 3.0, scale.top() + fontMetrics().ascent()},
                     QString::number(m_high, 'f', 0));
    painter.drawText(QPointF{scale.right() + 3.0, scale.bottom()}, QString::number(m_low, 'f', 0));
}

void WaterfallView::mouseMoveEvent(QMouseEvent* event)
{
    const QRectF area = imageArea();
    if (m_image.isNull() || !area.contains(event->position())) {
        QToolTip::hideText();
        return;
    }
    const double rowHeight = std::min(8.0, area.height() / m_image.height());
    const int row = static_cast<int>((event->position().y() - area.top()) / rowHeight);
    if (row < 0 || row >= static_cast<int>(m_rows.size())) {
        QToolTip::hideText();
        return;
    }
    const auto& levels = m_rows[static_cast<std::size_t>(row)].levels;
    const auto column =
        std::clamp(static_cast<int>((event->position().x() - area.left()) / area.width() *
                                    static_cast<double>(levels.size())),
                   0,
                   static_cast<int>(levels.size()) - 1);
    const auto frequency = static_cast<std::size_t>(column) < m_frequencies.size()
                               ? m_frequencies[static_cast<std::size_t>(column)]
                               : m_start;
    const double ago =
        static_cast<double>(m_clock.elapsed() - m_rows[static_cast<std::size_t>(row)].atMs) /
        1000.0;
    QToolTip::showText(event->globalPosition().toPoint(),
                       tr("%1 MHz, %2 %3, %4 s ago")
                           .arg(megahertz(frequency))
                           .arg(levels[static_cast<std::size_t>(column)], 0, 'f', 1)
                           .arg(m_unit)
                           .arg(ago, 0, 'f', 1),
                       this);
}

} // namespace peakemi::ui
