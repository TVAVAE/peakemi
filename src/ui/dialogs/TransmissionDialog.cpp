#include <peakemi/core/LimitLineIo.h>
#include <peakemi/core/Transmission.h>
#include <peakemi/ui/PainterPlotBackend.h>
#include <peakemi/ui/RunController.h>
#include <peakemi/ui/TransmissionDialog.h>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <cmath>

namespace peakemi::ui {

TransmissionDialog::TransmissionDialog(RunController* controller,
                                       const RunConfiguration& config,
                                       const std::optional<TestSetup>& setup,
                                       AmplitudeUnit unit,
                                       QWidget* parent)
    : QDialog{parent}
    , m_controller{controller}
    , m_unit{unit}
{
    setObjectName(QStringLiteral("transmissionDialog"));
    setWindowTitle(tr("Measure a cable or attenuator"));
    resize(720, 640);
    auto* layout = new QVBoxLayout{this};

    auto* partGroup = new QGroupBox{tr("The part"), this};
    auto* partForm = new QFormLayout{partGroup};
    m_name = new QLineEdit{tr("RF cable"), partGroup};
    m_kind = new QComboBox{partGroup};
    m_kind->addItem(tr("Cable loss"), static_cast<int>(CorrectionKind::CableLoss));
    m_kind->addItem(tr("Attenuator or limiter"), static_cast<int>(CorrectionKind::Attenuator));
    m_kind->addItem(tr("Other loss"), static_cast<int>(CorrectionKind::Other));
    partForm->addRow(tr("Name"), m_name);
    partForm->addRow(tr("Kind"), m_kind);
    layout->addWidget(partGroup);

    auto* sweepGroup = new QGroupBox{tr("Sweep"), this};
    auto* sweepForm = new QFormLayout{sweepGroup};
    const auto megahertzBox = [sweepGroup](double value) {
        auto* box = new QDoubleSpinBox{sweepGroup};
        box->setRange(0.009, 40000.0);
        box->setDecimals(3);
        box->setSuffix(tr(" MHz"));
        box->setValue(value);
        return box;
    };
    m_start = megahertzBox(toMegahertz(config.span.start));
    m_stop = megahertzBox(toMegahertz(config.span.stop));
    m_points = new QSpinBox{sweepGroup};
    m_points->setRange(101, 40001);
    m_points->setValue(1001);
    m_level = new QDoubleSpinBox{sweepGroup};
    m_level->setRange(-40.0, 0.0);
    m_level->setValue(-10.0);
    m_level->setSuffix(tr(" dBm"));
    m_level->setToolTip(tr("The generator's level; the analyzer's reference level is set 10 dB "
                           "above it"));
    sweepForm->addRow(tr("Start"), m_start);
    sweepForm->addRow(tr("Stop"), m_stop);
    sweepForm->addRow(tr("Points"), m_points);
    sweepForm->addRow(tr("Generator level"), m_level);
    layout->addWidget(sweepGroup);

    auto* steps = new QHBoxLayout;
    m_throughButton = new QPushButton{tr("1. Measure the through"), this};
    m_throughButton->setObjectName(QStringLiteral("measureThrough"));
    m_throughButton->setToolTip(tr("The generator output connected straight to the RF input, with "
                                   "the adapters the part will need"));
    m_partButton = new QPushButton{tr("2. Measure with the part"), this};
    m_partButton->setObjectName(QStringLiteral("measurePart"));
    m_partButton->setToolTip(tr("The part inserted between the generator and the input"));
    m_partButton->setEnabled(false);
    steps->addWidget(m_throughButton);
    steps->addWidget(m_partButton);
    layout->addLayout(steps);
    m_status = new QLabel{tr("Connect the tracking generator output straight to the RF input, "
                             "then measure the through."),
                          this};
    m_status->setObjectName(QStringLiteral("transmissionStatus"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    m_plot = new PainterPlotBackend{this};
    m_plot->setMinimumHeight(220);
    m_plot->setAmplitudeLabel(tr("Loss dB"));
    layout->addWidget(m_plot, 1);

    auto* result = new QHBoxLayout;
    m_device = new QComboBox{this};
    m_device->setObjectName(QStringLiteral("transmissionDevice"));
    if (setup) {
        for (int i = 0; i < static_cast<int>(setup->devices.size()); ++i) {
            const auto& device = setup->devices[static_cast<std::size_t>(i)];
            m_device->addItem(QString::fromStdString(device.equipment.role) +
                                  (device.equipment.model.empty()
                                       ? QString{}
                                       : QStringLiteral(" · %1").arg(
                                             QString::fromStdString(device.equipment.model))),
                              i);
        }
    }
    m_apply = new QPushButton{tr("Put on the set-up's device"), this};
    m_apply->setObjectName(QStringLiteral("applyTransmission"));
    m_apply->setEnabled(false);
    m_apply->setVisible(m_device->count() > 0);
    m_device->setVisible(m_device->count() > 0);
    m_save = new QPushButton{tr("Save as a file…"), this};
    m_save->setEnabled(false);
    result->addWidget(m_device, 1);
    result->addWidget(m_apply);
    result->addWidget(m_save);
    layout->addLayout(result);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    layout->addWidget(buttons);

    connect(m_throughButton, &QPushButton::clicked, this, [this] { measure(true); });
    connect(m_partButton, &QPushButton::clicked, this, [this] { measure(false); });
    connect(m_save, &QPushButton::clicked, this, &TransmissionDialog::saveFile);
    connect(m_apply, &QPushButton::clicked, this, [this] {
        const auto table = m_table;
        if (table) {
            emit correctionForDevice(*table, m_device->currentData().toInt());
            m_status->setText(
                tr("'%1' is on the set-up's %2 now.")
                    .arg(QString::fromStdString(table->name), m_device->currentText()));
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(
        m_controller, &RunController::transmissionMeasured, this, [this](const TracePtr& trace) {
            if (m_waiting && trace) {
                received(*trace);
            }
        });
    connect(m_controller, &RunController::transmissionFailed, this, [this](const QString& reason) {
        if (!m_waiting) {
            return;
        }
        m_waiting = false;
        m_throughButton->setEnabled(true);
        m_partButton->setEnabled(m_through.has_value());
        m_status->setText(tr("The sweep failed: %1").arg(reason));
    });
}

void TransmissionDialog::measure(bool through)
{
    SweepParams params;
    params.span = FrequencyRange{megahertz(m_start->value()), megahertz(m_stop->value())};
    if (!params.span.isValid()) {
        m_status->setText(tr("The stop frequency has to be above the start."));
        return;
    }
    params.points = m_points->value();
    params.rbw = params.span.width() > megahertz(100) ? kilohertz(100) : kilohertz(10);
    params.detector = Detector::Peak;
    // 10 dB above the generator, in the analyzer's own unit.
    const double offset = m_unit == AmplitudeUnit::dBm ? 0.0 : 107.0;
    params.refLevel = decibel(m_level->value() + 10.0 + offset);
    params.automaticAttenuation = true;
    m_measuringThrough = through;
    m_waiting = true;
    m_throughButton->setEnabled(false);
    m_partButton->setEnabled(false);
    m_status->setText(through ? tr("Measuring the through…") : tr("Measuring with the part…"));
    m_controller->measureTransmission(params, m_level->value());
}

void TransmissionDialog::received(const Trace& trace)
{
    m_waiting = false;
    m_throughButton->setEnabled(true);
    if (m_measuringThrough) {
        m_through = trace;
        m_withPart.reset();
        m_table.reset();
        m_partButton->setEnabled(true);
        m_apply->setEnabled(false);
        m_save->setEnabled(false);
        m_status->setText(tr("Through measured. Insert the part between the generator and the "
                             "input, then measure with it."));
        return;
    }
    m_withPart = trace;
    m_partButton->setEnabled(true);
    showLoss();
}

void TransmissionDialog::showLoss()
{
    if (!m_through || !m_withPart) {
        return;
    }
    auto table = lossFromTransmission(*m_through,
                                      *m_withPart,
                                      m_name->text().trimmed().toStdString(),
                                      static_cast<CorrectionKind>(m_kind->currentData().toInt()));
    if (!table) {
        m_status->setText(QString::fromStdString(table.error().message()));
        return;
    }
    const CorrectionTable& measured = *table;
    PlotSeries loss;
    loss.id = QStringLiteral("trace:live");
    loss.label = tr("Loss");
    loss.role = PlotRole::Trace;
    loss.colour = QColor{0x1A, 0x73, 0xE8};
    for (const auto& [frequency, value] : measured.points) {
        loss.points.append(QPointF{static_cast<double>(frequency.value()), value});
    }
    m_plot->setSeries(loss);
    m_plot->setFrequencyRange(
        FrequencyRange{measured.points.front().first, measured.points.back().first});
    m_plot->autoScale();
    const auto& lowest = measured.points.front();
    const auto& highest = measured.points.back();
    m_status->setText(tr("'%1' loses %2 dB at %3 MHz and %4 dB at %5 MHz.")
                          .arg(QString::fromStdString(measured.name))
                          .arg(lowest.second, 0, 'f', 2)
                          .arg(toMegahertz(lowest.first), 0, 'g', 6)
                          .arg(highest.second, 0, 'f', 2)
                          .arg(toMegahertz(highest.first), 0, 'g', 6));
    m_table = measured;
    m_apply->setEnabled(m_device->count() > 0);
    m_save->setEnabled(true);
}

void TransmissionDialog::saveFile()
{
    const auto table = m_table;
    if (!table) {
        return;
    }
    const auto path =
        QFileDialog::getSaveFileName(this,
                                     tr("Save the correction table"),
                                     QString::fromStdString(table->name) + QStringLiteral(".csv"),
                                     tr("Correction tables (*.csv *.json)"));
    if (path.isEmpty()) {
        return;
    }
    if (auto status = correction_io::save(*table, path); !status) {
        QMessageBox::warning(this, windowTitle(), QString::fromStdString(status.error().message()));
        return;
    }
    m_status->setText(tr("Saved to %1.").arg(path));
}

} // namespace peakemi::ui
