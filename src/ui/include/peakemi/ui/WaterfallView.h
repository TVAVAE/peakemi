#pragma once

#include <peakemi/core/Trace.h>

#include <QElapsedTimer>
#include <QImage>
#include <QWidget>

#include <deque>
#include <vector>

namespace peakemi::ui {

/// Level over frequency and time: each live sweep a row, the newest at the
/// top, coloured from the quietest to the loudest level seen. An emission
/// that comes and goes -- a burst every few seconds, a regulator that only
/// switches under load -- shows as a broken line where a max-hold would only
/// show its peak.
class WaterfallView : public QWidget
{
    Q_OBJECT

public:
    explicit WaterfallView(QWidget* parent = nullptr);

    /// How many sweeps it keeps; the oldest goes when a new one comes.
    static constexpr int MaximumRows = 400;

    void addSweep(const Trace& sweep);
    void clear();

    [[nodiscard]] int rowCount() const { return static_cast<int>(m_rows.size()); }

    /// The colour a level is drawn in, between the quietest and the loudest.
    [[nodiscard]] QColor colourFor(double level) const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    struct Row
    {
        std::vector<double> levels;
        qint64 atMs{};
    };

    void rebuildImage();
    [[nodiscard]] QRectF imageArea() const;

    std::deque<Row> m_rows;
    Hertz m_start{};
    Hertz m_stop{};
    std::vector<Hertz> m_frequencies; ///< of every column, as the sweeps were made
    QString m_unit;
    double m_low{0.0};
    double m_high{1.0};
    QImage m_image;
    QElapsedTimer m_clock;
};

} // namespace peakemi::ui
