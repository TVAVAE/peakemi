#pragma once

#include <peakemi/core/NearFieldMap.h>
#include <peakemi/core/Trace.h>

#include <QDialog>

#include <optional>

class QDoubleSpinBox;
class QLabel;

namespace peakemi::ui {

class BoardView;

/// A near-field scan of a board: its photo, and at each spot the probe is
/// held over, the highest level live mode has read in the chosen band since
/// the last spot. Click the photo where the probe is to keep the reading
/// there; the map shows where the board radiates.
class NearFieldDialog : public QDialog
{
    Q_OBJECT

public:
    explicit NearFieldDialog(QWidget* parent = nullptr);

    void setMap(const NearFieldMap& map);

    [[nodiscard]] const NearFieldMap& map() const { return m_map; }

    void setBand(FrequencyRange band);

    /// A live sweep: its highest level in the band counts towards the next spot.
    void addSweep(const Trace& sweep);
    /// Keep the reading held so far at (@p x, @p y), 0..1 across the photo.
    bool addSpot(double x, double y);

    [[nodiscard]] std::optional<double> heldLevel() const { return m_held; }

    void loadPhoto(const QString& path);

signals:
    void mapChanged(const peakemi::NearFieldMap& map);

private:
    void changed();
    void showHeld();

    NearFieldMap m_map;
    std::optional<double> m_held;
    BoardView* m_view{nullptr};
    QDoubleSpinBox* m_start{nullptr};
    QDoubleSpinBox* m_stop{nullptr};
    QLabel* m_status{nullptr};
};

} // namespace peakemi::ui
