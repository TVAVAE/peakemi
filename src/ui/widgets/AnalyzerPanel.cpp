#include <peakemi/ui/AnalyzerPanel.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>

#include <algorithm>
#include <cmath>
#include <utility>

namespace peakemi::ui {
namespace {

[[nodiscard]] QString bandwidthText(Hertz bandwidth)
{
    const auto value = static_cast<double>(bandwidth.value());
    if (value >= 1e6) {
        return AnalyzerPanel::tr("%1 MHz").arg(value / 1e6, 0, 'g', 4);
    }
    if (value >= 1e3) {
        return AnalyzerPanel::tr("%1 kHz").arg(value / 1e3, 0, 'g', 4);
    }
    return AnalyzerPanel::tr("%1 Hz").arg(value, 0, 'g', 4);
}

[[nodiscard]] QString detectorText(Detector detector)
{
    switch (detector) {
        case Detector::Peak:
            return AnalyzerPanel::tr("Peak");
        case Detector::QuasiPeak:
            return AnalyzerPanel::tr("Quasi-peak");
        case Detector::Average:
            return AnalyzerPanel::tr("Average");
        case Detector::Rms:
            return AnalyzerPanel::tr("RMS");
        case Detector::Sample:
            return AnalyzerPanel::tr("Sample");
    }
    return {};
}

/// A field in the form, with what the analyzer set beside it.
void addField(QFormLayout* form, const QString& name, QWidget* field, QLabel* applied = nullptr)
{
    if (applied == nullptr) {
        form->addRow(name, field);
        return;
    }
    auto* row = new QHBoxLayout;
    row->setSpacing(6);
    row->addWidget(field, 1);
    row->addWidget(applied);
    form->addRow(name, row);
}

} // namespace

AnalyzerPanel::AnalyzerPanel(QWidget* parent) : QWidget{parent}
{
    setObjectName(QStringLiteral("analyzerPanel"));
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(6);

    // Which analyzer these settings go to.
    m_device = new QLabel{this};
    m_device->setObjectName(QStringLiteral("panelDevice"));
    m_device->setWordWrap(true);
    QFont bold = m_device->font();
    bold.setBold(true);
    m_device->setFont(bold);
    m_address = new QLabel{this};
    m_address->setObjectName(QStringLiteral("panelAddress"));
    m_address->setWordWrap(true);
    m_address->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_device);
    layout->addWidget(m_address);
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addLayout(form);
    setDevice({}, {});

    m_start = new QDoubleSpinBox{this};
    m_start->setObjectName(QStringLiteral("panelStart"));
    m_stop = new QDoubleSpinBox{this};
    m_stop->setObjectName(QStringLiteral("panelStop"));
    for (auto* frequency : {m_start, m_stop}) {
        frequency->setDecimals(3);
        frequency->setRange(0.009, 100000.0);
        frequency->setSuffix(tr(" MHz"));
        frequency->setKeyboardTracking(false);
    }

    m_rbw = new QComboBox{this};
    m_rbw->setObjectName(QStringLiteral("panelRbw"));
    m_rbw->setToolTip(tr("Resolution bandwidth; Auto takes the CISPR one of each band"));
    m_vbw = new QComboBox{this};
    m_vbw->setObjectName(QStringLiteral("panelVbw"));
    m_vbw->setToolTip(tr("Video bandwidth; Auto leaves it to the analyzer"));
    m_detector = new QComboBox{this};
    m_detector->setObjectName(QStringLiteral("panelDetector"));
    m_detector->setToolTip(tr("The scan's detector; the peaks are verified with the run's own"));

    m_refLevel = new QDoubleSpinBox{this};
    m_refLevel->setObjectName(QStringLiteral("panelRefLevel"));
    m_refLevel->setDecimals(1);
    m_refLevel->setRange(-50.0, 150.0);
    m_refLevel->setSuffix(tr(" dBµV"));
    m_refLevel->setKeyboardTracking(false);

    m_attenuation = new QComboBox{this};
    m_attenuation->setObjectName(QStringLiteral("panelAttenuation"));
    m_attenuation->setToolTip(tr("Input attenuation; Auto lets the analyzer set it from the "
                                 "reference level"));
    m_preamp = new QCheckBox{tr("Preamp"), this};
    m_preamp->setObjectName(QStringLiteral("panelPreamp"));

    m_sweepTime = new QSpinBox{this};
    m_sweepTime->setObjectName(QStringLiteral("panelSweepTime"));
    m_sweepTime->setRange(0, 600000);
    m_sweepTime->setSingleStep(100);
    m_sweepTime->setSuffix(tr(" ms"));
    m_sweepTime->setSpecialValueText(tr("Auto"));
    m_sweepTime->setKeyboardTracking(false);
    m_sweepTime->setToolTip(tr("Sweep time per segment; Auto lets the analyzer choose one its "
                               "filters settle in"));

    m_points = new QSpinBox{this};
    m_points->setObjectName(QStringLiteral("panelPoints"));
    m_points->setRange(101, 32001);
    m_points->setKeyboardTracking(false);

    m_rbwApplied = readBackLabel();
    m_vbwApplied = readBackLabel();
    m_refApplied = readBackLabel();
    m_attApplied = readBackLabel();
    m_sweepApplied = readBackLabel();
    m_pointsApplied = readBackLabel();

    addField(form, tr("Start"), m_start);
    addField(form, tr("Stop"), m_stop);
    addField(form, tr("RBW"), m_rbw, m_rbwApplied);
    addField(form, tr("VBW"), m_vbw, m_vbwApplied);
    addField(form, tr("Detector"), m_detector);
    addField(form, tr("Ref level"), m_refLevel, m_refApplied);
    addField(form, tr("Attenuation"), m_attenuation, m_attApplied);
    form->addRow(QString{}, m_preamp);
    addField(form, tr("Sweep time"), m_sweepTime, m_sweepApplied);
    addField(form, tr("Points"), m_points, m_pointsApplied);
    auto* note = new QLabel{tr("→ what the analyzer set, after a sweep; orange where it is not "
                               "what was asked for."),
                            this};
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: palette(mid);"));
    layout->addWidget(note);
    layout->addStretch(1);

    // A value counts once it is complete: on leaving a number, or on a pick.
    const auto changed = [this] {
        if (m_updating) {
            return;
        }
        clearReadBack();
        emit edited();
    };
    for (auto* spin : {m_start, m_stop, m_refLevel}) {
        connect(spin, &QDoubleSpinBox::valueChanged, this, changed);
    }
    for (auto* spin : {m_sweepTime, m_points}) {
        connect(spin, &QSpinBox::valueChanged, this, changed);
    }
    for (auto* combo : {m_rbw, m_vbw, m_detector, m_attenuation}) {
        connect(combo, &QComboBox::activated, this, changed);
    }
    connect(m_preamp, &QCheckBox::toggled, this, changed);

    setCapabilities(Capabilities{});
}

QLabel* AnalyzerPanel::readBackLabel()
{
    auto* label = new QLabel{this};
    label->setObjectName(QStringLiteral("panelApplied"));
    label->setVisible(false);
    return label;
}

void AnalyzerPanel::setCapabilities(const Capabilities& capabilities)
{
    const QSignalBlocker blockRbw{m_rbw};
    const QSignalBlocker blockVbw{m_vbw};
    const QSignalBlocker blockDetector{m_detector};
    const QSignalBlocker blockAttenuation{m_attenuation};
    const auto rbw = m_rbw->currentData();
    const auto vbw = m_vbw->currentData();
    const auto detector = m_detector->currentData();
    const auto attenuation = m_attenuation->currentData();

    m_rbw->clear();
    m_rbw->addItem(tr("Auto"), QVariant::fromValue<qint64>(0));
    for (const auto bandwidth : capabilities.resolutionBandwidths) {
        m_rbw->addItem(bandwidthText(bandwidth), QVariant::fromValue<qint64>(bandwidth.value()));
    }
    m_vbw->clear();
    m_vbw->addItem(tr("Auto"), QVariant::fromValue<qint64>(0));
    for (const auto bandwidth : capabilities.videoBandwidths) {
        m_vbw->addItem(bandwidthText(bandwidth), QVariant::fromValue<qint64>(bandwidth.value()));
    }
    m_detector->clear();
    auto detectors = capabilities.detectors;
    if (detectors.empty()) {
        detectors = {Detector::Peak, Detector::QuasiPeak, Detector::Average, Detector::Rms};
    }
    for (const auto each : detectors) {
        m_detector->addItem(detectorText(each), static_cast<int>(each));
    }
    m_attenuation->clear();
    m_attenuation->addItem(tr("Auto"), -1.0);
    const double step = std::max(1.0, capabilities.attenuationStep.value());
    const double maximum = capabilities.maximumAttenuation.value() > 0.0
                               ? capabilities.maximumAttenuation.value()
                               : 50.0;
    for (double att = capabilities.minimumAttenuation.value(); att <= maximum + 1e-9; att += step) {
        m_attenuation->addItem(tr("%1 dB").arg(att, 0, 'f', 0), att);
    }
    m_preamp->setEnabled(capabilities.preamp);
    if (capabilities.maximumPoints > 0) {
        m_points->setRange(std::max(2, capabilities.minimumPoints), capabilities.maximumPoints);
    }

    // What was chosen stays chosen, where the analyzer offers it.
    for (const auto& [combo, chosen] : {std::pair{m_rbw, rbw},
                                        std::pair{m_vbw, vbw},
                                        std::pair{m_detector, detector},
                                        std::pair{m_attenuation, attenuation}})
    {
        const int index = combo->findData(chosen);
        combo->setCurrentIndex(index >= 0 ? index : 0);
    }
}

void AnalyzerPanel::setConfiguration(const RunConfiguration& config)
{
    m_updating = true;
    m_start->setValue(toMegahertz(config.span.start));
    m_stop->setValue(toMegahertz(config.span.stop));
    // A value the list does not hold -- set without an analyzer connected, or
    // by a set-up -- is added to it, never quietly replaced by another.
    const auto pick = [](QComboBox* combo, const QVariant& value, const QString& text) {
        int index = combo->findData(value);
        if (index < 0) {
            combo->addItem(text, value);
            index = combo->count() - 1;
        }
        combo->setCurrentIndex(index);
    };
    pick(m_rbw,
         QVariant::fromValue<qint64>(config.phase1Rbw.value()),
         bandwidthText(config.phase1Rbw));
    pick(m_vbw,
         QVariant::fromValue<qint64>(config.phase1Vbw.value()),
         bandwidthText(config.phase1Vbw));
    pick(m_detector, static_cast<int>(config.phase1Detector), detectorText(config.phase1Detector));
    pick(m_attenuation,
         config.automaticAttenuation ? -1.0 : config.attenuation.value(),
         tr("%1 dB").arg(config.attenuation.value(), 0, 'f', 0));
    m_refLevel->setValue(config.refLevel.value());
    m_preamp->setChecked(config.preamp);
    m_sweepTime->setValue(static_cast<int>(config.phase1SweepTime.count()));
    m_points->setValue(config.phase1Points);
    m_updating = false;
}

RunConfiguration AnalyzerPanel::applyTo(RunConfiguration base) const
{
    base.span = FrequencyRange{megahertz(m_start->value()), megahertz(m_stop->value())};
    base.phase1Rbw = Hertz{m_rbw->currentData().toLongLong()};
    base.phase1Vbw = Hertz{m_vbw->currentData().toLongLong()};
    base.phase1Detector = static_cast<Detector>(m_detector->currentData().toInt());
    const double attenuation = m_attenuation->currentData().toDouble();
    base.automaticAttenuation = attenuation < 0.0;
    if (attenuation >= 0.0) {
        base.attenuation = Decibel{attenuation};
    }
    base.refLevel = Decibel{m_refLevel->value()};
    base.preamp = m_preamp->isEnabled() && m_preamp->isChecked();
    base.phase1SweepTime = std::chrono::milliseconds{m_sweepTime->value()};
    base.phase1Points = m_points->value();
    base.maximumPointsPerSweep = m_points->value();
    return base;
}

void AnalyzerPanel::setReadBack(QLabel* label, const QString& applied, bool differs)
{
    label->setText(QStringLiteral("→ %1").arg(applied));
    label->setProperty("differs", differs);
    label->setToolTip(differs ? tr("What the analyzer set: not what was asked for")
                              : tr("What the analyzer set"));
    label->setStyleSheet(differs ? QStringLiteral("color: #d35400; font-weight: 600;")
                                 : QStringLiteral("color: palette(mid);"));
    label->setVisible(true);
}

void AnalyzerPanel::showReadBack(const SweepParams& requested, const SweepParams& applied)
{
    setReadBack(m_rbwApplied,
                bandwidthText(applied.rbw),
                requested.rbw > Hertz{0} && applied.rbw != requested.rbw);
    setReadBack(m_vbwApplied,
                bandwidthText(applied.vbw),
                requested.vbw > Hertz{0} && applied.vbw != requested.vbw);
    setReadBack(m_refApplied,
                QString::number(applied.refLevel.value(), 'f', 1),
                std::abs(applied.refLevel.value() - requested.refLevel.value()) > 0.05);
    setReadBack(m_attApplied,
                tr("%1 dB").arg(applied.attenuation.value(), 0, 'f', 0),
                !requested.automaticAttenuation &&
                    std::abs(applied.attenuation.value() - requested.attenuation.value()) > 0.05);
    setReadBack(m_sweepApplied,
                tr("%1 ms").arg(applied.sweepTime.count()),
                requested.sweepTime.count() > 0 &&
                    std::llabs(applied.sweepTime.count() - requested.sweepTime.count()) > 1);
    setReadBack(
        m_pointsApplied, QString::number(applied.points), applied.points != requested.points);
}

void AnalyzerPanel::setDevice(const QString& name, const QString& address)
{
    m_device->setText(name.isEmpty() ? tr("No analyzer connected") : name);
    m_address->setText(address);
    m_address->setVisible(!address.isEmpty());
}

void AnalyzerPanel::clearReadBack()
{
    for (auto* label :
         {m_rbwApplied, m_vbwApplied, m_refApplied, m_attApplied, m_sweepApplied, m_pointsApplied})
    {
        label->clear();
        label->setVisible(false);
    }
}

} // namespace peakemi::ui
