#pragma once

#include <peakemi/core/CorrectionTable.h>
#include <peakemi/core/RunConfiguration.h>
#include <peakemi/core/TestSetup.h>
#include <peakemi/core/Trace.h>

#include <QDialog>

#include <optional>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace peakemi::ui {

class PainterPlotBackend;
class RunController;

/// A cable, attenuator or limiter measured with the analyzer's tracking
/// generator, in two steps: the generator straight to the input, then the
/// part in between. What the part loses becomes a correction table, saved
/// as a file or put on a device of the set-up.
class TransmissionDialog : public QDialog
{
    Q_OBJECT

public:
    TransmissionDialog(RunController* controller,
                       const RunConfiguration& config,
                       const std::optional<TestSetup>& setup,
                       AmplitudeUnit unit,
                       QWidget* parent = nullptr);

    [[nodiscard]] const std::optional<CorrectionTable>& correction() const { return m_table; }

signals:
    /// The table, for device @p device of the set-up.
    void correctionForDevice(const peakemi::CorrectionTable& table, int device);

private:
    void measure(bool through);
    void received(const Trace& trace);
    void showLoss();
    void saveFile();

    RunController* m_controller{nullptr};
    AmplitudeUnit m_unit;
    bool m_measuringThrough{false};
    bool m_waiting{false};
    std::optional<Trace> m_through;
    std::optional<Trace> m_withPart;
    std::optional<CorrectionTable> m_table;

    QLineEdit* m_name{nullptr};
    QComboBox* m_kind{nullptr};
    QDoubleSpinBox* m_start{nullptr};
    QDoubleSpinBox* m_stop{nullptr};
    QSpinBox* m_points{nullptr};
    QDoubleSpinBox* m_level{nullptr};
    QPushButton* m_throughButton{nullptr};
    QPushButton* m_partButton{nullptr};
    QLabel* m_status{nullptr};
    PainterPlotBackend* m_plot{nullptr};
    QComboBox* m_device{nullptr};
    QPushButton* m_apply{nullptr};
    QPushButton* m_save{nullptr};
};

} // namespace peakemi::ui
