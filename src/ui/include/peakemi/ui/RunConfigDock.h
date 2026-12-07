#pragma once

#include <peakemi/core/Capabilities.h>
#include <peakemi/core/RunConfiguration.h>

#include <QDockWidget>

class QCheckBox;
class QComboBox;
class QTableWidget;
class QDoubleSpinBox;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QSpinBox;

namespace peakemi::ui {

/// Editor for the run configuration (architecture.md 7): span, bandwidths,
/// detectors, thresholds, limit sets, corrections and dwell.
class RunConfigDock : public QDockWidget
{
    Q_OBJECT

public:
    explicit RunConfigDock(QWidget* parent = nullptr);

    [[nodiscard]] RunConfiguration configuration() const;
    void setConfiguration(const RunConfiguration& config);

    /// Narrows the editable ranges to what the connected instrument supports,
    /// so an impossible configuration cannot be entered in the first place
    /// (FR-HAL-3).
    void applyCapabilities(const Capabilities& capabilities);

    void setEditingEnabled(bool enabled);

    /// @p limit listed and ticked; one of the same name is replaced.
    void addLimitLine(LimitLine limit);

signals:
    void configurationChanged();

private slots:
    void importLimitLine();
    void importCorrectionTable();
    void removeSelectedCorrection();
    void newLimitLine();
    void editLimitLine();
    void newCorrectionTable();
    void editCorrectionTable();

private:
    void buildWidgets();
    void showSegments();
    void readSegmentRow(int row);
    void populateLimitCatalogue();
    [[nodiscard]] std::vector<LimitLine> selectedLimits() const;

    QDoubleSpinBox* m_startFrequency{nullptr};
    QDoubleSpinBox* m_stopFrequency{nullptr};
    QSpinBox* m_points{nullptr};
    QComboBox* m_phase1Detector{nullptr};
    QComboBox* m_resolutionBandwidth{nullptr};
    QDoubleSpinBox* m_refLevel{nullptr};
    QCheckBox* m_preamp{nullptr};

    QDoubleSpinBox* m_peakThreshold{nullptr};
    QDoubleSpinBox* m_prominence{nullptr};
    QDoubleSpinBox* m_minimumSpacing{nullptr};
    QSpinBox* m_maximumPeaks{nullptr};

    QComboBox* m_verificationDetector{nullptr};
    QSpinBox* m_dwellTime{nullptr};
    QDoubleSpinBox* m_verificationSpan{nullptr};
    QSpinBox* m_passes{nullptr};
    QDoubleSpinBox* m_marginalThreshold{nullptr};

    QPlainTextEdit* m_startCommands{nullptr};
    QPlainTextEdit* m_stopCommands{nullptr};

    QListWidget* m_limits{nullptr};
    QListWidget* m_corrections{nullptr};
    std::vector<LimitLine> m_availableLimits;
    std::vector<SweepSegment> m_segments;
    /// The configuration last set: what this panel shows no field for -- the
    /// video bandwidth, the attenuation, the scan's sweep time -- is kept from it.
    RunConfiguration m_base;
    QTableWidget* m_segmentTable{nullptr};
    QDoubleSpinBox* m_labUncertainty{nullptr};
    QCheckBox* m_stopOnOverload{nullptr};
    QComboBox* m_commandDevice{nullptr};
    QLineEdit* m_commandAddress{nullptr};
    QSpinBox* m_commandSetting{nullptr};
    QComboBox* m_commandTerminator{nullptr};
    std::vector<CorrectionTable> m_correctionTables;
};

} // namespace peakemi::ui
