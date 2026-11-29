#include <peakemi/core/EmcCalculator.h>
#include <peakemi/ui/CalculatorDialog.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>

#include <array>
#include <cmath>

namespace peakemi::ui {
namespace {

constexpr std::array AllUnits{calc::LevelUnit::dBm,
                              calc::LevelUnit::dBuV,
                              calc::LevelUnit::dBuA,
                              calc::LevelUnit::Watt,
                              calc::LevelUnit::Milliwatt,
                              calc::LevelUnit::Volt,
                              calc::LevelUnit::Millivolt,
                              calc::LevelUnit::Microvolt};

[[nodiscard]] QString unitName(calc::LevelUnit unit)
{
    const auto name = calc::levelUnitName(unit);
    return QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()));
}

[[nodiscard]] bool logarithmic(calc::LevelUnit unit)
{
    return unit == calc::LevelUnit::dBm || unit == calc::LevelUnit::dBuV ||
           unit == calc::LevelUnit::dBuA;
}

[[nodiscard]] QDoubleSpinBox* spin(QWidget* parent,
                                   double minimum,
                                   double maximum,
                                   double value,
                                   const QString& suffix,
                                   int decimals = 2)
{
    auto* box = new QDoubleSpinBox{parent};
    box->setRange(minimum, maximum);
    box->setDecimals(decimals);
    box->setValue(value);
    box->setSuffix(suffix);
    box->setAccelerated(true);
    return box;
}

} // namespace

CalculatorDialog::CalculatorDialog(QWidget* parent) : QDialog{parent}
{
    setObjectName(QStringLiteral("calculatorDialog"));
    setWindowTitle(tr("EMC calculator"));
    auto* layout = new QVBoxLayout{this};

    // --- A level in every unit ----------------------------------------------
    auto* levelGroup = new QGroupBox{tr("Level"), this};
    auto* levelLayout = new QVBoxLayout{levelGroup};
    auto* levelRow = new QHBoxLayout;
    m_level = spin(levelGroup, -1e9, 1e9, 0.0, QString{}, 6);
    m_level->setObjectName(QStringLiteral("calculatorLevel"));
    m_unit = new QComboBox{levelGroup};
    m_unit->setObjectName(QStringLiteral("calculatorUnit"));
    for (const auto unit : AllUnits) {
        m_unit->addItem(unitName(unit), static_cast<int>(unit));
    }
    m_impedance = spin(levelGroup, 0.001, 1e6, 50.0, tr(" Ω"), 1);
    m_impedance->setToolTip(tr("The impedance the level is across: 50 Ω at an analyzer input"));
    levelRow->addWidget(m_level, 1);
    levelRow->addWidget(m_unit);
    levelRow->addWidget(new QLabel{tr("across"), levelGroup});
    levelRow->addWidget(m_impedance);
    levelLayout->addLayout(levelRow);
    m_levels = new QTableWidget{static_cast<int>(AllUnits.size()), 1, levelGroup};
    m_levels->setObjectName(QStringLiteral("calculatorLevels"));
    m_levels->horizontalHeader()->setVisible(false);
    m_levels->horizontalHeader()->setStretchLastSection(true);
    m_levels->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (int row = 0; row < static_cast<int>(AllUnits.size()); ++row) {
        m_levels->setVerticalHeaderItem(
            row, new QTableWidgetItem{unitName(AllUnits[static_cast<std::size_t>(row)])});
        m_levels->setItem(row, 0, new QTableWidgetItem);
    }
    m_levels->setMinimumHeight(m_levels->verticalHeader()->length() + 4);
    levelLayout->addWidget(m_levels);
    layout->addWidget(levelGroup);

    // --- Another distance ---------------------------------------------------
    auto* distanceGroup = new QGroupBox{tr("Measurement distance"), this};
    distanceGroup->setToolTip(tr("A field strength at another distance, falling off at 20 dB "
                                 "a decade in the far field: a 10 m limit at 3 m is 10.5 dB "
                                 "higher"));
    auto* distanceForm = new QFormLayout{distanceGroup};
    m_distanceLevel = spin(distanceGroup, -200.0, 300.0, 30.0, tr(" dBµV/m"));
    m_fromMetres = spin(distanceGroup, 0.01, 1000.0, 10.0, tr(" m"));
    m_toMetres = spin(distanceGroup, 0.01, 1000.0, 3.0, tr(" m"));
    m_distanceResult = new QLabel{distanceGroup};
    m_distanceResult->setObjectName(QStringLiteral("calculatorDistance"));
    m_distanceResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    distanceForm->addRow(tr("Level"), m_distanceLevel);
    distanceForm->addRow(tr("Measured or set at"), m_fromMetres);
    distanceForm->addRow(tr("Wanted at"), m_toMetres);
    distanceForm->addRow(tr("Result"), m_distanceResult);
    layout->addWidget(distanceGroup);

    // --- Through a transducer -----------------------------------------------
    auto* transducerGroup = new QGroupBox{tr("Antenna or current probe"), this};
    auto* transducerForm = new QFormLayout{transducerGroup};
    m_reading = spin(transducerGroup, -200.0, 300.0, 40.0, tr(" dBµV"));
    m_antennaFactor = spin(transducerGroup, -100.0, 100.0, 15.0, tr(" dB/m"));
    m_transferImpedance = spin(transducerGroup, -100.0, 100.0, 0.0, tr(" dBΩ"));
    m_cableLoss = spin(transducerGroup, -100.0, 100.0, 1.0, tr(" dB"));
    m_transducerResult = new QLabel{transducerGroup};
    m_transducerResult->setObjectName(QStringLiteral("calculatorTransducer"));
    m_transducerResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    transducerForm->addRow(tr("Analyzer reading"), m_reading);
    transducerForm->addRow(tr("Antenna factor"), m_antennaFactor);
    transducerForm->addRow(tr("Probe transfer impedance"), m_transferImpedance);
    transducerForm->addRow(tr("Cable loss"), m_cableLoss);
    transducerForm->addRow(tr("Result"), m_transducerResult);
    layout->addWidget(transducerGroup);

    // --- A cable's common-mode current as a field ------------------------------
    auto* cableGroup = new QGroupBox{tr("Cable current to field strength"), this};
    cableGroup->setToolTip(
        tr("The field a cable radiates from its common-mode current, taken as a short dipole "
           "seen broadside: E = 1.257e-6 x f x I x L / d. A cable longer than half a "
           "wavelength counts as half a wavelength. An estimate, not a measurement."));
    auto* cableForm = new QFormLayout{cableGroup};
    m_cableCurrent = spin(cableGroup, -100.0, 200.0, 20.0, tr(" dBµA"));
    m_cableFrequency = spin(cableGroup, 0.001, 10000.0, 100.0, tr(" MHz"), 3);
    m_cableLength = spin(cableGroup, 0.01, 100.0, 1.0, tr(" m"));
    m_cableDistance = spin(cableGroup, 0.1, 100.0, 3.0, tr(" m"));
    m_cableGround = new QCheckBox{tr("Over a ground plane (+6 dB)"), cableGroup};
    m_cableResult = new QLabel{cableGroup};
    m_cableResult->setObjectName(QStringLiteral("calculatorCableField"));
    m_cableResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_cableResult->setWordWrap(true);
    cableForm->addRow(tr("Common-mode current"), m_cableCurrent);
    cableForm->addRow(tr("Frequency"), m_cableFrequency);
    cableForm->addRow(tr("Cable length"), m_cableLength);
    cableForm->addRow(tr("Distance"), m_cableDistance);
    cableForm->addRow(QString{}, m_cableGround);
    cableForm->addRow(tr("Result"), m_cableResult);
    layout->addWidget(cableGroup);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    for (auto* box : {m_level, m_impedance}) {
        connect(box, &QDoubleSpinBox::valueChanged, this, &CalculatorDialog::updateLevels);
    }
    connect(m_unit, &QComboBox::currentIndexChanged, this, &CalculatorDialog::updateLevels);
    for (auto* box : {m_distanceLevel, m_fromMetres, m_toMetres}) {
        connect(box, &QDoubleSpinBox::valueChanged, this, &CalculatorDialog::updateDistance);
    }
    for (auto* box : {m_reading, m_antennaFactor, m_transferImpedance, m_cableLoss}) {
        connect(box, &QDoubleSpinBox::valueChanged, this, &CalculatorDialog::updateTransducer);
    }
    m_unit->setCurrentIndex(1);
    updateLevels();
    updateDistance();
    updateTransducer();
    for (auto* box : {m_cableCurrent, m_cableFrequency, m_cableLength, m_cableDistance}) {
        connect(box, &QDoubleSpinBox::valueChanged, this, &CalculatorDialog::updateCableField);
    }
    connect(m_cableGround, &QCheckBox::toggled, this, &CalculatorDialog::updateCableField);
    updateCableField();
}

void CalculatorDialog::updateCableField()
{
    const double frequency = m_cableFrequency->value() * 1e6;
    const double field = calc::commonModeField(m_cableCurrent->value(),
                                               frequency,
                                               m_cableLength->value(),
                                               m_cableDistance->value(),
                                               m_cableGround->isChecked());
    const double halfWavelength = 299792458.0 / frequency / 2.0;
    QString text = tr("%1 dBµV/m at %2 m").arg(field, 0, 'f', 2).arg(m_cableDistance->value());
    if (m_cableLength->value() > halfWavelength) {
        text += tr("\nThe cable is longer than half a wavelength (%1 m) and counted as that.")
                    .arg(halfWavelength, 0, 'f', 2);
    }
    m_cableResult->setText(text);
}

void CalculatorDialog::updateLevels()
{
    const auto from = static_cast<calc::LevelUnit>(m_unit->currentData().toInt());
    const double ohms = m_impedance->value();
    for (int row = 0; row < static_cast<int>(AllUnits.size()); ++row) {
        const auto unit = AllUnits[static_cast<std::size_t>(row)];
        const double value = calc::convert(m_level->value(), from, unit, ohms);
        QString text;
        if (!std::isfinite(value)) {
            text = QStringLiteral("—");
        } else if (logarithmic(unit)) {
            text = QStringLiteral("%1 %2").arg(value, 0, 'f', 2).arg(unitName(unit));
        } else {
            text = QStringLiteral("%1 %2").arg(value, 0, 'g', 5).arg(unitName(unit));
        }
        m_levels->item(row, 0)->setText(text);
    }
}

void CalculatorDialog::updateDistance()
{
    const double level =
        calc::scaleDistance(m_distanceLevel->value(), m_fromMetres->value(), m_toMetres->value());
    m_distanceResult->setText(
        tr("%1 dBµV/m at %2 m (%3%4 dB)")
            .arg(level, 0, 'f', 2)
            .arg(m_toMetres->value(), 0, 'g', 4)
            .arg(level >= m_distanceLevel->value() ? QStringLiteral("+") : QString{})
            .arg(level - m_distanceLevel->value(), 0, 'f', 2));
}

void CalculatorDialog::updateTransducer()
{
    const double field =
        calc::fieldStrength(m_reading->value(), m_antennaFactor->value(), m_cableLoss->value());
    const double current =
        calc::probeCurrent(m_reading->value(), m_transferImpedance->value(), m_cableLoss->value());
    m_transducerResult->setText(tr("Field strength %1 dBµV/m\nCurrent %2 dBµA")
                                    .arg(field, 0, 'f', 2)
                                    .arg(current, 0, 'f', 2));
}

} // namespace peakemi::ui
