#pragma once

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QTableWidget;

namespace peakemi::ui {

/// The sums of an EMC bench at hand: a level in every unit, a limit or a
/// reading taken to another distance, and a reading turned into a field
/// strength through an antenna or a current through a probe.
class CalculatorDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CalculatorDialog(QWidget* parent = nullptr);

private:
    void updateLevels();
    void updateDistance();
    void updateTransducer();
    void updateCableField();

    QDoubleSpinBox* m_level{nullptr};
    QComboBox* m_unit{nullptr};
    QDoubleSpinBox* m_impedance{nullptr};
    QTableWidget* m_levels{nullptr};

    QDoubleSpinBox* m_distanceLevel{nullptr};
    QDoubleSpinBox* m_fromMetres{nullptr};
    QDoubleSpinBox* m_toMetres{nullptr};
    QLabel* m_distanceResult{nullptr};

    QDoubleSpinBox* m_reading{nullptr};
    QDoubleSpinBox* m_antennaFactor{nullptr};
    QDoubleSpinBox* m_transferImpedance{nullptr};
    QDoubleSpinBox* m_cableLoss{nullptr};
    QLabel* m_transducerResult{nullptr};

    QDoubleSpinBox* m_cableCurrent{nullptr};
    QDoubleSpinBox* m_cableFrequency{nullptr};
    QDoubleSpinBox* m_cableLength{nullptr};
    QDoubleSpinBox* m_cableDistance{nullptr};
    QCheckBox* m_cableGround{nullptr};
    QLabel* m_cableResult{nullptr};
};

} // namespace peakemi::ui
