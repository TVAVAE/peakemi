#pragma once

#include <peakemi/core/Session.h>
#include <peakemi/core/Trace.h>
#include <peakemi/ui/IPlotBackend.h>

#include <QColor>
#include <QDockWidget>
#include <QString>
#include <QVector>

#include <optional>
#include <vector>

class QListWidget;
class QPushButton;

namespace peakemi::ui {

/// Reference traces and trace math, overlaid on the measurement.
///
/// Earlier measurements -- a session file or a trace exported as CSV -- or
/// the measurement on screen kept as it is now, are drawn under the live
/// trace for comparison: before and after a fix, L against N. Two traces can
/// be combined into a third: their worst case, their common floor, their
/// average, or their difference.
class TracesDock : public QDockWidget
{
    Q_OBJECT

public:
    explicit TracesDock(QWidget* parent = nullptr);

    /// The measurement on screen, offered for snapshots and as an operand.
    void setCurrentTrace(const std::optional<Trace>& trace);

    /// The accumulated maximum, separate from the latest live sweep.
    void setMaxHoldTrace(const std::optional<Trace>& trace);

    /// Load each of @p paths -- a session's last trace or a trace CSV -- as
    /// a reference; what cannot be read is listed in one warning.
    void loadReferenceFiles(const QStringList& paths);
    /// Add @p trace as a reference, e.g. from a file loaded elsewhere.
    void addReference(Trace trace, const QString& source);
    int upsertReference(Trace trace, const QString& source);
    void showDifferenceTo(int row);

    /// The visible references, as plot series in their own colours.
    [[nodiscard]] QVector<PlotSeries> overlaySeries() const;

    [[nodiscard]] int referenceCount() const { return static_cast<int>(m_entries.size()); }

    /// Every reference, in order, with its name, source, colour and tick:
    /// what the session saves.
    [[nodiscard]] std::vector<ReferenceTrace> references() const;
    /// Replace the references with @p references -- a session opened, or a
    /// new one -- without reporting it as a change.
    void setReferences(const std::vector<ReferenceTrace>& references);
    /// Rename the reference in @p row; an empty name is refused.
    bool renameReference(int row, const QString& name);

    /// The reference Live is shown against -- live minus it -- if one is chosen.
    [[nodiscard]] std::optional<Trace> differenceReference() const;
    [[nodiscard]] QString differenceName() const;

signals:
    void overlaysChanged();
    /// A reference was added, removed, renamed, shown or hidden: the session
    /// has changed.
    void referencesChanged();
    void statusMessage(const QString& message);
    /// Live minus a reference was switched on or off, or its reference changed.
    void liveDifferenceChanged();
    void resetMaxHoldRequested();
    void liveTraceVisibilityChanged(bool visible);

protected:
    /// Sessions and trace CSVs dropped on the panel become references.
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    struct Entry
    {
        Trace trace;
        QString source;
        QColor colour;
        bool visible{true};
    };

    void loadReferences();
    void keepCurrent();
    void keepMaxHold();
    void combine();
    void currentToField();
    void exportSelected();
    void removeSelected();
    void renameSelected();
    void showContextMenu(const QPoint& position);
    /// The references changed: redraw them, and tell the session.
    void changed();
    void toggleDifference(bool on);
    void refreshList();
    void updateEnabledState();
    [[nodiscard]] QColor nextColour() const;

    std::vector<Entry> m_entries;
    std::optional<Trace> m_current;
    std::optional<Trace> m_maxHold;
    bool m_updating{false};

    QListWidget* m_list{nullptr};
    QPushButton* m_keep{nullptr};
    QPushButton* m_keepMaxHold{nullptr};
    QPushButton* m_resetMaxHold{nullptr};
    QPushButton* m_math{nullptr};
    QPushButton* m_field{nullptr};
    QPushButton* m_export{nullptr};
    QPushButton* m_remove{nullptr};
    QPushButton* m_difference{nullptr};
    /// The entry Live is shown against.
    std::optional<std::size_t> m_differenceRow;
};

} // namespace peakemi::ui
