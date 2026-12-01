#pragma once

#include <peakemi/core/Units.h>

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <cstdint>

class QWidget;

namespace peakemi::ui {

/// How a series is drawn. The backend picks the concrete pen.
enum class PlotStyle : std::uint8_t
{
    Line,
    Dashed,
    Points
};

/// What a series or marker stands for. A backend may draw a role in colours of
/// its own -- the theme's, so they follow it between light and dark -- and
/// falls back on the explicit colour for Custom.
enum class PlotRole : std::uint8_t
{
    Custom,
    Trace,
    Limit,
    Verified,
    Marker,
    MarkerFail,
    MarkerMarginal,
    /// A limit for the average detector, told apart from the quasi-peak one.
    LimitAverage
};

/// One curve in the plot: a live trace, a max-hold, a reference or a limit line.
struct PlotSeries
{
    QString id;    ///< stable identity; setSeries() replaces a series with the same id
    QString label; ///< legend text
    QColor colour{Qt::blue};
    PlotStyle style{PlotStyle::Line};
    bool visible{true};
    qreal width{1.0};
    /// x = frequency in hertz, y = amplitude in the plot's unit.
    QVector<QPointF> points;
    PlotRole role{PlotRole::Custom};
    /// For a limit line: a translucent band this many dB below it, the zone in
    /// which a reading is marginal. 0 draws none.
    double marginBandDb{0.0};
    /// For a points series: a role per point, e.g. each verified point's
    /// verdict. Empty, or of another length, uses the series role throughout.
    QVector<PlotRole> pointRoles;
};

/// How a measurement came out, for a plot that shows it the way an analyzer
/// prints it on its display.
enum class PlotOutcome : std::uint8_t
{
    None,
    Pass,
    Marginal,
    Fail
};

struct PlotVerdictLine
{
    QString text; ///< "CISPR 32 Class B radiated 10 m (QP): Fail"
    PlotOutcome outcome{PlotOutcome::None};
};

struct PlotVerdict
{
    PlotOutcome outcome{PlotOutcome::None}; ///< None shows nothing
    QVector<PlotVerdictLine> lines;         ///< one per limit line
};

/// A flagged peak or a user marker.
struct PlotMarker
{
    QString label;
    QPointF position; ///< (frequency in hertz, amplitude)
    QColor colour{Qt::red};
    bool selected{false};
    PlotRole role{PlotRole::Custom};
};

/// A note on the graph, at (frequency in hertz, amplitude).
struct PlotLabel
{
    QPointF position;
    QString text;

    friend bool operator==(const PlotLabel&, const PlotLabel&) = default;
};

/// A display line (horizontal, at a level) or a frequency line (vertical).
struct PlotReferenceLine
{
    bool vertical{false};
    double value{}; ///< a level, or a frequency in hertz
    QString name;

    friend bool operator==(const PlotReferenceLine&, const PlotReferenceLine&) = default;
};

/// The plot abstraction of CON-3 / FR-VIS-1.
///
/// Deliberately narrow: series, axes, markers and image export. That is the
/// whole contract, so the open benchmark question about the rendering backend
/// (requirements 6, Q2) can be settled by writing one more implementation
/// instead of touching application logic (ADR-5).
class IPlotBackend
{
public:
    IPlotBackend() = default;
    virtual ~IPlotBackend() = default;

    IPlotBackend(const IPlotBackend&) = delete;
    IPlotBackend& operator=(const IPlotBackend&) = delete;
    IPlotBackend(IPlotBackend&&) = delete;
    IPlotBackend& operator=(IPlotBackend&&) = delete;

    /// Add or replace a series by id.
    virtual void setSeries(const PlotSeries& series) = 0;
    virtual void removeSeries(const QString& id) = 0;
    virtual void clearSeries() = 0;
    virtual void setSeriesVisible(const QString& id, bool visible) = 0;

    virtual void setFrequencyRange(FrequencyRange range) = 0;
    virtual void setAmplitudeRange(double minimum, double maximum) = 0;
    virtual void setLogarithmicFrequency(bool logarithmic) = 0;
    virtual void setAmplitudeLabel(const QString& label) = 0;
    virtual void autoScale() = 0;

    virtual void setMarkers(const QVector<PlotMarker>& markers) = 0;

    /// The instrument settings behind the trace, one "Key value" item each
    /// ("RBW 120 kHz", "Det QP"), for a backend that shows them the way an
    /// analyzer does above its display. Optional: the default ignores them.
    virtual void setSettingsSummary(const QStringList& items) { Q_UNUSED(items) }

    /// Notes written on the graph. Optional: the default ignores them.
    virtual void setLabels(const QVector<PlotLabel>& labels) { Q_UNUSED(labels) }

    /// Display and frequency lines. Optional: the default ignores them.
    virtual void setReferenceLines(const QVector<PlotReferenceLine>& lines) { Q_UNUSED(lines) }

    /// The pass/fail outcome to show on the plot. Optional: the default ignores it.
    virtual void setVerdict(const PlotVerdict& verdict) { Q_UNUSED(verdict) }

    /// Off-screen render for the PDF report and the PNG export (FR-VIS-5).
    [[nodiscard]] virtual QImage renderToImage(QSize size) const = 0;
    [[nodiscard]] virtual bool exportSvg(const QString& path, QSize size) const = 0;

    /// The widget to embed. Owned by the backend.
    [[nodiscard]] virtual QWidget* widget() = 0;
};

} // namespace peakemi::ui
