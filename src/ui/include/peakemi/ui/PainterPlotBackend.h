#pragma once

#include <peakemi/ui/IPlotBackend.h>
#include <peakemi/ui/Theme.h>

#include <QPoint>
#include <QWidget>

#include <optional>
#include <utility>
#include <vector>

class QColor;
class QFontMetricsF;
class QPainter;
class QRectF;

namespace peakemi::ui {

/// QPainter implementation of IPlotBackend (path B of architecture.md 7.1).
///
/// Traces are decimated to a min/max envelope per pixel column before drawing,
/// which is what keeps a 40,001-point trace interactive: the cost of a repaint
/// depends on the widget width, not on the trace length (NFR-PERF-2). The full
/// arrays stay untouched in the session.
class PainterPlotBackend
    : public QWidget
    , public IPlotBackend
{
    Q_OBJECT

public:
    explicit PainterPlotBackend(QWidget* parent = nullptr);
    ~PainterPlotBackend() override;

    void setSeries(const PlotSeries& series) override;
    void removeSeries(const QString& id) override;
    void clearSeries() override;
    void setSeriesVisible(const QString& id, bool visible) override;

    void setFrequencyRange(FrequencyRange range) override;
    void setAmplitudeRange(double minimum, double maximum) override;
    void setLogarithmicFrequency(bool logarithmic) override;
    void setAmplitudeLabel(const QString& label) override;
    void autoScale() override;
    /// Show exactly what lies in @p box, in widget coordinates: frequency and
    /// level both, as a box drawn with the mouse does.
    void zoomTo(const QRectF& box);

    void setMarkers(const QVector<PlotMarker>& markers) override;
    void setLabels(const QVector<PlotLabel>& labels) override;
    void setReferenceLines(const QVector<PlotReferenceLine>& lines) override;

    [[nodiscard]] const QVector<PlotReferenceLine>& referenceLines() const
    {
        return m_referenceLines;
    }

    [[nodiscard]] const QVector<PlotLabel>& labels() const { return m_labels; }

    /// Where (@p frequency, @p amplitude) is drawn, in widget pixels.
    [[nodiscard]] QPointF pixelFor(double frequency, double amplitude) const;

    void setSettingsSummary(const QStringList& items) override;
    void setVerdict(const PlotVerdict& verdict) override;

    /// Series drawn under the measurement and kept when it is replaced or
    /// cleared: reference traces and the results of trace math.
    void setOverlaySeries(const QVector<PlotSeries>& overlays);

    /// A marker the user placed, read off its trace at its frequency.
    struct UserMarker
    {
        int number{1};
        double frequency{0.0};
        /// Drawn in; invalid for the theme's marker colour.
        QColor colour{};
        /// The name of the trace it reads, as the legend shows it -- a
        /// reference, an earlier sweep; empty for the measurement.
        QString trace{};
    };

    /// Put marker @p number at @p frequency, on the trace named @p trace when
    /// one is given, else on the trace it was on (the measurement for a new one).
    void placeUserMarker(int number,
                         double frequency,
                         const std::optional<QString>& trace = std::nullopt);
    void clearUserMarkers();
    /// How many markers the graph takes, M1 to M6.
    static constexpr int MaximumUserMarkers = 6;
    /// A marker at @p frequency with the lowest free number; that number, or
    /// 0 when every one is in use.
    /// On the trace named @p trace, or on the marker trace without one.
    int addUserMarker(double frequency, const std::optional<QString>& trace = std::nullopt);
    void removeUserMarker(int number);
    /// The markers a saved session had; says nothing back.
    void setUserMarkers(const QVector<UserMarker>& markers);
    /// Marker @p number drawn in @p colour from now on; an invalid colour
    /// gives it the theme's marker colour back.
    void setUserMarkerColour(int number, const QColor& colour);
    /// The colour marker @p number is drawn in now.
    [[nodiscard]] QColor userMarkerColour(int number) const;
    /// Marker @p number read off the trace named @p trace from now on, at the
    /// same frequency; empty puts it back on the measurement.
    void setUserMarkerTrace(int number, const QString& trace);
    /// What @p marker reads on its trace; NaN when that trace is not shown.
    [[nodiscard]] double userMarkerLevel(const UserMarker& marker) const;
    /// The traces a marker can be put on besides the measurement: the
    /// references and other curves shown, by name, limits left out.
    [[nodiscard]] QStringList markerTraces() const;

    /// A trace a marker can read, as it is offered to choose from.
    struct TraceChoice
    {
        QString name;  ///< as markers keep it; empty for the measurement
        QString label; ///< as the legend shows it
        QColor colour; ///< as it is drawn
    };

    /// Every trace a marker can read: the measurement first, when there is
    /// one, then the references shown.
    [[nodiscard]] QVector<TraceChoice> traceChoices() const;
    /// The trace new markers go on, and that the peak keys search for a
    /// marker not placed yet; empty for the measurement.
    void setMarkerTrace(const QString& trace);
    /// The trace new markers go on now: the one chosen while it is shown,
    /// else the measurement, else the first trace shown -- a session of
    /// references alone has no measurement.
    [[nodiscard]] QString markerTrace() const;

    /// The analyzer's marker keys, on the measurement in view. Peak search
    /// puts marker @p number on the highest peak; the next peak moves it to
    /// the next lower one, or the nearest to its left or right. A peak stands
    /// at least 3 dB above the lowest point between it and a higher one.
    enum class PeakStep : std::uint8_t
    {
        Lower,
        Left,
        Right
    };
    void peakSearch(int number = 1);
    void nextPeak(PeakStep step, int number = 1);
    /// The peaks in view of the trace named @p trace, or of the measurement,
    /// by frequency: (frequency, level).
    [[nodiscard]] QVector<QPointF> peaksInView(const QString& trace = {}) const;

    /// The frequencies at the graph's left and right edges.
    [[nodiscard]] std::pair<double, double> frequencyView() const
    {
        return {m_frequencyStart, m_frequencyStop};
    }

    /// Lines at the harmonics of @p fundamental -- 2f, 3f, ... up to the
    /// span's end -- with the level measured at each; none clears them.
    void setHarmonics(std::optional<double> fundamental);
    /// The broadcast, mobile and ISM bands shaded and named, to tell ambient
    /// transmitters from the equipment.
    void setRadioBandsVisible(bool visible);
    /// A red "OVLD" in the corner, as an analyzer flags an overload.
    void setOverloadWarning(bool shown);

    [[nodiscard]] bool overloadWarning() const { return m_overload; }

    [[nodiscard]] bool radioBandsVisible() const { return m_radioBands; }

    [[nodiscard]] std::optional<double> harmonicFundamental() const { return m_harmonics; }

    /// The harmonics drawn: their number, frequency and the level measured
    /// there (NaN where nothing was measured).
    struct Harmonic
    {
        int number{};
        double frequency{};
        double level{};
    };

    [[nodiscard]] QVector<Harmonic> harmonics() const;

    [[nodiscard]] const QVector<UserMarker>& userMarkers() const { return m_userMarkers; }

    /// The measurement's level at @p frequency, or NaN without a measurement.
    [[nodiscard]] double measuredAmplitudeAt(double frequency) const;

    /// What is on screen: frequency from left to right, level from top to
    /// bottom of the rectangle (lowest level first).
    [[nodiscard]] QRectF view() const;
    /// The ids of the series drawn, overlays not included.
    [[nodiscard]] QStringList seriesIds() const;
    /// The ids of the overlays drawn: the reference traces.
    [[nodiscard]] QStringList overlayIds() const;

    /// Draw the display in @p scheme rather than in the interface's current
    /// one. The report sets Light: it is printed on white paper whatever the
    /// operator's screen looked like.
    void setDisplayScheme(std::optional<Scheme> scheme);

    [[nodiscard]] QImage renderToImage(QSize size) const override;
    /// The graph laid out for @p size, drawn @p scale times as sharp: what a
    /// high-resolution screen of that size needs, text the same size.
    [[nodiscard]] QImage renderToImage(QSize size, qreal scale) const;
    [[nodiscard]] bool exportSvg(const QString& path, QSize size) const override;

    [[nodiscard]] QWidget* widget() override { return this; }

    [[nodiscard]] bool isLogarithmicFrequency() const { return m_logarithmic; }

signals:
    /// Cursor position in data coordinates, for the status bar readout.
    void cursorMoved(double frequencyHz, double amplitude);
    /// The user clicked near a marker; the index refers to setMarkers().
    void markerActivated(int index);
    /// The labels were added to, edited, moved or removed on the graph.
    void labelsChanged(const QVector<PlotLabel>& labels);
    /// A marker was placed, moved or removed by the user or a marker key.
    void userMarkersChanged();
    /// Another trace was chosen for new markers.
    void markerTraceChanged();
    void viewChanged();
    /// A display or frequency line was added, moved, renamed or removed on the graph.
    void referenceLinesChanged(const QVector<peakemi::ui::PlotReferenceLine>& lines);
    /// The user zoomed or panned the frequency axis: wheel, box, drag, keys,
    /// or a double-click to fit. Not emitted when the program sets the view.
    void frequencyViewChangedByUser();
    /// The user asked, from the plot's context menu, for the peak at this
    /// frequency to be measured now with the verification detector.
    void measurePeakRequested(double frequencyHz);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    struct Layout
    {
        QRectF plotArea;
        double frequencyStart{0.0};
        double frequencyStop{1.0};
        double amplitudeMinimum{0.0};
        double amplitudeMaximum{1.0};
    };

    [[nodiscard]] Layout layoutFor(QSize size) const;
    [[nodiscard]] double toX(const Layout& layout, double frequency) const;
    [[nodiscard]] double toY(const Layout& layout, double amplitude) const;
    [[nodiscard]] double fromX(const Layout& layout, double x) const;
    [[nodiscard]] double fromY(const Layout& layout, double y) const;

    [[nodiscard]] DisplayColours colours() const;
    [[nodiscard]] QColor colourFor(PlotRole role, const QColor& fallback) const;

    void render(QPainter& painter, QSize size) const;
    void drawSettingsBar(QPainter& painter, QSize size) const;
    /// A strip of "key value" items, the key in @p keyColour.
    void drawBar(QPainter& painter,
                 const QRectF& bar,
                 const QStringList& items,
                 const QColor& keyColour) const;
    /// Height of the legend box and its offset from the top of the display.
    [[nodiscard]] double legendHeight(const QFontMetricsF& metrics) const;
    void drawGrid(QPainter& painter, const Layout& layout) const;
    void drawFooter(QPainter& painter, const Layout& layout) const;
    void drawBands(QPainter& painter, const Layout& layout) const;
    void drawVerdict(QPainter& painter, const Layout& layout) const;
    [[nodiscard]] QColor outcomeColour(PlotOutcome outcome) const;
    void drawSeries(QPainter& painter, const Layout& layout, const PlotSeries& series) const;
    void drawMarkers(QPainter& painter, const Layout& layout) const;
    void drawLegend(QPainter& painter, const Layout& layout) const;
    void drawCursor(QPainter& painter, const Layout& layout) const;
    void drawUserMarkers(QPainter& painter, const Layout& layout, QSize size) const;
    void drawHarmonics(QPainter& painter, const Layout& layout) const;
    void drawLabels(QPainter& painter, const Layout& layout) const;
    void drawReferenceLines(QPainter& painter, const Layout& layout) const;
    /// The display or frequency line within a few pixels of @p position, or -1.
    [[nodiscard]] int referenceLineAt(const Layout& layout, QPointF position) const;
    void drawRadioBands(QPainter& painter, const Layout& layout) const;
    /// Where label @p index is drawn, in widget pixels.
    [[nodiscard]] QRectF labelRect(const Layout& layout, int index) const;
    /// The label under @p position, or -1.
    [[nodiscard]] int labelAt(const Layout& layout, QPointF position) const;
    /// The number of the user marker drawn at @p position, or 0.
    [[nodiscard]] int userMarkerAt(const Layout& layout, QPointF position) const;
    /// The measurement: the trace series, or else the first line series.
    [[nodiscard]] const PlotSeries* measurement() const;
    /// The trace named @p trace, shown and with points; the measurement for
    /// an empty name; nullptr when there is no such trace on the graph.
    [[nodiscard]] const PlotSeries* traceNamed(const QString& trace) const;
    /// The name of the trace drawn closest to @p position, within a few
    /// pixels of it -- empty for the measurement -- or none when none is.
    [[nodiscard]] std::optional<QString> traceNear(const Layout& layout, QPointF position) const;
    /// The overlays and the series; overlays first when drawing, so the
    /// measurement stays on top, and last in the legend.
    [[nodiscard]] std::vector<const PlotSeries*> allSeries(bool overlaysFirst) const;
    /// Frequency of the highest point of @p trace (empty: the measurement)
    /// within @p pixels of @p x.
    [[nodiscard]] double
    peakNear(const Layout& layout, double x, double pixels, const QString& trace = {}) const;

    void zoomFrequency(double factor, double anchorFrequency);

    std::vector<PlotSeries> m_series;
    QVector<PlotMarker> m_markers;
    QStringList m_settings;
    PlotVerdict m_verdict;
    QVector<PlotSeries> m_overlays;
    QVector<UserMarker> m_userMarkers;
    /// The trace chosen for new markers; empty for the measurement.
    QString m_markerTrace;
    std::optional<double> m_harmonics;
    bool m_radioBands{false};
    bool m_overload{false};
    QVector<PlotLabel> m_labels;
    QVector<PlotReferenceLine> m_referenceLines;
    int m_draggedLine{-1};
    /// The label being dragged, and where the drag grabbed it.
    int m_draggedLabel{-1};
    /// The number of the marker being dragged along the trace, or 0.
    int m_draggedMarker{0};
    QPointF m_labelGrab;
    std::optional<Scheme> m_scheme;
    QString m_amplitudeLabel{QStringLiteral("dBuV")};

    double m_frequencyStart{30e6};
    double m_frequencyStop{1e9};
    double m_amplitudeMinimum{0.0};
    double m_amplitudeMaximum{80.0};
    bool m_logarithmic{false};

    std::optional<QPointF> m_cursor;
    std::optional<QPoint> m_dragOrigin;
    /// Where a zoom box was started, and where its other corner is now.
    std::optional<QPointF> m_boxOrigin;
    QPointF m_boxCorner;
    double m_dragStartFrequency{0.0};
    double m_dragStopFrequency{0.0};
};

} // namespace peakemi::ui
