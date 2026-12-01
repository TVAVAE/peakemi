#pragma once

#include <peakemi/core/Capabilities.h>
#include <peakemi/core/RunConfiguration.h>
#include <peakemi/core/SweepParams.h>

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;

namespace peakemi::ui {

/// The connected analyzer, and under it its settings for the scan as an
/// analyzer's front panel has them: span, bandwidths, detector, levels,
/// sweep time and points. A value typed or picked here is the run's at once,
/// and in Live the analyzer's from the next sweep.
///
/// Beside each field, after a sweep, what the analyzer actually set -- what
/// "auto" chose, or what it made of a value it does not take -- marked when it
/// is not what was asked for.
class AnalyzerPanel : public QWidget
{
    Q_OBJECT

public:
    explicit AnalyzerPanel(QWidget* parent = nullptr);

    /// What the connected analyzer offers: its bandwidths, attenuation steps,
    /// preamplifier. Without one, the usual values.
    void setCapabilities(const Capabilities& capabilities);
    /// Show @p config's scan settings; emits nothing.
    void setConfiguration(const RunConfiguration& config);
    /// @p base with this panel's settings in it.
    [[nodiscard]] RunConfiguration applyTo(RunConfiguration base) const;

    /// What the analyzer set, beside what was asked; clears with the next edit.
    void showReadBack(const SweepParams& requested, const SweepParams& applied);
    void clearReadBack();

    /// The analyzer it sets: its name and address, or not connected.
    void setDevice(const QString& name, const QString& address);

signals:
    /// A setting was changed here.
    void edited();

private:
    [[nodiscard]] QLabel* readBackLabel();
    void setReadBack(QLabel* label, const QString& applied, bool differs);

    QLabel* m_device{nullptr};
    QLabel* m_address{nullptr};
    QDoubleSpinBox* m_start{nullptr};
    QDoubleSpinBox* m_stop{nullptr};
    QComboBox* m_rbw{nullptr};
    QComboBox* m_vbw{nullptr};
    QComboBox* m_detector{nullptr};
    QDoubleSpinBox* m_refLevel{nullptr};
    QComboBox* m_attenuation{nullptr};
    QCheckBox* m_preamp{nullptr};
    QSpinBox* m_sweepTime{nullptr};
    QSpinBox* m_points{nullptr};

    QLabel* m_rbwApplied{nullptr};
    QLabel* m_vbwApplied{nullptr};
    QLabel* m_refApplied{nullptr};
    QLabel* m_attApplied{nullptr};
    QLabel* m_sweepApplied{nullptr};
    QLabel* m_pointsApplied{nullptr};
    bool m_updating{false};
};

} // namespace peakemi::ui
