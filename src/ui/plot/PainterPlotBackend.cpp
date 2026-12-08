#include <peakemi/core/CisprBands.h>
#include <peakemi/core/RadioBands.h>
#include <peakemi/ui/PainterPlotBackend.h>

#include <QColorDialog>
#include <QContextMenuEvent>
#include <QFontMetricsF>
#include <QIcon>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStringList>
#include <QSvgGenerator>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <numeric>

namespace peakemi::ui {
namespace {

constexpr double LeftMargin = 62.0;
constexpr double RightMargin = 16.0;
/// Room above the display for the amplitude unit.
constexpr double TopMargin = 18.0;
/// Room below it for the frequency labels and the start/span/stop line.
constexpr double BottomMargin = 58.0;
/// The settings bar along the top, drawn when there are settings to show.
constexpr double Padding = 8.0;
constexpr double BarHeight = 24.0;
/// A zoom box narrower or lower than this is taken as a click.
constexpr double MinimumZoomBoxPixels = 6.0;
/// Pixels kept clear above the highest point: the verdict box and the label
/// over a flagged peak.
constexpr double MinimumTopRoom = 60.0;
constexpr double PeakLabelRoom = 36.0;
/// Share of the display above the highest point, however short the legend
/// and however tall the legend.
constexpr double DefaultTopFraction = 0.27;
constexpr double MaximumTopFraction = 0.5;
constexpr double MinimumSpanHz = 1000.0;

/// @p colour at @p alpha, for the boxes drawn over the trace.
[[nodiscard]] QColor translucent(QColor colour, int alpha)
{
    colour.setAlpha(alpha);
    return colour;
}

[[nodiscard]] QString formatFrequency(double hertz)
{
    if (hertz >= 1e9) {
        return QStringLiteral("%1 GHz").arg(hertz / 1e9, 0, 'g', 4);
    }
    if (hertz >= 1e6) {
        return QStringLiteral("%1 MHz").arg(hertz / 1e6, 0, 'g', 4);
    }
    if (hertz >= 1e3) {
        return QStringLiteral("%1 kHz").arg(hertz / 1e3, 0, 'g', 4);
    }
    return QStringLiteral("%1 Hz").arg(hertz, 0, 'g', 4);
}

/// "Nice" tick step: 1, 2, 5 times a power of ten.
[[nodiscard]] double niceStep(double range, int targetTicks)
{
    if (range <= 0.0 || targetTicks <= 0) {
        return 1.0;
    }
    const double rough = range / targetTicks;
    const double magnitude = std::pow(10.0, std::floor(std::log10(rough)));
    const double normalised = rough / magnitude;
    if (normalised <= 1.5) {
        return magnitude;
    }
    if (normalised <= 3.0) {
        return 2.0 * magnitude;
    }
    if (normalised <= 7.0) {
        return 5.0 * magnitude;
    }
    return 10.0 * magnitude;
}

/// The level of @p series at the point nearest @p frequency.
[[nodiscard]] double amplitudeOn(const PlotSeries& series, double frequency)
{
    const auto& points = series.points;
    if (points.isEmpty()) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const auto found = std::lower_bound(
        points.begin(), points.end(), frequency, [](const QPointF& point, double value) {
            return point.x() < value;
        });
    if (found == points.end()) {
        return points.back().y();
    }
    if (found == points.begin()) {
        return found->y();
    }
    const auto before = std::prev(found);
    return frequency - before->x() < found->x() - frequency ? before->y() : found->y();
}

[[nodiscard]] bool isLimit(const PlotSeries& series)
{
    return series.role == PlotRole::Limit || series.role == PlotRole::LimitAverage;
}

} // namespace

PainterPlotBackend::PainterPlotBackend(QWidget* parent) : QWidget{parent}
{
    setMinimumSize(320, 220);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAutoFillBackground(true);
    setObjectName(QStringLiteral("spectrumPlot"));
    setAccessibleName(tr("Spectrum plot"));
}

PainterPlotBackend::~PainterPlotBackend() = default;

void PainterPlotBackend::setSeries(const PlotSeries& series)
{
    const auto existing =
        std::find_if(m_series.begin(), m_series.end(), [&](const PlotSeries& stored) {
            return stored.id == series.id;
        });
    if (existing != m_series.end()) {
        *existing = series;
    } else {
        m_series.push_back(series);
    }
    update();
}

void PainterPlotBackend::removeSeries(const QString& id)
{
    std::erase_if(m_series, [&](const PlotSeries& series) { return series.id == id; });
    update();
}

void PainterPlotBackend::clearSeries()
{
    m_series.clear();
    m_markers.clear();
    update();
}

void PainterPlotBackend::setSeriesVisible(const QString& id, bool visible)
{
    for (auto& series : m_series) {
        if (series.id == id) {
            series.visible = visible;
        }
    }
    update();
}

void PainterPlotBackend::setFrequencyRange(FrequencyRange range)
{
    m_frequencyStart = static_cast<double>(range.start.value());
    m_frequencyStop = static_cast<double>(range.stop.value());
    if (m_frequencyStop <= m_frequencyStart) {
        m_frequencyStop = m_frequencyStart + MinimumSpanHz;
    }
    emit viewChanged();
    update();
}

void PainterPlotBackend::setAmplitudeRange(double minimum, double maximum)
{
    if (maximum <= minimum) {
        maximum = minimum + 1.0;
    }
    m_amplitudeMinimum = minimum;
    m_amplitudeMaximum = maximum;
    emit viewChanged();
    update();
}

void PainterPlotBackend::setLogarithmicFrequency(bool logarithmic)
{
    m_logarithmic = logarithmic;
    if (m_logarithmic && m_frequencyStart <= 0.0) {
        m_frequencyStart = std::max(1.0, m_frequencyStop / 1e6);
    }
    update();
}

void PainterPlotBackend::setAmplitudeLabel(const QString& label)
{
    m_amplitudeLabel = label;
    update();
}

void PainterPlotBackend::autoScale()
{
    double minimumFrequency = std::numeric_limits<double>::max();
    double maximumFrequency = std::numeric_limits<double>::lowest();
    double minimumAmplitude = std::numeric_limits<double>::max();
    double maximumAmplitude = std::numeric_limits<double>::lowest();
    bool any = false;

    for (const auto* entry : allSeries(true)) {
        const auto& series = *entry;
        if (!series.visible) {
            continue;
        }
        for (const auto& point : series.points) {
            if (!std::isfinite(point.x()) || !std::isfinite(point.y())) {
                continue;
            }
            any = true;
            minimumFrequency = std::min(minimumFrequency, point.x());
            maximumFrequency = std::max(maximumFrequency, point.x());
            minimumAmplitude = std::min(minimumAmplitude, point.y());
            maximumAmplitude = std::max(maximumAmplitude, point.y());
        }
    }
    if (!any) {
        return;
    }

    // More room above than below: the verdict, the legend and the peak labels
    // sit at the top of the display and should not cover the highest peaks.
    // A legend with references in it grows down, so the room grows with it.
    const double range = maximumAmplitude - minimumAmplitude;
    m_frequencyStart = minimumFrequency;
    m_frequencyStop = std::max(maximumFrequency, minimumFrequency + MinimumSpanHz);
    const double below = std::max(2.0, range * 0.1);
    m_amplitudeMinimum = minimumAmplitude - below;
    const double plotHeight = layoutFor(size()).plotArea.height();
    const double reserved =
        std::max(legendHeight(QFontMetricsF{font()}) + 8.0, MinimumTopRoom) + PeakLabelRoom;
    const double topFraction =
        std::clamp(reserved / std::max(plotHeight, 1.0), DefaultTopFraction, MaximumTopFraction);
    m_amplitudeMaximum = std::max(maximumAmplitude + 6.0,
                                  m_amplitudeMinimum + (range + below) / (1.0 - topFraction));
    emit viewChanged();
    update();
}

void PainterPlotBackend::setMarkers(const QVector<PlotMarker>& markers)
{
    m_markers = markers;
    update();
}

void PainterPlotBackend::setSettingsSummary(const QStringList& items)
{
    m_settings = items;
    update();
}

void PainterPlotBackend::setVerdict(const PlotVerdict& verdict)
{
    m_verdict = verdict;
    update();
}

void PainterPlotBackend::setOverlaySeries(const QVector<PlotSeries>& overlays)
{
    m_overlays = overlays;
    update();
}

std::vector<const PlotSeries*> PainterPlotBackend::allSeries(bool overlaysFirst) const
{
    std::vector<const PlotSeries*> all;
    all.reserve(m_series.size() + static_cast<std::size_t>(m_overlays.size()));
    const auto addOverlays = [&all, this] {
        for (const auto& series : m_overlays) {
            all.push_back(&series);
        }
    };
    if (overlaysFirst) {
        addOverlays();
    }
    for (const auto& series : m_series) {
        all.push_back(&series);
    }
    if (!overlaysFirst) {
        addOverlays();
    }
    return all;
}

const PlotSeries* PainterPlotBackend::measurement() const
{
    const PlotSeries* firstLine = nullptr;
    for (const auto& series : m_series) {
        if (!series.visible || series.points.isEmpty()) {
            continue;
        }
        if (series.role == PlotRole::Trace) {
            return &series;
        }
        const bool limit = series.role == PlotRole::Limit || series.role == PlotRole::LimitAverage;
        if (firstLine == nullptr && series.style == PlotStyle::Line && !limit) {
            firstLine = &series;
        }
    }
    return firstLine;
}

double PainterPlotBackend::measuredAmplitudeAt(double frequency) const
{
    const auto* series = measurement();
    return series == nullptr ? std::numeric_limits<double>::quiet_NaN()
                             : amplitudeOn(*series, frequency);
}

const PlotSeries* PainterPlotBackend::traceNamed(const QString& trace) const
{
    if (trace.isEmpty()) {
        return measurement();
    }
    for (const auto* series : allSeries(false)) {
        if (series->visible && !series->points.isEmpty() && !isLimit(*series) &&
            series->label == trace)
        {
            return series;
        }
    }
    return nullptr;
}

QStringList PainterPlotBackend::markerTraces() const
{
    QStringList names;
    const auto* measured = measurement();
    for (const auto* series : allSeries(false)) {
        if (series == measured || isLimit(*series) || !series->visible ||
            series->points.isEmpty() || series->style == PlotStyle::Points ||
            series->label.isEmpty() || names.contains(series->label))
        {
            continue;
        }
        names.append(series->label);
    }
    return names;
}

QVector<PainterPlotBackend::TraceChoice> PainterPlotBackend::traceChoices() const
{
    QVector<TraceChoice> choices;
    if (const auto* measured = measurement(); measured != nullptr) {
        choices.append(
            TraceChoice{.name = {},
                        .label = measured->label.isEmpty() ? tr("Measurement") : measured->label,
                        .colour = colourFor(measured->role, measured->colour)});
    }
    for (const auto& name : markerTraces()) {
        const auto* series = traceNamed(name);
        choices.append(TraceChoice{
            .name = name,
            .label = name,
            .colour = series == nullptr ? QColor{} : colourFor(series->role, series->colour)});
    }
    return choices;
}

void PainterPlotBackend::setMarkerTrace(const QString& trace)
{
    if (m_markerTrace == trace) {
        return;
    }
    m_markerTrace = trace;
    update();
    emit markerTraceChanged();
}

QString PainterPlotBackend::markerTrace() const
{
    if (!m_markerTrace.isEmpty() && traceNamed(m_markerTrace) != nullptr) {
        return m_markerTrace;
    }
    if (measurement() != nullptr) {
        return {};
    }
    return markerTraces().value(0);
}

std::optional<QString> PainterPlotBackend::traceNear(const Layout& layout, QPointF position) const
{
    constexpr double ClosePixels = 10.0;
    const double frequency = fromX(layout, position.x());
    std::optional<QString> nearest;
    double distance = ClosePixels;
    const auto consider = [&](const PlotSeries* series, const QString& name) {
        if (series == nullptr) {
            return;
        }
        const double level = amplitudeOn(*series, frequency);
        if (!std::isfinite(level)) {
            return;
        }
        const double away = std::abs(toY(layout, level) - position.y());
        if (away < distance) {
            distance = away;
            nearest = name;
        }
    };
    // The measurement first: a reference has to be closer to win.
    consider(measurement(), QString{});
    for (const auto& name : markerTraces()) {
        consider(traceNamed(name), name);
    }
    return nearest;
}

double PainterPlotBackend::userMarkerLevel(const UserMarker& marker) const
{
    const auto* series = traceNamed(marker.trace);
    return series == nullptr ? std::numeric_limits<double>::quiet_NaN()
                             : amplitudeOn(*series, marker.frequency);
}

double PainterPlotBackend::peakNear(const Layout& layout,
                                    double x,
                                    double pixels,
                                    const QString& trace) const
{
    const double centre = fromX(layout, x);
    const auto* series = traceNamed(trace);
    if (series == nullptr) {
        return centre;
    }
    const double low = fromX(layout, x - pixels);
    const double high = fromX(layout, x + pixels);
    double best = centre;
    double level = std::numeric_limits<double>::lowest();
    for (const auto& point : series->points) {
        if (point.x() >= low && point.x() <= high && std::isfinite(point.y()) && point.y() > level)
        {
            level = point.y();
            best = point.x();
        }
    }
    return best;
}

void PainterPlotBackend::placeUserMarker(int number,
                                         double frequency,
                                         const std::optional<QString>& trace)
{
    // A marker that moves keeps its colour, and its trace unless given one;
    // a new one goes on the marker trace.
    QColor colour;
    QString on = markerTrace();
    for (const auto& marker : m_userMarkers) {
        if (marker.number == number) {
            colour = marker.colour;
            on = marker.trace;
        }
    }
    m_userMarkers.removeIf([number](const UserMarker& marker) { return marker.number == number; });
    m_userMarkers.append(UserMarker{
        .number = number, .frequency = frequency, .colour = colour, .trace = trace.value_or(on)});
    std::sort(m_userMarkers.begin(), m_userMarkers.end(), [](const auto& a, const auto& b) {
        return a.number < b.number;
    });
    update();
    emit userMarkersChanged();
}

int PainterPlotBackend::addUserMarker(double frequency, const std::optional<QString>& trace)
{
    for (int number = 1; number <= MaximumUserMarkers; ++number) {
        const bool used =
            std::any_of(m_userMarkers.begin(), m_userMarkers.end(), [number](const auto& marker) {
                return marker.number == number;
            });
        if (!used) {
            placeUserMarker(number, frequency, trace);
            return number;
        }
    }
    return 0;
}

void PainterPlotBackend::removeUserMarker(int number)
{
    if (m_userMarkers.removeIf([number](const auto& marker) { return marker.number == number; }) >
        0)
    {
        update();
        emit userMarkersChanged();
    }
}

void PainterPlotBackend::setUserMarkers(const QVector<UserMarker>& markers)
{
    m_userMarkers = markers;
    std::sort(m_userMarkers.begin(), m_userMarkers.end(), [](const auto& a, const auto& b) {
        return a.number < b.number;
    });
    update();
}

void PainterPlotBackend::setUserMarkerColour(int number, const QColor& colour)
{
    for (auto& marker : m_userMarkers) {
        if (marker.number == number) {
            marker.colour = colour;
            update();
            emit userMarkersChanged();
            return;
        }
    }
}

void PainterPlotBackend::setUserMarkerTrace(int number, const QString& trace)
{
    for (auto& marker : m_userMarkers) {
        if (marker.number == number && marker.trace != trace) {
            marker.trace = trace;
            update();
            emit userMarkersChanged();
            return;
        }
    }
}

QColor PainterPlotBackend::userMarkerColour(int number) const
{
    for (const auto& marker : m_userMarkers) {
        if (marker.number == number && marker.colour.isValid()) {
            return marker.colour;
        }
    }
    return colours().marker;
}

int PainterPlotBackend::userMarkerAt(const Layout& layout, QPointF position) const
{
    constexpr double GrabPixels = 10.0;
    for (const auto& marker : m_userMarkers) {
        const double level = userMarkerLevel(marker);
        if (!std::isfinite(level)) {
            continue;
        }
        const QPointF drawn{toX(layout, marker.frequency), toY(layout, level)};
        if (QLineF{drawn, position}.length() < GrabPixels) {
            return marker.number;
        }
    }
    return 0;
}

QVector<QPointF> PainterPlotBackend::peaksInView(const QString& trace) const
{
    QVector<QPointF> peaks;
    const auto* series = traceNamed(trace);
    if (series == nullptr) {
        return peaks;
    }
    QVector<QPointF> points;
    for (const auto& point : series->points) {
        if (point.x() >= m_frequencyStart && point.x() <= m_frequencyStop &&
            std::isfinite(point.y()))
        {
            points.append(point);
        }
    }
    // A local maximum is a peak when it stands MinimumProminence dB above the
    // lowest point between it and the next higher point on either side.
    constexpr double MinimumProminence = 3.0;
    const auto count = static_cast<int>(points.size());
    for (int i = 0; i < count; ++i) {
        const double level = points[i].y();
        if ((i > 0 && points[i - 1].y() > level) || (i + 1 < count && points[i + 1].y() >= level)) {
            continue;
        }
        double leftLow = level;
        for (int j = i - 1; j >= 0 && points[j].y() <= level; --j) {
            leftLow = std::min(leftLow, points[j].y());
        }
        double rightLow = level;
        for (int j = i + 1; j < count && points[j].y() <= level; ++j) {
            rightLow = std::min(rightLow, points[j].y());
        }
        if (level - std::max(leftLow, rightLow) >= MinimumProminence) {
            peaks.append(points[i]);
        }
    }
    return peaks;
}

void PainterPlotBackend::peakSearch(int number)
{
    // On the trace the marker reads, the marker trace for a new one.
    QString trace = markerTrace();
    for (const auto& marker : m_userMarkers) {
        if (marker.number == number) {
            trace = marker.trace;
        }
    }
    const auto peaks = peaksInView(trace);
    if (peaks.isEmpty()) {
        return;
    }
    const auto highest =
        std::max_element(peaks.begin(), peaks.end(), [](const QPointF& a, const QPointF& b) {
            return a.y() < b.y();
        });
    placeUserMarker(number, highest->x());
}

void PainterPlotBackend::nextPeak(PeakStep step, int number)
{
    const auto current =
        std::find_if(m_userMarkers.begin(),
                     m_userMarkers.end(),
                     [number](const UserMarker& marker) { return marker.number == number; });
    if (current == m_userMarkers.end()) {
        peakSearch(number);
        return;
    }
    const double frequency = current->frequency;
    const double level = userMarkerLevel(*current);
    const auto peaks = peaksInView(current->trace);
    std::optional<QPointF> chosen;
    for (const auto& peak : peaks) {
        switch (step) {
            case PeakStep::Lower:
                // The highest of the peaks below this one.
                if (peak.y() < level && (!chosen || peak.y() > chosen->y())) {
                    chosen = peak;
                }
                break;
            case PeakStep::Left:
                if (peak.x() < frequency && (!chosen || peak.x() > chosen->x())) {
                    chosen = peak;
                }
                break;
            case PeakStep::Right:
                if (peak.x() > frequency && (!chosen || peak.x() < chosen->x())) {
                    chosen = peak;
                }
                break;
        }
    }
    if (chosen) {
        placeUserMarker(number, chosen->x());
    }
}

void PainterPlotBackend::setHarmonics(std::optional<double> fundamental)
{
    m_harmonics = fundamental && *fundamental > 0.0 ? fundamental : std::nullopt;
    update();
}

QVector<PainterPlotBackend::Harmonic> PainterPlotBackend::harmonics() const
{
    QVector<Harmonic> result;
    if (!m_harmonics) {
        return result;
    }
    // Up to the end of the view, and no more than an analyzer would list.
    constexpr int MaximumHarmonics = 40;
    const double stop = std::max(m_frequencyStop, *m_harmonics);
    for (int n = 2; n <= MaximumHarmonics && n * *m_harmonics <= stop; ++n) {
        const double frequency = n * *m_harmonics;
        result.append(
            Harmonic{.number = n, .frequency = frequency, .level = measuredAmplitudeAt(frequency)});
    }
    return result;
}

void PainterPlotBackend::drawHarmonics(QPainter& painter, const Layout& layout) const
{
    if (!m_harmonics) {
        return;
    }
    const auto display = colours();
    const QFontMetricsF metrics{painter.font()};
    QPen pen{translucent(display.marker, 170), 1.0, Qt::DashLine};
    const auto draw = [&](double frequency, const QString& label) {
        const double x = toX(layout, frequency);
        if (x < layout.plotArea.left() || x > layout.plotArea.right()) {
            return;
        }
        painter.setPen(pen);
        painter.drawLine(QPointF{x, layout.plotArea.top()}, QPointF{x, layout.plotArea.bottom()});
        painter.setPen(display.marker);
        painter.drawText(QPointF{x + 3.0, layout.plotArea.top() + metrics.ascent() + 2.0}, label);
    };
    draw(*m_harmonics, QStringLiteral("f"));
    for (const auto& harmonic : harmonics()) {
        draw(harmonic.frequency, QString::number(harmonic.number));
    }
}

QPointF PainterPlotBackend::pixelFor(double frequency, double amplitude) const
{
    const Layout layout = layoutFor(size());
    return QPointF{toX(layout, frequency), toY(layout, amplitude)};
}

void PainterPlotBackend::setLabels(const QVector<PlotLabel>& labels)
{
    m_labels = labels;
    update();
}

QRectF PainterPlotBackend::labelRect(const Layout& layout, int index) const
{
    const auto& label = m_labels[index];
    const QFontMetricsF metrics{font()};
    const QPointF anchor{toX(layout, label.position.x()), toY(layout, label.position.y())};
    const QSizeF size{metrics.horizontalAdvance(label.text) + 10.0, metrics.height() + 6.0};
    // Above and to the right of its point, as a note is pinned on a chart.
    return QRectF{anchor + QPointF{4.0, -size.height() - 4.0}, size};
}

int PainterPlotBackend::labelAt(const Layout& layout, QPointF position) const
{
    for (int i = static_cast<int>(m_labels.size()) - 1; i >= 0; --i) {
        if (labelRect(layout, i).adjusted(-3.0, -3.0, 3.0, 3.0).contains(position)) {
            return i;
        }
    }
    return -1;
}

void PainterPlotBackend::setReferenceLines(const QVector<PlotReferenceLine>& lines)
{
    m_referenceLines = lines;
    m_draggedLine = -1;
    update();
}

int PainterPlotBackend::referenceLineAt(const Layout& layout, QPointF position) const
{
    constexpr double Reach = 5.0;
    if (!layout.plotArea.adjusted(-Reach, -Reach, Reach, Reach).contains(position)) {
        return -1;
    }
    for (int i = static_cast<int>(m_referenceLines.size()) - 1; i >= 0; --i) {
        const auto& line = m_referenceLines[i];
        const double distance = line.vertical ? std::abs(toX(layout, line.value) - position.x())
                                              : std::abs(toY(layout, line.value) - position.y());
        if (distance <= Reach) {
            return i;
        }
    }
    return -1;
}

void PainterPlotBackend::drawReferenceLines(QPainter& painter, const Layout& layout) const
{
    if (m_referenceLines.isEmpty()) {
        return;
    }
    const auto display = colours();
    const QFontMetricsF metrics{painter.font()};
    painter.save();
    painter.setClipRect(layout.plotArea);
    for (const auto& line : m_referenceLines) {
        painter.setPen(QPen{display.marker, 1.2, Qt::DashDotLine});
        QString text = line.name;
        if (line.vertical) {
            const double x = toX(layout, line.value);
            painter.drawLine(QPointF{x, layout.plotArea.top()},
                             QPointF{x, layout.plotArea.bottom()});
            if (text.isEmpty()) {
                text = tr("%1 MHz").arg(line.value / 1e6, 0, 'f', 3);
            }
            painter.setPen(display.marker);
            painter.drawText(QPointF{x + 4.0, layout.plotArea.bottom() - 6.0}, text);
        } else {
            const double y = toY(layout, line.value);
            painter.drawLine(QPointF{layout.plotArea.left(), y},
                             QPointF{layout.plotArea.right(), y});
            const QString level = QString::number(line.value, 'f', 1);
            text = text.isEmpty() ? level : tr("%1 (%2)").arg(text, level);
            painter.setPen(display.marker);
            painter.drawText(
                QPointF{layout.plotArea.right() - metrics.horizontalAdvance(text) - 6.0, y - 4.0},
                text);
        }
    }
    painter.restore();
}

void PainterPlotBackend::drawLabels(QPainter& painter, const Layout& layout) const
{
    if (m_labels.isEmpty()) {
        return;
    }
    const auto display = colours();
    painter.save();
    painter.setClipRect(layout.plotArea);
    for (int i = 0; i < static_cast<int>(m_labels.size()); ++i) {
        const auto& label = m_labels[i];
        const QPointF anchor{toX(layout, label.position.x()), toY(layout, label.position.y())};
        const QRectF box = labelRect(layout, i);
        painter.setPen(QPen{display.text, 1.0});
        painter.drawLine(anchor, box.bottomLeft());
        painter.setBrush(translucent(display.background, 225));
        painter.drawRoundedRect(box, 3.0, 3.0);
        painter.drawText(box, Qt::AlignCenter, label.text);
    }
    painter.restore();
}

void PainterPlotBackend::clearUserMarkers()
{
    if (m_userMarkers.isEmpty()) {
        return;
    }
    m_userMarkers.clear();
    update();
    emit userMarkersChanged();
}

void PainterPlotBackend::setDisplayScheme(std::optional<Scheme> scheme)
{
    m_scheme = scheme;
    update();
}

QColor PainterPlotBackend::outcomeColour(PlotOutcome outcome) const
{
    const auto display = colours();
    switch (outcome) {
        case PlotOutcome::Pass:
            return display.verified;
        case PlotOutcome::Marginal:
            return display.markerMarginal;
        case PlotOutcome::Fail:
            return display.markerFail;
        case PlotOutcome::None:
            break;
    }
    return display.text;
}

DisplayColours PainterPlotBackend::colours() const
{
    return themeFor(m_scheme.value_or(currentScheme())).display;
}

QColor PainterPlotBackend::colourFor(PlotRole role, const QColor& fallback) const
{
    const auto display = colours();
    switch (role) {
        case PlotRole::Trace:
            return display.trace;
        case PlotRole::Limit:
            return display.limit;
        case PlotRole::Verified:
            return display.verified;
        case PlotRole::Marker:
            return display.marker;
        case PlotRole::MarkerFail:
            return display.markerFail;
        case PlotRole::MarkerMarginal:
            return display.markerMarginal;
        case PlotRole::LimitAverage:
            return display.limitAverage;
        case PlotRole::Custom:
            break;
    }
    return fallback;
}

PainterPlotBackend::Layout PainterPlotBackend::layoutFor(QSize size) const
{
    const int bars = (m_settings.isEmpty() ? 0 : 1) + (m_userMarkers.isEmpty() ? 0 : 1);
    const double top = TopMargin + (bars == 0 ? 0.0 : Padding + bars * (BarHeight + 4.0));
    Layout layout;
    layout.plotArea = QRectF{LeftMargin,
                             top,
                             std::max(10.0, size.width() - LeftMargin - RightMargin),
                             std::max(10.0, size.height() - top - BottomMargin)};
    layout.frequencyStart = m_frequencyStart;
    layout.frequencyStop = m_frequencyStop;
    layout.amplitudeMinimum = m_amplitudeMinimum;
    layout.amplitudeMaximum = m_amplitudeMaximum;
    return layout;
}

double PainterPlotBackend::toX(const Layout& layout, double frequency) const
{
    const double left = layout.plotArea.left();
    const double width = layout.plotArea.width();
    if (m_logarithmic && layout.frequencyStart > 0.0 && frequency > 0.0) {
        const double start = std::log10(layout.frequencyStart);
        const double stop = std::log10(layout.frequencyStop);
        if (stop <= start) {
            return left;
        }
        return left + width * (std::log10(frequency) - start) / (stop - start);
    }
    const double span = layout.frequencyStop - layout.frequencyStart;
    if (span <= 0.0) {
        return left;
    }
    return left + width * (frequency - layout.frequencyStart) / span;
}

double PainterPlotBackend::toY(const Layout& layout, double amplitude) const
{
    const double span = layout.amplitudeMaximum - layout.amplitudeMinimum;
    if (span <= 0.0) {
        return layout.plotArea.bottom();
    }
    const double fraction = (amplitude - layout.amplitudeMinimum) / span;
    return layout.plotArea.bottom() - layout.plotArea.height() * fraction;
}

double PainterPlotBackend::fromX(const Layout& layout, double x) const
{
    const double fraction = (x - layout.plotArea.left()) / layout.plotArea.width();
    if (m_logarithmic && layout.frequencyStart > 0.0) {
        const double start = std::log10(layout.frequencyStart);
        const double stop = std::log10(layout.frequencyStop);
        return std::pow(10.0, start + fraction * (stop - start));
    }
    return layout.frequencyStart + fraction * (layout.frequencyStop - layout.frequencyStart);
}

double PainterPlotBackend::fromY(const Layout& layout, double y) const
{
    const double fraction = (layout.plotArea.bottom() - y) / layout.plotArea.height();
    return layout.amplitudeMinimum + fraction * (layout.amplitudeMaximum - layout.amplitudeMinimum);
}

void PainterPlotBackend::drawSettingsBar(QPainter& painter, QSize size) const
{
    if (m_settings.isEmpty()) {
        return;
    }
    drawBar(painter,
            QRectF{Padding, Padding, size.width() - 2.0 * Padding, BarHeight},
            m_settings,
            colours().mutedText);
}

void PainterPlotBackend::drawBar(QPainter& painter,
                                 const QRectF& bar,
                                 const QStringList& items,
                                 const QColor& keyColour) const
{
    const auto display = colours();
    painter.setPen(Qt::NoPen);
    painter.setBrush(display.barBackground);
    painter.drawRoundedRect(bar, 4.0, 4.0);
    painter.setBrush(Qt::NoBrush);

    QFont valueFont = painter.font();
    valueFont.setBold(true);
    const QFontMetricsF keyMetrics{painter.font()};
    const QFontMetricsF valueMetrics{valueFont};
    const double baseline =
        bar.top() + (bar.height() + keyMetrics.ascent() - keyMetrics.descent()) / 2.0;

    // "RBW 120 kHz": the key muted, the value emphasised, as an analyzer
    // labels the settings above its display.
    double x = bar.left() + 10.0;
    for (int i = 0; i < items.size(); ++i) {
        const QString& item = items[i];
        const auto space = item.indexOf(QLatin1Char(' '));
        const QString key = space < 0 ? QString{} : item.left(space);
        const QString value = space < 0 ? item : item.mid(space + 1);
        const double width = (key.isEmpty() ? 0.0 : keyMetrics.horizontalAdvance(key) + 5.0) +
                             valueMetrics.horizontalAdvance(value);
        if (x + width > bar.right() - 6.0) {
            break;
        }
        if (i > 0) {
            painter.setPen(QPen{display.frame, 1.0});
            painter.drawLine(QPointF{x - 9.0, bar.top() + 6.0},
                             QPointF{x - 9.0, bar.bottom() - 6.0});
        }
        if (!key.isEmpty()) {
            painter.setPen(keyColour);
            painter.drawText(QPointF{x, baseline}, key);
            x += keyMetrics.horizontalAdvance(key) + 5.0;
        }
        painter.save();
        painter.setFont(valueFont);
        painter.setPen(display.barText);
        painter.drawText(QPointF{x, baseline}, value);
        painter.restore();
        x += valueMetrics.horizontalAdvance(value) + 18.0;
    }
}

void PainterPlotBackend::drawFooter(QPainter& painter, const Layout& layout) const
{
    const auto display = colours();
    const QFontMetricsF metrics{painter.font()};
    const double y = layout.plotArea.bottom() + 2.0 * metrics.height() + 10.0;
    const auto start = tr("Start %1").arg(formatFrequency(layout.frequencyStart));
    const auto stop = tr("Stop %1").arg(formatFrequency(layout.frequencyStop));
    const auto span =
        tr("Span %1").arg(formatFrequency(layout.frequencyStop - layout.frequencyStart));

    painter.setPen(display.mutedText);
    painter.drawText(QPointF{layout.plotArea.left(), y}, start);
    painter.drawText(
        QPointF{layout.plotArea.center().x() - metrics.horizontalAdvance(span) / 2.0, y}, span);
    painter.drawText(QPointF{layout.plotArea.right() - metrics.horizontalAdvance(stop), y}, stop);
}

void PainterPlotBackend::drawGrid(QPainter& painter, const Layout& layout) const
{
    const auto display = colours();
    const QColor gridColour = display.graticule;
    const QColor textColour = display.text;
    painter.setPen(QPen{display.frame, 1.0});
    painter.drawRect(layout.plotArea);

    const QFontMetricsF metrics{painter.font()};

    // Frequency axis.
    painter.setPen(QPen{gridColour, 1.0, Qt::DotLine});
    if (m_logarithmic && layout.frequencyStart > 0.0) {
        const int firstDecade = static_cast<int>(std::floor(std::log10(layout.frequencyStart)));
        const int lastDecade = static_cast<int>(std::ceil(std::log10(layout.frequencyStop)));
        for (int decade = firstDecade; decade <= lastDecade; ++decade) {
            const double base = std::pow(10.0, decade);
            for (int step = 1; step <= 9; ++step) {
                const double frequency = base * step;
                if (frequency < layout.frequencyStart || frequency > layout.frequencyStop) {
                    continue;
                }
                const double x = toX(layout, frequency);
                painter.setPen(QPen{gridColour, 1.0, step == 1 ? Qt::SolidLine : Qt::DotLine});
                painter.drawLine(QPointF{x, layout.plotArea.top()},
                                 QPointF{x, layout.plotArea.bottom()});
                if (step == 1 || step == 3) {
                    painter.setPen(textColour);
                    const auto label = formatFrequency(frequency);
                    painter.drawText(QPointF{x - metrics.horizontalAdvance(label) / 2.0,
                                             layout.plotArea.bottom() + metrics.height() + 2.0},
                                     label);
                }
            }
        }
    } else {
        const double step = niceStep(layout.frequencyStop - layout.frequencyStart, 8);
        const double first = std::ceil(layout.frequencyStart / step) * step;
        for (double frequency = first; frequency <= layout.frequencyStop; frequency += step) {
            const double x = toX(layout, frequency);
            painter.setPen(QPen{gridColour, 1.0, Qt::DotLine});
            painter.drawLine(QPointF{x, layout.plotArea.top()},
                             QPointF{x, layout.plotArea.bottom()});
            painter.setPen(textColour);
            const auto label = formatFrequency(frequency);
            painter.drawText(QPointF{x - metrics.horizontalAdvance(label) / 2.0,
                                     layout.plotArea.bottom() + metrics.height() + 2.0},
                             label);
        }
    }

    // Amplitude axis.
    const double amplitudeStep = niceStep(layout.amplitudeMaximum - layout.amplitudeMinimum, 8);
    const double firstAmplitude =
        std::ceil(layout.amplitudeMinimum / amplitudeStep) * amplitudeStep;
    for (double amplitude = firstAmplitude; amplitude <= layout.amplitudeMaximum;
         amplitude += amplitudeStep)
    {
        const double y = toY(layout, amplitude);
        painter.setPen(QPen{gridColour, 1.0, Qt::DotLine});
        painter.drawLine(QPointF{layout.plotArea.left(), y}, QPointF{layout.plotArea.right(), y});
        painter.setPen(textColour);
        const auto label = QString::number(amplitude, 'f', 0);
        painter.drawText(QPointF{layout.plotArea.left() - metrics.horizontalAdvance(label) - 6.0,
                                 y + metrics.height() / 3.0},
                         label);
    }

    painter.setPen(display.mutedText);
    painter.drawText(QPointF{6.0, layout.plotArea.top() - 4.0}, m_amplitudeLabel);
}

void PainterPlotBackend::drawSeries(QPainter& painter,
                                    const Layout& layout,
                                    const PlotSeries& series) const
{
    if (!series.visible || series.points.isEmpty()) {
        return;
    }

    const QColor colour = colourFor(series.role, series.colour);
    QPen pen{colour, series.width};
    if (series.style == PlotStyle::Dashed) {
        pen.setStyle(Qt::DashLine);
    }
    painter.setPen(pen);

    const int columns = static_cast<int>(std::lround(layout.plotArea.width()));
    if (columns <= 0) {
        return;
    }

    // The points in view, and one either side so a line runs on to the
    // edge: zoomed in, most of a scan lies outside and only these count.
    const auto& points = series.points;
    qsizetype first = 0;
    qsizetype last = points.size() - 1;
    const auto byFrequency = [](const QPointF& a, const QPointF& b) { return a.x() < b.x(); };
    if (std::is_sorted(points.begin(), points.end(), byFrequency)) {
        const auto begin = std::lower_bound(
            points.begin(), points.end(), QPointF{layout.frequencyStart, 0.0}, byFrequency);
        const auto end = std::upper_bound(
            points.begin(), points.end(), QPointF{layout.frequencyStop, 0.0}, byFrequency);
        first = std::max<qsizetype>(0, (begin - points.begin()) - 1);
        last = std::min<qsizetype>(points.size() - 1, end - points.begin());
    }
    const qsizetype visible = last - first + 1;

    // One vertical min/max bar per pixel column keeps redraw cost proportional
    // to the widget width rather than to the trace length (NFR-PERF-2) -- when
    // there are more points in view than columns to draw them in.
    if (visible > static_cast<qsizetype>(columns) * 2 && series.style != PlotStyle::Points) {
        std::vector<double> minima(static_cast<std::size_t>(columns),
                                   std::numeric_limits<double>::max());
        std::vector<double> maxima(static_cast<std::size_t>(columns),
                                   std::numeric_limits<double>::lowest());
        for (qsizetype i = first; i <= last; ++i) {
            const auto& point = points[i];
            if (!std::isfinite(point.y())) {
                continue;
            }
            const double x = toX(layout, point.x());
            const int column = static_cast<int>(std::lround(x - layout.plotArea.left()));
            if (column < 0 || column >= columns) {
                continue;
            }
            const auto index = static_cast<std::size_t>(column);
            minima[index] = std::min(minima[index], point.y());
            maxima[index] = std::max(maxima[index], point.y());
        }

        QPainterPath path;
        bool open = false;
        for (int column = 0; column < columns; ++column) {
            const auto index = static_cast<std::size_t>(column);
            // A column with no point of its own is bridged, not a break in the
            // trace: the line goes on to the next column that has one.
            if (maxima[index] < minima[index]) {
                continue;
            }
            const double x = layout.plotArea.left() + column;
            const QPointF top{x, toY(layout, maxima[index])};
            const QPointF bottom{x, toY(layout, minima[index])};
            if (!open) {
                path.moveTo(bottom);
                open = true;
            } else {
                path.lineTo(bottom);
            }
            path.lineTo(top);
        }
        painter.setClipRect(layout.plotArea);
        painter.drawPath(path);
        painter.setClipping(false);
        return;
    }

    painter.setClipRect(layout.plotArea);
    if (series.style == PlotStyle::Points) {
        // A ring filled with the display colour, so it reads on top of the
        // trace; coloured per point when each carries its own verdict.
        const bool perPoint = series.pointRoles.size() == series.points.size();
        painter.setBrush(colours().background);
        for (qsizetype i = 0; i < series.points.size(); ++i) {
            const auto& point = series.points[i];
            const QColor pointColour = perPoint ? colourFor(series.pointRoles[i], colour) : colour;
            painter.setPen(QPen{pointColour, 1.8});
            const QPointF position{toX(layout, point.x()), toY(layout, point.y())};
            painter.drawEllipse(position, 3.5, 3.5);
        }
        painter.setBrush(Qt::NoBrush);
    } else {
        if (series.marginBandDb > 0.0) {
            // The marginal zone under a limit line, as analyzers shade it: a
            // reading inside it passes, but not by much.
            QPolygonF band;
            QVector<QPointF> lower;
            for (const auto& point : series.points) {
                if (!std::isfinite(point.y())) {
                    continue;
                }
                band << QPointF{toX(layout, point.x()), toY(layout, point.y())};
                lower << QPointF{toX(layout, point.x()),
                                 toY(layout, point.y() - series.marginBandDb)};
            }
            for (auto it = lower.crbegin(); it != lower.crend(); ++it) {
                band << *it;
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(translucent(colour, 40));
            painter.drawPolygon(band);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(pen);
        }
        QPainterPath path;
        bool started = false;
        for (qsizetype i = first; i <= last; ++i) {
            const auto& point = points[i];
            if (!std::isfinite(point.y())) {
                started = false;
                continue;
            }
            const QPointF position{toX(layout, point.x()), toY(layout, point.y())};
            if (!started) {
                path.moveTo(position);
                started = true;
            } else {
                path.lineTo(position);
            }
        }
        painter.drawPath(path);
    }
    painter.setClipping(false);
}

void PainterPlotBackend::drawMarkers(QPainter& painter, const Layout& layout) const
{
    const auto display = colours();
    const QFontMetricsF metrics{painter.font()};

    // The selected marker gets a line through the display, as an analyzer
    // draws its measurement frequency, before anything is drawn over it.
    for (const auto& marker : m_markers) {
        if (!marker.selected) {
            continue;
        }
        const double x = toX(layout, marker.position.x());
        if (x >= layout.plotArea.left() && x <= layout.plotArea.right()) {
            painter.setPen(
                QPen{translucent(colourFor(marker.role, marker.colour), 170), 1.0, Qt::DashLine});
            painter.drawLine(QPointF{x, layout.plotArea.top()},
                             QPointF{x, layout.plotArea.bottom()});
        }
    }

    // Labels are placed left to right and lifted clear of the ones already
    // placed, so close peaks do not print over each other.
    std::vector<int> order(static_cast<std::size_t>(m_markers.size()));
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [this](int a, int b) {
        return m_markers[a].position.x() < m_markers[b].position.x();
    });
    std::vector<QRectF> placed;
    for (const int index : order) {
        const auto& marker = m_markers[index];
        const QPointF position{toX(layout, marker.position.x()), toY(layout, marker.position.y())};
        if (!layout.plotArea.contains(position)) {
            continue;
        }
        const QColor colour = colourFor(marker.role, marker.colour);
        painter.setPen(QPen{colour, marker.selected ? 2.0 : 1.2});
        painter.setBrush(marker.selected ? QBrush{colour} : QBrush{display.background});
        const QPolygonF flag{
            {position, position + QPointF{-5.0, -9.0}, position + QPointF{5.0, -9.0}}};
        painter.drawPolygon(flag);
        if (marker.label.isEmpty()) {
            continue;
        }
        // A small boxed readout, so the label stays legible where it lands
        // on the trace or on a neighbouring marker.
        const double width = metrics.horizontalAdvance(marker.label);
        QRectF box{position.x() - width / 2.0 - 3.0,
                   position.y() - 14.0 - metrics.ascent() - 1.0,
                   width + 6.0,
                   metrics.height() + 2.0};
        for (int lift = 0; lift < 6; ++lift) {
            const bool clear =
                std::none_of(placed.begin(), placed.end(), [&box](const QRectF& other) {
                    return other.adjusted(-2.0, -1.0, 2.0, 1.0).intersects(box);
                });
            if (clear || box.top() - box.height() < layout.plotArea.top()) {
                break;
            }
            box.translate(0.0, -(box.height() + 2.0));
        }
        if (box.bottom() < position.y() - 12.0) {
            // Lifted: a leader line shows which flag the label belongs to.
            painter.setPen(QPen{translucent(colour, 140), 1.0});
            painter.drawLine(QPointF{position.x(), position.y() - 9.0},
                             QPointF{position.x(), box.bottom()});
        }
        placed.push_back(box);
        painter.setPen(QPen{translucent(colour, 160), 1.0});
        painter.setBrush(translucent(display.background, 215));
        painter.drawRoundedRect(box, 3.0, 3.0);
        painter.setPen(colour);
        painter.drawText(QPointF{box.left() + 3.0, box.top() + 1.0 + metrics.ascent()},
                         marker.label);
    }
    painter.setBrush(Qt::NoBrush);
}

void PainterPlotBackend::setOverloadWarning(bool shown)
{
    m_overload = shown;
    update();
}

void PainterPlotBackend::setRadioBandsVisible(bool visible)
{
    m_radioBands = visible;
    update();
}

void PainterPlotBackend::drawRadioBands(QPainter& painter, const Layout& layout) const
{
    if (!m_radioBands) {
        return;
    }
    // A faint column per band, its name along the top where it fits.
    const auto display = colours();
    const auto tint = [&display](RadioService service) {
        switch (service) {
            case RadioService::Broadcast:
                return QColor{0x8E, 0x44, 0xAD};
            case RadioService::Mobile:
                return QColor{0xD3, 0x54, 0x00};
            case RadioService::Amateur:
                return QColor{0x16, 0xA0, 0x85};
            case RadioService::Aviation:
                return QColor{0x29, 0x80, 0xB9};
            case RadioService::Ism:
                return QColor{0x7F, 0x8C, 0x8D};
        }
        return display.mutedText;
    };
    QFont font = painter.font();
    font.setPointSizeF(font.pointSizeF() * 0.8);
    painter.save();
    painter.setFont(font);
    painter.setClipRect(layout.plotArea);
    const QFontMetricsF metrics{font};
    for (const auto& entry : radioBands()) {
        const double start =
            std::max(static_cast<double>(entry.range.start.value()), layout.frequencyStart);
        const double stop =
            std::min(static_cast<double>(entry.range.stop.value()), layout.frequencyStop);
        if (stop <= start) {
            continue;
        }
        const double left = toX(layout, start);
        // At least a couple of pixels, so a narrow ISM band still shows.
        const double right = std::max(toX(layout, stop), left + 2.0);
        const QColor colour = tint(entry.service);
        painter.fillRect(
            QRectF{QPointF{left, layout.plotArea.top()}, QPointF{right, layout.plotArea.bottom()}},
            translucent(colour, 28));
        const auto name =
            QString::fromUtf8(entry.name.data(), static_cast<qsizetype>(entry.name.size()));
        if (right - left > metrics.horizontalAdvance(name) + 6.0) {
            painter.setPen(translucent(colour, 220));
            painter.drawText(QPointF{left + 3.0, layout.plotArea.top() + metrics.ascent() + 18.0},
                             name);
        }
    }
    painter.restore();
}

void PainterPlotBackend::drawBands(QPainter& painter, const Layout& layout) const
{
    // The CISPR 16-1-1 band edges inside the view, marked faintly with the
    // band letter, so it is clear which RBW a stretch of the scan was made with.
    const auto display = colours();
    QFont font = painter.font();
    font.setPointSizeF(font.pointSizeF() * 0.85);
    painter.save();
    painter.setFont(font);
    const QFontMetricsF metrics{font};
    for (const auto& band : cisprBands()) {
        const double start =
            std::max(static_cast<double>(band.range.start.value()), layout.frequencyStart);
        const double stop =
            std::min(static_cast<double>(band.range.stop.value()), layout.frequencyStop);
        if (stop <= start) {
            continue;
        }
        const double left = toX(layout, start);
        const double right = toX(layout, stop);
        if (start > layout.frequencyStart) {
            painter.setPen(QPen{translucent(display.mutedText, 150), 1.0, Qt::DashDotLine});
            painter.drawLine(QPointF{left, layout.plotArea.top()},
                             QPointF{left, layout.plotArea.bottom()});
        }
        const auto key = cisprBandKey(band.band);
        const auto label = QStringLiteral("Band %1").arg(
            QString::fromUtf8(key.data(), static_cast<qsizetype>(key.size())));
        if (right - left > metrics.horizontalAdvance(label) + 12.0) {
            painter.setPen(translucent(display.mutedText, 200));
            painter.drawText(QPointF{(left + right - metrics.horizontalAdvance(label)) / 2.0,
                                     layout.plotArea.bottom() - 6.0},
                             label);
        }
    }
    painter.restore();
}

void PainterPlotBackend::drawVerdict(QPainter& painter, const Layout& layout) const
{
    if (m_verdict.outcome == PlotOutcome::None) {
        return;
    }
    const auto display = colours();
    QFont headlineFont = painter.font();
    headlineFont.setBold(true);
    headlineFont.setPointSizeF(headlineFont.pointSizeF() * 1.35);
    const QFontMetricsF headlineMetrics{headlineFont};
    const QFontMetricsF metrics{painter.font()};

    QString headline;
    switch (m_verdict.outcome) {
        case PlotOutcome::Pass:
            headline = tr("PASS");
            break;
        case PlotOutcome::Marginal:
            headline = tr("MARGINAL");
            break;
        case PlotOutcome::Fail:
            headline = tr("FAIL");
            break;
        case PlotOutcome::None:
            break;
    }
    double width = headlineMetrics.horizontalAdvance(headline);
    for (const auto& line : m_verdict.lines) {
        width = std::max(width, metrics.horizontalAdvance(line.text));
    }
    const double lineHeight = metrics.height() + 2.0;
    const QRectF box{layout.plotArea.left() + 8.0,
                     layout.plotArea.top() + 8.0,
                     width + 18.0,
                     headlineMetrics.height() + 10.0 +
                         (static_cast<double>(m_verdict.lines.size()) * lineHeight)};
    const QColor colour = outcomeColour(m_verdict.outcome);
    painter.setPen(QPen{translucent(colour, 170), 1.0});
    painter.setBrush(translucent(display.background, 225));
    painter.drawRoundedRect(box, 4.0, 4.0);
    painter.setBrush(Qt::NoBrush);

    painter.save();
    painter.setFont(headlineFont);
    painter.setPen(colour);
    painter.drawText(QPointF{box.left() + 9.0, box.top() + 5.0 + headlineMetrics.ascent()},
                     headline);
    painter.restore();
    double y = box.top() + 6.0 + headlineMetrics.height();
    for (const auto& line : m_verdict.lines) {
        painter.setPen(outcomeColour(line.outcome));
        painter.drawText(QPointF{box.left() + 9.0, y + metrics.ascent()}, line.text);
        y += lineHeight;
    }
}

double PainterPlotBackend::legendHeight(const QFontMetricsF& metrics) const
{
    int rows = 0;
    for (const auto* entry : allSeries(false)) {
        if (entry->visible && !entry->label.isEmpty()) {
            ++rows;
        }
    }
    return rows == 0 ? 0.0 : 8.0 + rows * (metrics.height() + 3.0) + 8.0;
}

void PainterPlotBackend::drawLegend(QPainter& painter, const Layout& layout) const
{
    const auto display = colours();
    const QFontMetricsF metrics{painter.font()};

    // With more than one trace to choose from, the one new markers go on is
    // marked with a marker's diamond.
    const PlotSeries* markedTrace =
        markerTraces().isEmpty() && m_userMarkers.isEmpty() ? nullptr : traceNamed(markerTrace());
    constexpr double DiamondRoom = 16.0;
    double widest = 0.0;
    for (const auto* entry : allSeries(false)) {
        const auto& series = *entry;
        if (series.visible && !series.label.isEmpty()) {
            widest = std::max(widest,
                              metrics.horizontalAdvance(series.label) +
                                  (entry == markedTrace ? DiamondRoom : 0.0));
        }
    }
    const double height = legendHeight(metrics);
    if (height <= 0.0) {
        return;
    }

    const double rowHeight = metrics.height() + 3.0;
    const QRectF box{layout.plotArea.right() - widest - 44.0,
                     layout.plotArea.top() + 8.0,
                     widest + 36.0,
                     height - 16.0 + 8.0};
    painter.setPen(QPen{display.frame, 1.0});
    painter.setBrush(translucent(display.background, 225));
    painter.drawRoundedRect(box, 4.0, 4.0);
    painter.setBrush(Qt::NoBrush);

    double y = box.top() + 4.0;
    for (const auto* entry : allSeries(false)) {
        const auto& series = *entry;
        if (!series.visible || series.label.isEmpty()) {
            continue;
        }
        const double x = box.left() + 8.0;
        QPen pen{colourFor(series.role, series.colour), 2.0};
        if (series.style == PlotStyle::Dashed) {
            pen.setStyle(Qt::DashLine);
        }
        painter.setPen(pen);
        painter.drawLine(QPointF{x, y + rowHeight / 2.0}, QPointF{x + 16.0, y + rowHeight / 2.0});
        painter.setPen(display.text);
        painter.drawText(QPointF{x + 22.0, y + rowHeight * 0.75}, series.label);
        if (entry == markedTrace) {
            const QPointF centre{x + 22.0 + metrics.horizontalAdvance(series.label) + 9.0,
                                 y + rowHeight / 2.0};
            painter.setPen(QPen{display.marker, 1.4});
            painter.setBrush(translucent(display.marker, 90));
            painter.drawPolygon(QPolygonF{{centre + QPointF{0.0, -4.5},
                                           centre + QPointF{4.5, 0.0},
                                           centre + QPointF{0.0, 4.5},
                                           centre + QPointF{-4.5, 0.0}}});
            painter.setBrush(Qt::NoBrush);
        }
        y += rowHeight;
    }
}

void PainterPlotBackend::drawCursor(QPainter& painter, const Layout& layout) const
{
    if (!m_cursor || !layout.plotArea.contains(*m_cursor)) {
        return;
    }
    const auto display = colours();
    painter.setPen(QPen{display.cursor, 1.0, Qt::DashLine});
    painter.drawLine(QPointF{m_cursor->x(), layout.plotArea.top()},
                     QPointF{m_cursor->x(), layout.plotArea.bottom()});
    painter.drawLine(QPointF{layout.plotArea.left(), m_cursor->y()},
                     QPointF{layout.plotArea.right(), m_cursor->y()});

    auto label = QStringLiteral("%1   %2 %3")
                     .arg(formatFrequency(fromX(layout, m_cursor->x())),
                          QString::number(fromY(layout, m_cursor->y()), 'f', 1),
                          m_amplitudeLabel);
    // Which transmitter's band it is in, with the overlay on.
    if (m_radioBands) {
        if (const auto* entry = radioBandAt(
                Hertz{static_cast<std::int64_t>(std::llround(fromX(layout, m_cursor->x())))}))
        {
            label += QStringLiteral("   %1").arg(
                QString::fromUtf8(entry->name.data(), static_cast<qsizetype>(entry->name.size())));
        }
    }
    const QFontMetricsF metrics{painter.font()};
    // Bottom left, clear of the verdict and the legend along the top.
    const QRectF box{layout.plotArea.left() + 8.0,
                     layout.plotArea.bottom() - metrics.height() - 26.0,
                     metrics.horizontalAdvance(label) + 14.0,
                     metrics.height() + 8.0};
    painter.setPen(QPen{display.frame, 1.0});
    painter.setBrush(translucent(display.background, 225));
    painter.drawRoundedRect(box, 4.0, 4.0);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(display.text);
    painter.drawText(QPointF{box.left() + 7.0, box.top() + 4.0 + metrics.ascent()}, label);
}

void PainterPlotBackend::render(QPainter& painter, QSize size) const
{
    const auto display = colours();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(QRectF{QPointF{0.0, 0.0}, QSizeF{size}}, display.surround);

    const Layout layout = layoutFor(size);
    drawSettingsBar(painter, size);
    painter.fillRect(layout.plotArea, display.background);
    drawGrid(painter, layout);
    drawRadioBands(painter, layout);
    drawBands(painter, layout);
    for (const auto* entry : allSeries(true)) {
        const auto& series = *entry;
        drawSeries(painter, layout, series);
    }
    drawMarkers(painter, layout);
    drawHarmonics(painter, layout);
    drawReferenceLines(painter, layout);
    drawLabels(painter, layout);
    drawUserMarkers(painter, layout, size);
    drawLegend(painter, layout);
    drawVerdict(painter, layout);
    if (m_overload) {
        QFont bold = painter.font();
        bold.setBold(true);
        painter.save();
        painter.setFont(bold);
        const QFontMetricsF metrics{bold};
        const QString text = tr("OVLD");
        const QRectF box{layout.plotArea.right() - metrics.horizontalAdvance(text) - 18.0,
                         layout.plotArea.bottom() - metrics.height() - 14.0,
                         metrics.horizontalAdvance(text) + 12.0,
                         metrics.height() + 6.0};
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{0xC0, 0x39, 0x2B});
        painter.drawRoundedRect(box, 3.0, 3.0);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, text);
        painter.restore();
    }
    drawFooter(painter, layout);
}

void PainterPlotBackend::drawUserMarkers(QPainter& painter, const Layout& layout, QSize size) const
{
    if (m_userMarkers.isEmpty()) {
        return;
    }
    const auto display = colours();
    const QFontMetricsF metrics{painter.font()};
    const auto frequencyText = [](double hertz) {
        if (hertz >= 1e9) {
            return QStringLiteral("%1 GHz").arg(hertz / 1e9, 0, 'f', 6);
        }
        if (hertz >= 1e6) {
            return QStringLiteral("%1 MHz").arg(hertz / 1e6, 0, 'f', 4);
        }
        return QStringLiteral("%1 kHz").arg(hertz / 1e3, 0, 'f', 3);
    };

    // The readout goes in a strip under the settings, as an analyzer lists its
    // markers above the display, so it never covers the trace.
    QStringList readout;
    for (const auto& marker : m_userMarkers) {
        const double level = userMarkerLevel(marker);
        const QPointF position{toX(layout, marker.frequency), toY(layout, level)};
        const auto label = QStringLiteral("M%1").arg(marker.number);
        // A marker on a reference says which, as the readout's key.
        const auto key =
            marker.trace.isEmpty() ? label : QStringLiteral("%1 (%2)").arg(label, marker.trace);
        readout << QStringLiteral("%1 %2   %3")
                       .arg(key, frequencyText(marker.frequency))
                       .arg(
                           std::isfinite(level)
                               ? QStringLiteral("%1 %2").arg(level, 0, 'f', 1).arg(m_amplitudeLabel)
                               : QStringLiteral("–"));
        if (!std::isfinite(level) || !layout.plotArea.contains(position)) {
            continue;
        }
        // A diamond on the trace, as analyzers draw a normal marker, named to
        // its right: above it sits the label of a flagged peak.
        const QPolygonF diamond{{position + QPointF{0.0, -6.0},
                                 position + QPointF{6.0, 0.0},
                                 position + QPointF{0.0, 6.0},
                                 position + QPointF{-6.0, 0.0}}};
        const QColor colour = marker.colour.isValid() ? marker.colour : display.marker;
        painter.setPen(QPen{colour, 1.6});
        painter.setBrush(translucent(colour, 90));
        painter.drawPolygon(diamond);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(colour);
        painter.drawText(position + QPointF{9.0, metrics.ascent() / 2.0 - 1.0}, label);
    }
    if (m_userMarkers.size() >= 2) {
        const auto& first = m_userMarkers.front();
        const auto& second = m_userMarkers.back();
        const double delta = userMarkerLevel(second) - userMarkerLevel(first);
        readout << QStringLiteral("M%1−M%2 %3   %4%5 dB")
                       .arg(second.number)
                       .arg(first.number)
                       .arg(frequencyText(std::abs(second.frequency - first.frequency)))
                       .arg(delta >= 0.0 ? QStringLiteral("+") : QString{})
                       .arg(delta, 0, 'f', 1);
    }
    const double top = Padding + (m_settings.isEmpty() ? 0.0 : BarHeight + 4.0);
    drawBar(painter,
            QRectF{Padding, top, size.width() - 2.0 * Padding, BarHeight},
            readout,
            display.marker);
}

void PainterPlotBackend::contextMenuEvent(QContextMenuEvent* event)
{
    const Layout layout = layoutFor(size());
    if (!layout.plotArea.contains(event->pos())) {
        QWidget::contextMenuEvent(event);
        return;
    }
    // Snap to the highest point close to the click of the trace clicked on --
    // the measurement, or a reference drawn there -- so a marker lands on the
    // peak and not on the slope next to it.
    // Away from every trace, the marker trace.
    const QString clickedTrace = traceNear(layout, event->pos()).value_or(markerTrace());
    const double frequency = peakNear(layout, event->pos().x(), 8.0, clickedTrace);
    const bool measured = traceNamed(clickedTrace) != nullptr;

    QMenu menu{this};
    const int lineIndex = referenceLineAt(layout, event->pos());
    QAction* renameLine = nullptr;
    QAction* removeLine = nullptr;
    if (lineIndex >= 0) {
        renameLine = menu.addAction(tr("Name this line…"));
        removeLine = menu.addAction(tr("Remove this line"));
        removeLine->setShortcut(QKeySequence::Delete);
        menu.addSeparator();
    }
    const double clickedLevel = fromY(layout, event->pos().y());
    const double clickedFrequency = fromX(layout, event->pos().x());
    auto* addLevelLine =
        menu.addAction(tr("Display line at %1").arg(QString::number(clickedLevel, 'f', 1)));
    addLevelLine->setToolTip(tr("A horizontal line at this level, kept with the session and drawn "
                                "in the report; drag it to move it"));
    auto* addFrequencyLine =
        menu.addAction(tr("Frequency line at %1 MHz").arg(clickedFrequency / 1e6, 0, 'f', 3));
    addFrequencyLine->setToolTip(tr("A vertical line at this frequency, kept with the session; "
                                    "drag it to move it"));
    menu.addSeparator();
    const int labelIndex = labelAt(layout, event->pos());
    QAction* editLabel = nullptr;
    QAction* removeLabel = nullptr;
    if (labelIndex >= 0) {
        editLabel = menu.addAction(tr("Edit label…"));
        removeLabel = menu.addAction(tr("Remove label"));
        menu.addSeparator();
    }
    auto* addLabel = menu.addAction(tr("Add a label here…"));
    addLabel->setToolTip(tr("A note on the graph, kept with the session and printed in its "
                            "report; drag it to move it"));
    menu.addSeparator();
    const QString onTrace = clickedTrace.isEmpty() ? QString{} : tr(" of %1").arg(clickedTrace);
    auto* marker1 = menu.addAction(tr("Marker 1 on this peak%1").arg(onTrace));
    auto* marker2 = menu.addAction(tr("Marker 2 on this peak%1").arg(onTrace));
    auto* addMarker = menu.addAction(tr("Add a marker on this peak%1").arg(onTrace));
    addMarker->setToolTip(tr("The next free marker, M1 to M6; drag it along the trace, and "
                             "read it in the Markers tab"));
    addMarker->setEnabled(measured && m_userMarkers.size() < MaximumUserMarkers);
    // Or on any trace shown, named and in its colour, which then takes the
    // markers that follow.
    QVector<QAction*> addOn;
    const auto choices = traceChoices();
    if (choices.size() > 1) {
        auto* on = menu.addMenu(tr("Add a marker on"));
        on->setEnabled(m_userMarkers.size() < MaximumUserMarkers);
        for (const auto& choice : choices) {
            QPixmap swatch{12, 12};
            swatch.fill(choice.colour.isValid() ? choice.colour : QColor{Qt::transparent});
            auto* action = on->addAction(QIcon{swatch}, choice.label);
            action->setData(choice.name);
            addOn.append(action);
        }
    }
    const int nearMarker = userMarkerAt(layout, event->pos());
    QAction* removeMarker = nullptr;
    QAction* colourMarker = nullptr;
    QVector<QAction*> moveMarkerTo;
    if (nearMarker > 0) {
        removeMarker = menu.addAction(tr("Remove marker %1").arg(nearMarker));
        colourMarker = menu.addAction(tr("Colour of marker %1…").arg(nearMarker));
        // Which trace it reads: the measurement or one measured before.
        QString current;
        for (const auto& marker : m_userMarkers) {
            if (marker.number == nearMarker) {
                current = marker.trace;
            }
        }
        auto* traces = menu.addMenu(tr("Marker %1 on trace").arg(nearMarker));
        for (const auto& choice : traceChoices()) {
            auto* action = traces->addAction(choice.label);
            action->setData(choice.name);
            action->setCheckable(true);
            action->setChecked(choice.name == current);
            moveMarkerTo.append(action);
        }
    }
    auto* clear = menu.addAction(tr("Clear markers"));
    marker1->setEnabled(measured);
    marker2->setEnabled(measured);
    clear->setEnabled(!m_userMarkers.isEmpty());
    auto* harmonics = menu.addAction(tr("Harmonics of %1 MHz").arg(frequency / 1e6, 0, 'f', 4));
    harmonics->setToolTip(tr("Lines at 2f, 3f, ... to find what a clock or a switching "
                             "regulator puts out above its fundamental"));
    harmonics->setEnabled(measured);
    auto* clearHarmonics = menu.addAction(tr("Clear harmonics"));
    clearHarmonics->setEnabled(m_harmonics.has_value());
    menu.addSeparator();
    auto* measure =
        menu.addAction(tr("Measure the peak at %1 MHz now").arg(frequency / 1e6, 0, 'f', 4));
    measure->setToolTip(tr("Dwell on this frequency with the verification detector, "
                           "without a new scan."));
    measure->setEnabled(measured && isEnabled());

    const auto* chosen = menu.exec(event->globalPos());
    if (chosen != nullptr && (chosen == addLevelLine || chosen == addFrequencyLine)) {
        const bool vertical = chosen == addFrequencyLine;
        m_referenceLines.append(PlotReferenceLine{
            .vertical = vertical,
            .value = vertical ? clickedFrequency : std::round(clickedLevel * 10.0) / 10.0,
            .name = {}});
        update();
        emit referenceLinesChanged(m_referenceLines);
        return;
    }
    if (chosen != nullptr && chosen == renameLine) {
        bool ok = false;
        const auto text = QInputDialog::getText(this,
                                                tr("Name this line"),
                                                tr("Name on the graph:"),
                                                QLineEdit::Normal,
                                                m_referenceLines[lineIndex].name,
                                                &ok);
        if (ok) {
            m_referenceLines[lineIndex].name = text.trimmed();
            update();
            emit referenceLinesChanged(m_referenceLines);
        }
        return;
    }
    if (chosen != nullptr && chosen == removeLine) {
        m_referenceLines.removeAt(lineIndex);
        update();
        emit referenceLinesChanged(m_referenceLines);
        return;
    }
    if (chosen == addLabel) {
        bool ok = false;
        const auto text = QInputDialog::getText(
            this, tr("Add a label"), tr("Text on the graph:"), QLineEdit::Normal, {}, &ok);
        if (ok && !text.trimmed().isEmpty()) {
            m_labels.append(PlotLabel{.position = QPointF{fromX(layout, event->pos().x()),
                                                          fromY(layout, event->pos().y())},
                                      .text = text.trimmed()});
            update();
            emit labelsChanged(m_labels);
        }
    } else if (chosen != nullptr && chosen == editLabel) {
        bool ok = false;
        const auto text = QInputDialog::getText(this,
                                                tr("Edit label"),
                                                tr("Text on the graph:"),
                                                QLineEdit::Normal,
                                                m_labels[labelIndex].text,
                                                &ok);
        if (ok && !text.trimmed().isEmpty()) {
            m_labels[labelIndex].text = text.trimmed();
            update();
            emit labelsChanged(m_labels);
        }
    } else if (chosen != nullptr && chosen == removeLabel) {
        m_labels.removeAt(labelIndex);
        update();
        emit labelsChanged(m_labels);
    } else if (chosen != nullptr && moveMarkerTo.contains(chosen)) {
        setUserMarkerTrace(nearMarker, chosen->data().toString());
    } else if (chosen != nullptr && addOn.contains(chosen)) {
        const QString trace = chosen->data().toString();
        setMarkerTrace(trace);
        (void)addUserMarker(peakNear(layout, event->pos().x(), 8.0, trace), trace);
    } else if (chosen == addMarker) {
        (void)addUserMarker(frequency, clickedTrace);
    } else if (chosen != nullptr && chosen == colourMarker) {
        const QColor colour = QColorDialog::getColor(
            userMarkerColour(nearMarker), this, tr("Colour of marker %1").arg(nearMarker));
        if (colour.isValid()) {
            setUserMarkerColour(nearMarker, colour);
        }
    } else if (chosen != nullptr && chosen == removeMarker) {
        removeUserMarker(nearMarker);
    } else if (chosen == marker1) {
        placeUserMarker(1, frequency, clickedTrace);
    } else if (chosen == marker2) {
        placeUserMarker(2, frequency, clickedTrace);
    } else if (chosen == clear) {
        clearUserMarkers();
    } else if (chosen == harmonics) {
        setHarmonics(frequency);
    } else if (chosen == clearHarmonics) {
        setHarmonics(std::nullopt);
    } else if (chosen == measure) {
        emit measurePeakRequested(frequency);
    }
    event->accept();
}

void PainterPlotBackend::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter{this};
    render(painter, size());
    const Layout layout = layoutFor(size());
    if (m_boxOrigin) {
        // The zoom box being drawn: what will fill the display on release.
        const QColor accent = palette().color(QPalette::Highlight);
        QColor fill = accent;
        fill.setAlpha(40);
        painter.setPen(QPen{accent, 1.0, Qt::DashLine});
        painter.setBrush(fill);
        painter.drawRect(QRectF{*m_boxOrigin, m_boxCorner}.normalized());
        painter.setBrush(Qt::NoBrush);
        return;
    }
    drawCursor(painter, layout);
}

void PainterPlotBackend::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    update();
}

QImage PainterPlotBackend::renderToImage(QSize size) const
{
    return renderToImage(size, 1.0);
}

QImage PainterPlotBackend::renderToImage(QSize size, qreal scale) const
{
    QImage image{(QSizeF{size} * scale).toSize(), QImage::Format_ARGB32_Premultiplied};
    image.setDevicePixelRatio(scale);
    image.fill(colours().surround);
    QPainter painter{&image};
    render(painter, size);
    return image;
}

bool PainterPlotBackend::exportSvg(const QString& path, QSize size) const
{
    QSvgGenerator generator;
    generator.setFileName(path);
    generator.setSize(size);
    generator.setViewBox(QRect{QPoint{0, 0}, size});
    generator.setTitle(tr("PeakEmi spectrum"));
    generator.setDescription(tr("EMI pre-compliance measurement trace"));

    QPainter painter;
    if (!painter.begin(&generator)) {
        return false;
    }
    render(painter, size);
    painter.end();
    return true;
}

void PainterPlotBackend::zoomFrequency(double factor, double anchorFrequency)
{
    if (m_logarithmic && m_frequencyStart > 0.0) {
        const double start = std::log10(m_frequencyStart);
        const double stop = std::log10(m_frequencyStop);
        const double anchor = std::log10(std::max(1.0, anchorFrequency));
        m_frequencyStart = std::pow(10.0, anchor + (start - anchor) * factor);
        m_frequencyStop = std::pow(10.0, anchor + (stop - anchor) * factor);
    } else {
        m_frequencyStart = anchorFrequency + (m_frequencyStart - anchorFrequency) * factor;
        m_frequencyStop = anchorFrequency + (m_frequencyStop - anchorFrequency) * factor;
    }
    if (m_frequencyStop - m_frequencyStart < MinimumSpanHz) {
        const double centre = (m_frequencyStart + m_frequencyStop) / 2.0;
        m_frequencyStart = centre - MinimumSpanHz / 2.0;
        m_frequencyStop = centre + MinimumSpanHz / 2.0;
    }
    m_frequencyStart = std::max(0.0, m_frequencyStart);
    emit viewChanged();
    emit frequencyViewChangedByUser();
    update();
}

QRectF PainterPlotBackend::view() const
{
    return QRectF{QPointF{m_frequencyStart, m_amplitudeMinimum},
                  QPointF{m_frequencyStop, m_amplitudeMaximum}};
}

QStringList PainterPlotBackend::seriesIds() const
{
    QStringList ids;
    for (const auto& series : m_series) {
        ids.append(series.id);
    }
    return ids;
}

QStringList PainterPlotBackend::overlayIds() const
{
    QStringList ids;
    for (const auto& series : m_overlays) {
        ids.append(series.id);
    }
    return ids;
}

void PainterPlotBackend::zoomTo(const QRectF& box)
{
    const Layout layout = layoutFor(size());
    const double start = fromX(layout, box.left());
    const double stop = fromX(layout, box.right());
    const double low = fromY(layout, box.bottom());
    const double high = fromY(layout, box.top());
    if (!(stop > start) || !(high > low)) {
        return;
    }
    m_frequencyStart = start;
    m_frequencyStop = std::max(stop, start + MinimumSpanHz);
    m_amplitudeMinimum = low;
    m_amplitudeMaximum = high;
    emit viewChanged();
    emit frequencyViewChangedByUser();
    update();
}

void PainterPlotBackend::wheelEvent(QWheelEvent* event)
{
    const Layout layout = layoutFor(size());
    const double steps = event->angleDelta().y() / 120.0;
    if (steps == 0.0) {
        QWidget::wheelEvent(event);
        return;
    }
    const double factor = std::pow(0.8, steps);

    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        const double anchor = fromY(layout, event->position().y());
        m_amplitudeMinimum = anchor + (m_amplitudeMinimum - anchor) * factor;
        m_amplitudeMaximum = anchor + (m_amplitudeMaximum - anchor) * factor;
        emit viewChanged();
        update();
    } else {
        zoomFrequency(factor, fromX(layout, event->position().x()));
    }
    event->accept();
}

void PainterPlotBackend::mousePressEvent(QMouseEvent* event)
{
    const Layout layout = layoutFor(size());
    // The middle button moves the view, as in most plotting tools.
    if (event->button() == Qt::MiddleButton) {
        m_dragOrigin = event->pos();
        m_dragStartFrequency = m_frequencyStart;
        m_dragStopFrequency = m_frequencyStop;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    // A marker is moved along the trace by dragging it.
    if (const int marker = userMarkerAt(layout, event->position()); marker > 0) {
        m_draggedMarker = marker;
        setCursor(Qt::SizeHorCursor);
        return;
    }

    // A display or frequency line is moved by dragging it.
    if (const int line = referenceLineAt(layout, event->position()); line >= 0) {
        m_draggedLine = line;
        setCursor(m_referenceLines[line].vertical ? Qt::SizeHorCursor : Qt::SizeVerCursor);
        return;
    }

    // A label is moved by dragging it.
    if (const int label = labelAt(layout, event->position()); label >= 0) {
        m_draggedLabel = label;
        const QPointF anchor{toX(layout, m_labels[label].position.x()),
                             toY(layout, m_labels[label].position.y())};
        m_labelGrab = event->position() - anchor;
        setCursor(Qt::SizeAllCursor);
        return;
    }

    for (int i = 0; i < m_markers.size(); ++i) {
        const QPointF position{toX(layout, m_markers[i].position.x()),
                               toY(layout, m_markers[i].position.y())};
        if (QLineF{position, event->position()}.length() < 10.0) {
            emit markerActivated(i);
            return;
        }
    }

    // A drag draws a box to zoom into; with Shift held it moves the view.
    if (!event->modifiers().testFlag(Qt::ShiftModifier) &&
        layout.plotArea.contains(event->position()))
    {
        m_boxOrigin = event->position();
        m_boxCorner = event->position();
        setCursor(Qt::CrossCursor);
        return;
    }
    m_dragOrigin = event->pos();
    m_dragStartFrequency = m_frequencyStart;
    m_dragStopFrequency = m_frequencyStop;
    setCursor(Qt::ClosedHandCursor);
}

void PainterPlotBackend::mouseMoveEvent(QMouseEvent* event)
{
    const Layout layout = layoutFor(size());
    m_cursor = event->position();
    emit cursorMoved(fromX(layout, event->position().x()), fromY(layout, event->position().y()));

    if (m_draggedLine >= 0 && m_draggedLine < static_cast<int>(m_referenceLines.size())) {
        const QRectF area = layout.plotArea;
        auto& line = m_referenceLines[m_draggedLine];
        line.value =
            line.vertical
                ? fromX(layout, std::clamp(event->position().x(), area.left(), area.right()))
                : std::round(
                      fromY(layout, std::clamp(event->position().y(), area.top(), area.bottom())) *
                      10.0) /
                      10.0;
    }
    if (m_draggedMarker > 0) {
        const QRectF area = layout.plotArea;
        const double frequency =
            fromX(layout, std::clamp(event->position().x(), area.left(), area.right()));
        for (auto& marker : m_userMarkers) {
            if (marker.number == m_draggedMarker) {
                marker.frequency = frequency;
            }
        }
    }
    if (m_draggedLabel >= 0 && m_draggedLabel < static_cast<int>(m_labels.size())) {
        const QRectF area = layout.plotArea;
        const QPointF anchor = event->position() - m_labelGrab;
        m_labels[m_draggedLabel].position =
            QPointF{fromX(layout, std::clamp(anchor.x(), area.left(), area.right())),
                    fromY(layout, std::clamp(anchor.y(), area.top(), area.bottom()))};
    }
    if (m_boxOrigin) {
        const QRectF area = layout.plotArea;
        m_boxCorner = QPointF{std::clamp(event->position().x(), area.left(), area.right()),
                              std::clamp(event->position().y(), area.top(), area.bottom())};
    }
    if (m_dragOrigin) {
        const double deltaPixels = event->position().x() - m_dragOrigin->x();
        if (m_logarithmic && m_dragStartFrequency > 0.0) {
            const double decades =
                (std::log10(m_dragStopFrequency) - std::log10(m_dragStartFrequency)) * deltaPixels /
                layout.plotArea.width();
            m_frequencyStart = std::pow(10.0, std::log10(m_dragStartFrequency) - decades);
            m_frequencyStop = std::pow(10.0, std::log10(m_dragStopFrequency) - decades);
        } else {
            const double span = m_dragStopFrequency - m_dragStartFrequency;
            const double shift = span * deltaPixels / layout.plotArea.width();
            m_frequencyStart = m_dragStartFrequency - shift;
            m_frequencyStop = m_dragStopFrequency - shift;
        }
        emit viewChanged();
        emit frequencyViewChangedByUser();
    }
    update();
}

void PainterPlotBackend::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_draggedLine >= 0) {
        m_draggedLine = -1;
        unsetCursor();
        emit referenceLinesChanged(m_referenceLines);
        return;
    }
    if (event->button() == Qt::LeftButton && m_draggedMarker > 0) {
        m_draggedMarker = 0;
        unsetCursor();
        emit userMarkersChanged();
        return;
    }
    if (event->button() == Qt::LeftButton && m_draggedLabel >= 0) {
        m_draggedLabel = -1;
        unsetCursor();
        emit labelsChanged(m_labels);
        return;
    }
    if (event->button() == Qt::LeftButton && m_boxOrigin) {
        const QRectF box = QRectF{*m_boxOrigin, m_boxCorner}.normalized();
        m_boxOrigin.reset();
        unsetCursor();
        // A box of a few pixels is a click, not a zoom.
        if (box.width() >= MinimumZoomBoxPixels && box.height() >= MinimumZoomBoxPixels) {
            zoomTo(box);
        } else {
            update();
        }
        return;
    }
    if ((event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton) && m_dragOrigin)
    {
        m_dragOrigin.reset();
        unsetCursor();
    }
    QWidget::mouseReleaseEvent(event);
}

void PainterPlotBackend::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        autoScale();
        emit frequencyViewChangedByUser();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void PainterPlotBackend::keyPressEvent(QKeyEvent* event)
{
    // Keyboard equivalents for every mouse gesture (NFR-UX-3).
    const double span = m_frequencyStop - m_frequencyStart;
    const double centre = (m_frequencyStart + m_frequencyStop) / 2.0;
    switch (event->key()) {
        case Qt::Key_Plus:
        case Qt::Key_Equal:
            zoomFrequency(0.8, centre);
            return;
        case Qt::Key_Minus:
            zoomFrequency(1.25, centre);
            return;
        case Qt::Key_Left:
            m_frequencyStart -= span * 0.1;
            m_frequencyStop -= span * 0.1;
            emit viewChanged();
            emit frequencyViewChangedByUser();
            update();
            return;
        case Qt::Key_Right:
            m_frequencyStart += span * 0.1;
            m_frequencyStop += span * 0.1;
            emit viewChanged();
            emit frequencyViewChangedByUser();
            update();
            return;
        case Qt::Key_Home:
            autoScale();
            emit frequencyViewChangedByUser();
            return;
        case Qt::Key_Delete:
        case Qt::Key_Backspace: {
            // The display or frequency line under the pointer, removed.
            const int line = m_cursor ? referenceLineAt(layoutFor(size()), *m_cursor) : -1;
            if (line >= 0) {
                m_referenceLines.removeAt(line);
                m_draggedLine = -1;
                unsetCursor();
                update();
                emit referenceLinesChanged(m_referenceLines);
                return;
            }
            break;
        }
        case Qt::Key_Escape:
            if (m_boxOrigin) {
                m_boxOrigin.reset();
                unsetCursor();
                update();
                return;
            }
            break;
        default:
            break;
    }
    QWidget::keyPressEvent(event);
}

void PainterPlotBackend::leaveEvent(QEvent* event)
{
    m_cursor.reset();
    update();
    QWidget::leaveEvent(event);
}

} // namespace peakemi::ui
