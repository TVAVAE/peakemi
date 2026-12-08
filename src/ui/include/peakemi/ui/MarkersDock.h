#pragma once

#include <QColor>
#include <QDockWidget>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

class QComboBox;
class QMenu;
class QTableWidget;
class QPushButton;

namespace peakemi::ui {

/// The markers on the graph as a table: where each one is, what it reads,
/// how far it is from M1 and from the limit, and a note. Its frequency can be
/// typed, its note written; in Live it follows every sweep.
class MarkersDock : public QDockWidget
{
    Q_OBJECT

public:
    struct Row
    {
        int number{1};
        double frequencyHz{0.0};
        double level{0.0}; ///< NaN: nothing measured there
        QString unit;
        /// Level above (negative) or below (positive) the nearest limit.
        std::optional<double> marginDb;
        QString note;
        QColor colour; ///< as the marker is drawn
        /// The trace it reads, by name; empty for the measurement.
        QString trace;
    };

    /// A trace a marker can read.
    struct TraceChoice
    {
        QString name;  ///< as markers keep it; empty for the measurement
        QString label; ///< as the legend shows it
        QColor colour; ///< as it is drawn
    };

    explicit MarkersDock(QWidget* parent = nullptr);

    /// Shown as they are now; skipped while a cell is being edited, so a
    /// sweep never takes a number out from under the keyboard.
    void setRows(const QVector<Row>& rows);
    [[nodiscard]] int rowCount() const;
    /// Select marker @p number, as the one the peak keys move.
    void selectMarker(int number);
    /// The traces a marker can read -- the measurement, the references --
    /// and @p markerTrace, the one new markers go on.
    void setTraceChoices(const QVector<TraceChoice>& choices, const QString& markerTrace);

signals:
    void frequencyEdited(int number, double frequencyHz);
    void noteEdited(int number, const QString& note);
    void addRequested();
    void removeRequested(int number);
    void clearRequested();
    /// The analyzer's peak keys on marker @p number: 0 peak search, 1 the
    /// next lower peak, 2 the next peak left, 3 the next peak right.
    void peakRequested(int number, int step);
    /// M1 to M6 on the highest peaks in view.
    void markHighestRequested();
    /// The marker selected in the table, which the peak keys move.
    void activeMarkerChanged(int number);
    /// The user asked to choose marker @p number's colour.
    void colourRequested(int number);
    /// Marker @p number is to read the trace named @p trace; empty for the
    /// measurement.
    void traceChosen(int number, const QString& trace);
    /// New markers, and the peak keys for a marker not placed yet, are to go
    /// on the trace named @p trace; empty for the measurement.
    void markerTraceChosen(const QString& trace);

private:
    void onCellChanged(int row, int column);
    /// The traces to choose from for the selected marker, its own ticked.
    void fillTraceMenu();
    [[nodiscard]] int selectedNumber() const;

    QTableWidget* m_table{nullptr};
    QPushButton* m_remove{nullptr};
    QPushButton* m_clear{nullptr};
    QPushButton* m_colour{nullptr};
    QPushButton* m_trace{nullptr};
    QMenu* m_traceMenu{nullptr};
    QVector<TraceChoice> m_traceChoices;
    QComboBox* m_markerTrace{nullptr};
    QVector<QPushButton*> m_peakButtons;
    QVector<Row> m_rows;
    bool m_filling{false};
};

} // namespace peakemi::ui
