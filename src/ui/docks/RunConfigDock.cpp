#include <peakemi/core/CisprBands.h>
#include <peakemi/core/LimitCatalogue.h>
#include <peakemi/core/LimitLineIo.h>
#include <peakemi/ui/CurveEditorDialog.h>
#include <peakemi/ui/RunConfigDock.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cstddef>

namespace peakemi::ui {
namespace {

void addDetectors(QComboBox* combo)
{
    combo->addItem(QObject::tr("Peak"), static_cast<int>(Detector::Peak));
    combo->addItem(QObject::tr("Quasi-peak"), static_cast<int>(Detector::QuasiPeak));
    combo->addItem(QObject::tr("Average"), static_cast<int>(Detector::Average));
    combo->addItem(QObject::tr("RMS"), static_cast<int>(Detector::Rms));
    combo->addItem(QObject::tr("Sample"), static_cast<int>(Detector::Sample));
}

[[nodiscard]] Detector detectorOf(const QComboBox* combo)
{
    return static_cast<Detector>(combo->currentData().toInt());
}

void selectDetector(QComboBox* combo, Detector detector)
{
    const int index = combo->findData(static_cast<int>(detector));
    if (index >= 0) {
        combo->setCurrentIndex(index);
    }
}

/// One command per line, blank lines ignored.
[[nodiscard]] std::vector<std::string> commandsFrom(const QPlainTextEdit* editor)
{
    std::vector<std::string> commands;
    const auto lines = editor->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const auto& line : lines) {
        const auto trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            commands.push_back(trimmed.toStdString());
        }
    }
    return commands;
}

[[nodiscard]] QString joinCommands(const std::vector<std::string>& commands)
{
    QStringList lines;
    lines.reserve(static_cast<qsizetype>(commands.size()));
    for (const auto& command : commands) {
        lines.append(QString::fromStdString(command));
    }
    return lines.join(QLatin1Char('\n'));
}

[[nodiscard]] QString describeBandwidth(Hertz bandwidth)
{
    const double value = static_cast<double>(bandwidth.value());
    if (value >= 1e6) {
        return QObject::tr("%1 MHz").arg(value / 1e6, 0, 'g', 4);
    }
    if (value >= 1e3) {
        return QObject::tr("%1 kHz").arg(value / 1e3, 0, 'g', 4);
    }
    return QObject::tr("%1 Hz").arg(value, 0, 'g', 4);
}

} // namespace

RunConfigDock::RunConfigDock(QWidget* parent) : QDockWidget{tr("Run configuration"), parent}
{
    setObjectName(QStringLiteral("runConfigDock"));
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    buildWidgets();
    populateLimitCatalogue();
    setConfiguration(RunConfiguration{});
}

void RunConfigDock::buildWidgets()
{
    auto* content = new QWidget{this};
    auto* outer = new QVBoxLayout{content};

    // --- Phase 1 -----------------------------------------------------------
    auto* scanGroup = new QGroupBox{tr("Phase 1 — peak profile scan"), content};
    auto* scanForm = new QFormLayout{scanGroup};

    m_startFrequency = new QDoubleSpinBox{scanGroup};
    m_startFrequency->setRange(0.000009, 40000.0);
    m_startFrequency->setDecimals(6);
    m_startFrequency->setSuffix(tr(" MHz"));
    m_startFrequency->setToolTip(tr("Start of the scanned span"));
    scanForm->addRow(tr("Start frequency"), m_startFrequency);

    m_stopFrequency = new QDoubleSpinBox{scanGroup};
    m_stopFrequency->setRange(0.00001, 40000.0);
    m_stopFrequency->setDecimals(6);
    m_stopFrequency->setSuffix(tr(" MHz"));
    scanForm->addRow(tr("Stop frequency"), m_stopFrequency);

    m_points = new QSpinBox{scanGroup};
    m_points->setRange(101, 40001);
    m_points->setSingleStep(100);
    scanForm->addRow(tr("Trace points"), m_points);

    m_phase1Detector = new QComboBox{scanGroup};
    addDetectors(m_phase1Detector);
    scanForm->addRow(tr("Detector"), m_phase1Detector);

    m_resolutionBandwidth = new QComboBox{scanGroup};
    m_resolutionBandwidth->addItem(tr("CISPR band default"), QVariant::fromValue<qint64>(0));
    scanForm->addRow(tr("Resolution bandwidth"), m_resolutionBandwidth);

    m_refLevel = new QDoubleSpinBox{scanGroup};
    m_refLevel->setRange(-100.0, 130.0);
    m_refLevel->setSuffix(tr(" dB"));
    scanForm->addRow(tr("Reference level"), m_refLevel);

    m_preamp = new QCheckBox{tr("Enable pre-amplifier"), scanGroup};
    scanForm->addRow(QString{}, m_preamp);
    outer->addWidget(scanGroup);

    // --- Sweep segments -----------------------------------------------------
    auto* segmentGroup = new QGroupBox{tr("Sweep segments"), content};
    segmentGroup->setToolTip(
        tr("Bands with settings of their own, scanned in order. The rest of the span is "
           "scanned with the settings above. An empty cell keeps the default: the CISPR "
           "bandwidth, the instrument's sweep time, the run's attenuation."));
    auto* segmentLayout = new QVBoxLayout{segmentGroup};
    m_segmentTable = new QTableWidget{0, 9, segmentGroup};
    m_segmentTable->setObjectName(QStringLiteral("sweepSegments"));
    m_segmentTable->setHorizontalHeaderLabels({tr("Start MHz"),
                                               tr("Stop MHz"),
                                               tr("RBW kHz"),
                                               tr("Sweep ms"),
                                               tr("Att dB"),
                                               tr("Preamp"),
                                               tr("Detector"),
                                               tr("Before"),
                                               tr("After")});
    m_segmentTable->horizontalHeaderItem(7)->setToolTip(
        tr("Sent before the band is scanned, or a peak in it verified: switch a relay to "
           "its antenna or attenuator"));
    m_segmentTable->horizontalHeaderItem(8)->setToolTip(tr("Sent when the run leaves the band"));
    m_segmentTable->verticalHeader()->setVisible(false);
    m_segmentTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_segmentTable->setMinimumHeight(110);
    segmentLayout->addWidget(m_segmentTable);
    auto* segmentButtons = new QHBoxLayout;
    auto* addSegment = new QPushButton{tr("Add"), segmentGroup};
    auto* removeSegment = new QPushButton{tr("Remove"), segmentGroup};
    auto* cisprSegments = new QPushButton{tr("CISPR bands"), segmentGroup};
    cisprSegments->setToolTip(tr("Bands A to D of CISPR 16 over the span, each with its "
                                 "own bandwidth"));
    segmentButtons->addWidget(addSegment);
    segmentButtons->addWidget(removeSegment);
    segmentButtons->addWidget(cisprSegments);
    segmentLayout->addLayout(segmentButtons);
    outer->addWidget(segmentGroup);

    connect(addSegment, &QPushButton::clicked, this, [this] {
        // On from where the last band stops, or over the whole span.
        const auto config = configuration();
        SweepSegment segment{.range = config.span};
        if (!m_segments.empty() && m_segments.back().range.stop < config.span.stop) {
            segment.range = FrequencyRange{m_segments.back().range.stop, config.span.stop};
        }
        m_segments.push_back(segment);
        showSegments();
        emit configurationChanged();
    });
    connect(removeSegment, &QPushButton::clicked, this, [this] {
        const int row = m_segmentTable->currentRow();
        if (row < 0 || row >= static_cast<int>(m_segments.size())) {
            return;
        }
        m_segments.erase(m_segments.begin() + row);
        showSegments();
        emit configurationChanged();
    });
    connect(cisprSegments, &QPushButton::clicked, this, [this] {
        const auto span = configuration().span;
        m_segments.clear();
        for (const auto& band : {FrequencyRange{kilohertz(9), kilohertz(150)},
                                 FrequencyRange{kilohertz(150), megahertz(30)},
                                 FrequencyRange{megahertz(30), gigahertz(1.0)},
                                 FrequencyRange{gigahertz(1.0), gigahertz(18.0)}})
        {
            const FrequencyRange part{std::max(band.start, span.start),
                                      std::min(band.stop, span.stop)};
            if (part.isValid()) {
                m_segments.push_back(
                    SweepSegment{.range = part, .rbw = mandatedResolutionBandwidth(part.centre())});
            }
        }
        showSegments();
        emit configurationChanged();
    });
    connect(m_segmentTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        readSegmentRow(item->row());
        emit configurationChanged();
    });

    // --- Peak selection -----------------------------------------------------
    auto* peakGroup = new QGroupBox{tr("Peak selection"), content};
    auto* peakForm = new QFormLayout{peakGroup};

    m_peakThreshold = new QDoubleSpinBox{peakGroup};
    m_peakThreshold->setRange(0.0, 60.0);
    m_peakThreshold->setSuffix(tr(" dB"));
    m_peakThreshold->setToolTip(tr("Flag peaks whose margin to the limit is smaller than this"));
    peakForm->addRow(tr("Flag within"), m_peakThreshold);

    m_prominence = new QDoubleSpinBox{peakGroup};
    m_prominence->setRange(0.0, 40.0);
    m_prominence->setSuffix(tr(" dB"));
    peakForm->addRow(tr("Minimum prominence"), m_prominence);

    m_minimumSpacing = new QDoubleSpinBox{peakGroup};
    m_minimumSpacing->setRange(0.0, 1000.0);
    m_minimumSpacing->setDecimals(3);
    m_minimumSpacing->setSuffix(tr(" MHz"));
    peakForm->addRow(tr("Minimum spacing"), m_minimumSpacing);

    m_maximumPeaks = new QSpinBox{peakGroup};
    m_maximumPeaks->setRange(1, 500);
    peakForm->addRow(tr("Maximum peaks"), m_maximumPeaks);
    outer->addWidget(peakGroup);

    // --- Phase 2 -----------------------------------------------------------
    auto* dwellGroup = new QGroupBox{tr("Phase 2 — dwell verification"), content};
    auto* dwellForm = new QFormLayout{dwellGroup};

    m_verificationDetector = new QComboBox{dwellGroup};
    addDetectors(m_verificationDetector);
    dwellForm->addRow(tr("Detector"), m_verificationDetector);

    m_dwellTime = new QSpinBox{dwellGroup};
    m_dwellTime->setRange(10, 60000);
    m_dwellTime->setSingleStep(100);
    m_dwellTime->setSuffix(tr(" ms"));
    dwellForm->addRow(tr("Dwell time"), m_dwellTime);

    m_verificationSpan = new QDoubleSpinBox{dwellGroup};
    m_verificationSpan->setRange(0.0, 10000.0);
    m_verificationSpan->setDecimals(1);
    m_verificationSpan->setSuffix(tr(" kHz"));
    m_verificationSpan->setToolTip(tr("Span centred on the peak; 0 selects zero span"));
    dwellForm->addRow(tr("Verification span"), m_verificationSpan);

    m_passes = new QSpinBox{dwellGroup};
    m_passes->setRange(1, 20);
    m_passes->setToolTip(tr("Repeat the whole loop and keep the worst case per point"));
    dwellForm->addRow(tr("Passes"), m_passes);

    m_marginalThreshold = new QDoubleSpinBox{dwellGroup};
    m_marginalThreshold->setRange(0.0, 30.0);
    m_marginalThreshold->setSuffix(tr(" dB"));
    dwellForm->addRow(tr("Marginal below"), m_marginalThreshold);

    m_labUncertainty = new QDoubleSpinBox{dwellGroup};
    m_labUncertainty->setObjectName(QStringLiteral("labUncertainty"));
    m_labUncertainty->setRange(0.0, 20.0);
    m_labUncertainty->setDecimals(1);
    m_labUncertainty->setSingleStep(0.1);
    m_labUncertainty->setSuffix(tr(" dB"));
    m_labUncertainty->setSpecialValueText(tr("Not given"));
    m_labUncertainty->setToolTip(
        tr("Your bench's expanded measurement uncertainty, k = 2. Where it is larger than the "
           "CISPR 16-4-2 value (U_cispr: 3.4 dB conducted 150 kHz - 30 MHz, 6.3 dB radiated "
           "30 MHz - 1 GHz, 5.2 dB 1 - 6 GHz), every reading is judged raised by the "
           "difference."));
    dwellForm->addRow(tr("Lab uncertainty (k = 2)"), m_labUncertainty);

    m_stopOnOverload =
        new QCheckBox{tr("Stop when a sweep reaches the reference level"), dwellGroup};
    m_stopOnOverload->setObjectName(QStringLiteral("stopOnOverload"));
    m_stopOnOverload->setToolTip(tr("Otherwise PeakEmi warns once and goes on"));
    dwellForm->addRow(QString{}, m_stopOnOverload);
    outer->addWidget(dwellGroup);

    // --- Commands around the run -------------------------------------------
    auto* commandGroup = new QGroupBox{tr("Commands around the run"), content};
    auto* commandLayout = new QVBoxLayout{commandGroup};

    auto* commandHint = new QLabel{
        tr("One per line: at the start once the instrument is ready, and at the end whether "
           "the run finished, was aborted or failed; a sweep segment's Before and After "
           "commands go the same way. Use them to switch a LISN, a relay box or a mast. "
           "PeakEmi forwards them as written and does not interpret them."),
        commandGroup};
    commandHint->setWordWrap(true);
    commandLayout->addWidget(commandHint);

    auto* deviceForm = new QFormLayout;
    m_commandDevice = new QComboBox{commandGroup};
    m_commandDevice->setObjectName(QStringLiteral("commandDevice"));
    m_commandDevice->addItem(tr("Over the instrument connection"), -1);
    m_commandDevice->addItem(tr("Serial port"), static_cast<int>(TransportKind::Serial));
    m_commandDevice->addItem(tr("TCP socket"), static_cast<int>(TransportKind::Tcp));
    deviceForm->addRow(tr("Send to"), m_commandDevice);
    m_commandAddress = new QLineEdit{commandGroup};
    m_commandAddress->setObjectName(QStringLiteral("commandAddress"));
    m_commandAddress->setPlaceholderText(tr("COM3, or 192.168.1.50"));
    deviceForm->addRow(tr("Port or host"), m_commandAddress);
    m_commandSetting = new QSpinBox{commandGroup};
    m_commandSetting->setRange(1, 4000000);
    m_commandSetting->setToolTip(tr("Baud rate of a serial port, port number of a socket"));
    deviceForm->addRow(tr("Baud rate / TCP port"), m_commandSetting);
    m_commandTerminator = new QComboBox{commandGroup};
    m_commandTerminator->addItem(tr("Line feed (\\n)"), QStringLiteral("\n"));
    m_commandTerminator->addItem(tr("CR + LF (\\r\\n)"), QStringLiteral("\r\n"));
    m_commandTerminator->addItem(tr("Carriage return (\\r)"), QStringLiteral("\r"));
    m_commandTerminator->addItem(tr("None"), QString{});
    deviceForm->addRow(tr("Line ending"), m_commandTerminator);
    commandLayout->addLayout(deviceForm);
    const auto showDevice = [this] {
        const int kind = m_commandDevice->currentData().toInt();
        const bool own = kind >= 0;
        m_commandAddress->setEnabled(own);
        m_commandSetting->setEnabled(own);
        m_commandTerminator->setEnabled(own);
        if (kind == static_cast<int>(TransportKind::Serial) && m_commandSetting->value() > 921600) {
            m_commandSetting->setValue(9600);
        }
    };
    connect(m_commandDevice, &QComboBox::currentIndexChanged, this, [this, showDevice] {
        // A sensible default for what was chosen: 9600 Bd, port 23.
        const int kind = m_commandDevice->currentData().toInt();
        m_commandSetting->setValue(kind == static_cast<int>(TransportKind::Tcp) ? 23 : 9600);
        showDevice();
        emit configurationChanged();
    });
    showDevice();

    commandLayout->addWidget(new QLabel{tr("At run start"), commandGroup});
    m_startCommands = new QPlainTextEdit{commandGroup};
    m_startCommands->setObjectName(QStringLiteral("startCommands"));
    m_startCommands->setPlaceholderText(QStringLiteral(":LISN:LINE L1"));
    m_startCommands->setMaximumHeight(72);
    commandLayout->addWidget(m_startCommands);

    commandLayout->addWidget(new QLabel{tr("At run end"), commandGroup});
    m_stopCommands = new QPlainTextEdit{commandGroup};
    m_stopCommands->setObjectName(QStringLiteral("stopCommands"));
    m_stopCommands->setPlaceholderText(QStringLiteral(":LISN:LINE OFF"));
    m_stopCommands->setMaximumHeight(72);
    commandLayout->addWidget(m_stopCommands);
    outer->addWidget(commandGroup);

    // --- Limits and corrections --------------------------------------------
    auto* limitGroup = new QGroupBox{tr("Limit lines"), content};
    auto* limitLayout = new QVBoxLayout{limitGroup};
    m_limits = new QListWidget{limitGroup};
    m_limits->setSelectionMode(QAbstractItemView::SingleSelection);
    m_limits->setToolTip(tr("Several limits may be active at once; the worst margin wins"));
    limitLayout->addWidget(m_limits);
    auto* limitButtons = new QHBoxLayout;
    auto* newLimit = new QPushButton{tr("New…"), limitGroup};
    auto* editLimit = new QPushButton{tr("Edit…"), limitGroup};
    editLimit->setToolTip(tr("Edit the selected limit line. A built-in one is copied first."));
    auto* importLimit = new QPushButton{tr("Import…"), limitGroup};
    connect(newLimit, &QPushButton::clicked, this, &RunConfigDock::newLimitLine);
    connect(editLimit, &QPushButton::clicked, this, &RunConfigDock::editLimitLine);
    connect(importLimit, &QPushButton::clicked, this, &RunConfigDock::importLimitLine);
    connect(m_limits, &QListWidget::itemDoubleClicked, this, &RunConfigDock::editLimitLine);
    limitButtons->addWidget(newLimit);
    limitButtons->addWidget(editLimit);
    limitButtons->addWidget(importLimit);
    limitLayout->addLayout(limitButtons);
    outer->addWidget(limitGroup);

    auto* correctionGroup = new QGroupBox{tr("Correction tables"), content};
    auto* correctionLayout = new QVBoxLayout{correctionGroup};
    m_corrections = new QListWidget{correctionGroup};
    m_corrections->setToolTip(
        tr("Antenna factors, cable losses and amplifier gains applied before limit evaluation"));
    correctionLayout->addWidget(m_corrections);
    auto* correctionButtons = new QHBoxLayout;
    auto* newCorrection = new QPushButton{tr("New…"), correctionGroup};
    auto* editCorrection = new QPushButton{tr("Edit…"), correctionGroup};
    connect(newCorrection, &QPushButton::clicked, this, &RunConfigDock::newCorrectionTable);
    connect(editCorrection, &QPushButton::clicked, this, &RunConfigDock::editCorrectionTable);
    connect(
        m_corrections, &QListWidget::itemDoubleClicked, this, &RunConfigDock::editCorrectionTable);
    correctionButtons->addWidget(newCorrection);
    correctionButtons->addWidget(editCorrection);
    auto* importCorrection = new QPushButton{tr("Import…"), correctionGroup};
    connect(importCorrection, &QPushButton::clicked, this, &RunConfigDock::importCorrectionTable);
    auto* removeCorrection = new QPushButton{tr("Remove"), correctionGroup};
    connect(
        removeCorrection, &QPushButton::clicked, this, &RunConfigDock::removeSelectedCorrection);
    correctionButtons->addWidget(importCorrection);
    correctionButtons->addWidget(removeCorrection);
    correctionLayout->addLayout(correctionButtons);
    outer->addWidget(correctionGroup);

    outer->addStretch();

    auto* scroll = new QScrollArea{this};
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    setWidget(scroll);

    const auto notify = [this] { emit configurationChanged(); };
    connect(m_startFrequency, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_stopFrequency, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_points, &QSpinBox::valueChanged, this, notify);
    connect(m_phase1Detector, &QComboBox::currentIndexChanged, this, notify);
    connect(m_resolutionBandwidth, &QComboBox::currentIndexChanged, this, notify);
    connect(m_refLevel, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_preamp, &QCheckBox::toggled, this, notify);
    connect(m_peakThreshold, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_prominence, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_minimumSpacing, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_maximumPeaks, &QSpinBox::valueChanged, this, notify);
    connect(m_verificationDetector, &QComboBox::currentIndexChanged, this, notify);
    connect(m_dwellTime, &QSpinBox::valueChanged, this, notify);
    connect(m_verificationSpan, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_passes, &QSpinBox::valueChanged, this, notify);
    connect(m_marginalThreshold, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_labUncertainty, &QDoubleSpinBox::valueChanged, this, notify);
    connect(m_stopOnOverload, &QCheckBox::toggled, this, notify);
    connect(m_startCommands, &QPlainTextEdit::textChanged, this, notify);
    connect(m_stopCommands, &QPlainTextEdit::textChanged, this, notify);
    connect(m_commandAddress, &QLineEdit::textChanged, this, notify);
    connect(m_commandSetting, &QSpinBox::valueChanged, this, notify);
    connect(m_commandTerminator, &QComboBox::currentIndexChanged, this, notify);
    connect(m_limits, &QListWidget::itemChanged, this, notify);
    connect(m_corrections, &QListWidget::itemChanged, this, notify);
}

void RunConfigDock::populateLimitCatalogue()
{
    m_availableLimits.assign(builtInLimitLines().begin(), builtInLimitLines().end());
    m_limits->clear();
    for (const auto& limit : m_availableLimits) {
        auto* item = new QListWidgetItem{QString::fromStdString(limit.name), m_limits};
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
        item->setToolTip(QString::fromStdString(limit.standard + "\n" + limit.note));
    }
}

void RunConfigDock::showSegments()
{
    const QSignalBlocker blocker{m_segmentTable};
    m_segmentTable->setRowCount(static_cast<int>(m_segments.size()));
    const auto number = [](double value) { return QString::number(value, 'g', 9); };
    for (int row = 0; row < static_cast<int>(m_segments.size()); ++row) {
        const auto& segment = m_segments[static_cast<std::size_t>(row)];
        const auto set = [this, row](int column, const QString& text) {
            m_segmentTable->setItem(row, column, new QTableWidgetItem{text});
        };
        set(0, number(toMegahertz(segment.range.start)));
        set(1, number(toMegahertz(segment.range.stop)));
        set(2,
            segment.rbw > Hertz{0} ? number(static_cast<double>(segment.rbw.value()) / 1e3)
                                   : QString{});
        set(3,
            segment.sweepTime.count() > 0 ? QString::number(segment.sweepTime.count()) : QString{});
        set(4, segment.attenuationDb ? number(*segment.attenuationDb) : QString{});
        auto* preamp = new QTableWidgetItem;
        preamp->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        preamp->setCheckState(segment.preamp ? Qt::Checked : Qt::Unchecked);
        m_segmentTable->setItem(row, 5, preamp);
        auto* detector = new QComboBox{m_segmentTable};
        addDetectors(detector);
        selectDetector(detector, segment.detector);
        connect(detector, &QComboBox::currentIndexChanged, this, [this, detector] {
            for (int r = 0; r < m_segmentTable->rowCount(); ++r) {
                if (m_segmentTable->cellWidget(r, 6) == detector &&
                    r < static_cast<int>(m_segments.size()))
                {
                    m_segments[static_cast<std::size_t>(r)].detector = detectorOf(detector);
                    emit configurationChanged();
                }
            }
        });
        m_segmentTable->setCellWidget(row, 6, detector);
        set(7, QString::fromStdString(segment.commandBefore));
        set(8, QString::fromStdString(segment.commandAfter));
    }
}

void RunConfigDock::readSegmentRow(int row)
{
    if (row < 0 || row >= static_cast<int>(m_segments.size())) {
        return;
    }
    auto& segment = m_segments[static_cast<std::size_t>(row)];
    const auto text = [this, row](int column) {
        const auto* item = m_segmentTable->item(row, column);
        return item == nullptr ? QString{} : item->text().trimmed().replace(u',', u'.');
    };
    bool ok = false;
    if (const double start = text(0).toDouble(&ok); ok) {
        segment.range.start = megahertz(start);
    }
    if (const double stop = text(1).toDouble(&ok); ok) {
        segment.range.stop = megahertz(stop);
    }
    const double rbw = text(2).toDouble(&ok);
    segment.rbw = ok && rbw > 0.0 ? kilohertz(rbw) : Hertz{0};
    const int sweep = text(3).toInt(&ok);
    segment.sweepTime = std::chrono::milliseconds{ok && sweep > 0 ? sweep : 0};
    const double attenuation = text(4).toDouble(&ok);
    segment.attenuationDb = ok ? std::optional<double>{attenuation} : std::nullopt;
    if (const auto* preamp = m_segmentTable->item(row, 5)) {
        segment.preamp = preamp->checkState() == Qt::Checked;
    }
    // Commands as typed: a comma there may be the command's own.
    const auto command = [this, row](int column) {
        const auto* item = m_segmentTable->item(row, column);
        return item == nullptr ? std::string{} : item->text().trimmed().toStdString();
    };
    segment.commandBefore = command(7);
    segment.commandAfter = command(8);
}

std::vector<LimitLine> RunConfigDock::selectedLimits() const
{
    std::vector<LimitLine> limits;
    for (int row = 0; row < m_limits->count(); ++row) {
        if (m_limits->item(row)->checkState() == Qt::Checked &&
            row < static_cast<int>(m_availableLimits.size()))
        {
            limits.push_back(m_availableLimits[static_cast<std::size_t>(row)]);
        }
    }
    return limits;
}

RunConfiguration RunConfigDock::configuration() const
{
    RunConfiguration config = m_base;
    // What describes one run only, and what the fields below set only when
    // they hold something, starts empty.
    config.live = false;
    config.verifyOnly.clear();
    config.labUncertaintyDb.reset();
    config.commandDevice.reset();
    config.span =
        FrequencyRange{megahertz(m_startFrequency->value()), megahertz(m_stopFrequency->value())};
    config.phase1Points = m_points->value();
    config.phase1Detector = detectorOf(m_phase1Detector);
    config.phase1Rbw = hertz(m_resolutionBandwidth->currentData().toLongLong());
    config.refLevel = decibel(m_refLevel->value());
    config.preamp = m_preamp->isChecked();
    config.maximumPointsPerSweep = m_points->value();
    config.sweepSegments = m_segments;

    config.peaks.marginThresholdDb = m_peakThreshold->value();
    config.peaks.prominenceDb = m_prominence->value();
    config.peaks.minimumSpacing = megahertz(m_minimumSpacing->value());
    config.peaks.maximumCount = m_maximumPeaks->value();

    config.verificationDetector = detectorOf(m_verificationDetector);
    config.dwellTime = std::chrono::milliseconds{m_dwellTime->value()};
    config.verificationSpan = kilohertz(m_verificationSpan->value());
    config.passes = m_passes->value();
    config.marginalThresholdDb = m_marginalThreshold->value();
    config.stopOnOverload = m_stopOnOverload->isChecked();
    if (m_labUncertainty->value() > 0.0) {
        config.labUncertaintyDb = m_labUncertainty->value();
    }

    config.startCommands = commandsFrom(m_startCommands);
    config.stopCommands = commandsFrom(m_stopCommands);
    if (const int kind = m_commandDevice->currentData().toInt(); kind >= 0) {
        TransportDescriptor device;
        device.kind = static_cast<TransportKind>(kind);
        device.address = m_commandAddress->text().trimmed().toStdString();
        if (device.kind == TransportKind::Serial) {
            device.baudRate = m_commandSetting->value();
        } else {
            device.port = m_commandSetting->value();
        }
        device.terminator = m_commandTerminator->currentData().toString().toStdString();
        device.defaultTimeout = config.commandTimeout;
        config.commandDevice = device;
    }

    config.limits = selectedLimits();
    config.corrections = m_correctionTables;
    for (int row = 0;
         row < m_corrections->count() && row < static_cast<int>(config.corrections.size());
         ++row)
    {
        config.corrections[static_cast<std::size_t>(row)].enabled =
            m_corrections->item(row)->checkState() == Qt::Checked;
    }
    return config;
}

void RunConfigDock::setConfiguration(const RunConfiguration& config)
{
    const QSignalBlocker blocker{this};
    m_base = config;
    m_startFrequency->setValue(toMegahertz(config.span.start));
    m_stopFrequency->setValue(toMegahertz(config.span.stop));
    m_points->setValue(config.phase1Points);
    selectDetector(m_phase1Detector, config.phase1Detector);
    const int rbwIndex =
        m_resolutionBandwidth->findData(QVariant::fromValue<qint64>(config.phase1Rbw.value()));
    m_resolutionBandwidth->setCurrentIndex(rbwIndex >= 0 ? rbwIndex : 0);
    m_refLevel->setValue(config.refLevel.value());
    m_preamp->setChecked(config.preamp);
    m_segments = config.sweepSegments;
    showSegments();

    m_peakThreshold->setValue(config.peaks.marginThresholdDb);
    m_prominence->setValue(config.peaks.prominenceDb);
    m_minimumSpacing->setValue(toMegahertz(config.peaks.minimumSpacing));
    m_maximumPeaks->setValue(config.peaks.maximumCount);

    selectDetector(m_verificationDetector, config.verificationDetector);
    m_dwellTime->setValue(static_cast<int>(config.dwellTime.count()));
    m_verificationSpan->setValue(static_cast<double>(config.verificationSpan.value()) / 1000.0);
    m_passes->setValue(config.passes);
    m_marginalThreshold->setValue(config.marginalThresholdDb);
    m_labUncertainty->setValue(config.labUncertaintyDb.value_or(0.0));
    m_stopOnOverload->setChecked(config.stopOnOverload);
    m_startCommands->setPlainText(joinCommands(config.startCommands));
    m_stopCommands->setPlainText(joinCommands(config.stopCommands));
    {
        const QSignalBlocker deviceBlocker{m_commandDevice};
        const auto& device = config.commandDevice;
        const int kind = device ? static_cast<int>(device->kind) : -1;
        const int index = m_commandDevice->findData(kind);
        m_commandDevice->setCurrentIndex(index >= 0 ? index : 0);
        m_commandAddress->setText(device ? QString::fromStdString(device->address) : QString{});
        m_commandSetting->setValue(!device                                 ? 9600
                                   : device->kind == TransportKind::Serial ? device->baudRate
                                                                           : device->port);
        const int terminator = m_commandTerminator->findData(
            device ? QString::fromStdString(device->terminator) : QStringLiteral("\n"));
        m_commandTerminator->setCurrentIndex(terminator >= 0 ? terminator : 0);
        const bool own = device.has_value();
        m_commandAddress->setEnabled(own);
        m_commandSetting->setEnabled(own);
        m_commandTerminator->setEnabled(own);
    }

    // Exactly the configuration's limits: a limit ticked before is unticked,
    // or limits would pile up from one configuration to the next.
    for (int row = 0; row < m_limits->count(); ++row) {
        m_limits->item(row)->setCheckState(Qt::Unchecked);
    }
    if (!config.limits.empty()) {
        for (const auto& limit : config.limits) {
            const auto existing =
                std::find_if(m_availableLimits.begin(),
                             m_availableLimits.end(),
                             [&](const LimitLine& stored) { return stored.name == limit.name; });
            if (existing == m_availableLimits.end()) {
                m_availableLimits.push_back(limit);
                auto* item = new QListWidgetItem{QString::fromStdString(limit.name), m_limits};
                item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                item->setCheckState(Qt::Checked);
            } else {
                const auto row = std::distance(m_availableLimits.begin(), existing);
                m_limits->item(static_cast<int>(row))->setCheckState(Qt::Checked);
            }
        }
    }

    m_correctionTables = config.corrections;
    m_corrections->clear();
    for (const auto& correction : m_correctionTables) {
        auto* item = new QListWidgetItem{QString::fromStdString(correction.name), m_corrections};
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(correction.enabled ? Qt::Checked : Qt::Unchecked);
    }
}

void RunConfigDock::applyCapabilities(const Capabilities& capabilities)
{
    const QSignalBlocker blocker{this};
    m_startFrequency->setRange(toMegahertz(capabilities.range.start),
                               toMegahertz(capabilities.range.stop));
    m_stopFrequency->setRange(toMegahertz(capabilities.range.start),
                              toMegahertz(capabilities.range.stop));
    m_points->setRange(capabilities.minimumPoints, capabilities.maximumPoints);
    m_refLevel->setRange(capabilities.minimumRefLevel.value(),
                         capabilities.maximumRefLevel.value());
    m_preamp->setEnabled(capabilities.preamp);

    const qint64 currentRbw = m_resolutionBandwidth->currentData().toLongLong();
    m_resolutionBandwidth->clear();
    m_resolutionBandwidth->addItem(tr("CISPR band default"), QVariant::fromValue<qint64>(0));
    for (const auto& bandwidth : capabilities.resolutionBandwidths) {
        m_resolutionBandwidth->addItem(describeBandwidth(bandwidth),
                                       QVariant::fromValue<qint64>(bandwidth.value()));
    }
    const int index = m_resolutionBandwidth->findData(QVariant::fromValue(currentRbw));
    m_resolutionBandwidth->setCurrentIndex(index >= 0 ? index : 0);

    for (int i = 0; i < m_phase1Detector->count(); ++i) {
        const auto detector = static_cast<Detector>(m_phase1Detector->itemData(i).toInt());
        const bool supported = capabilities.supports(detector);
        auto* model = qobject_cast<QStandardItemModel*>(m_phase1Detector->model());
        if (model != nullptr) {
            model->item(i)->setEnabled(supported);
        }
    }
}

void RunConfigDock::setEditingEnabled(bool enabled)
{
    if (auto* content = widget()) {
        content->setEnabled(enabled);
    }
}

void RunConfigDock::importLimitLine()
{
    const auto path = QFileDialog::getOpenFileName(
        this, tr("Import limit line"), {}, tr("Limit files (*.csv *.json);;All files (*)"));
    if (path.isEmpty()) {
        return;
    }

    auto limit = limit_io::load(path);
    if (!limit) {
        QMessageBox::warning(this,
                             tr("Import failed"),
                             tr("The limit line could not be imported:\n%1")
                                 .arg(QString::fromStdString(limit.error().message())));
        return;
    }
    if (limit->name.empty()) {
        limit->name = QFileInfo{path}.completeBaseName().toStdString();
    }

    addLimitLine(std::move(*limit));
}

void RunConfigDock::addLimitLine(LimitLine limit)
{
    // Chosen again: checked where it is, not listed twice.
    for (std::size_t row = 0; row < m_availableLimits.size(); ++row) {
        if (m_availableLimits[row].name == limit.name) {
            m_availableLimits[row] = std::move(limit);
            m_limits->item(static_cast<int>(row))->setCheckState(Qt::Checked);
            emit configurationChanged();
            return;
        }
    }
    auto* item = new QListWidgetItem{QString::fromStdString(limit.name), m_limits};
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Checked);
    m_availableLimits.push_back(std::move(limit));
    emit configurationChanged();
}

void RunConfigDock::importCorrectionTable()
{
    const auto path =
        QFileDialog::getOpenFileName(this,
                                     tr("Import correction table"),
                                     {},
                                     tr("Correction files (*.csv *.json);;All files (*)"));
    if (path.isEmpty()) {
        return;
    }

    auto table = correction_io::load(path);
    if (!table) {
        QMessageBox::warning(this,
                             tr("Import failed"),
                             tr("The correction table could not be imported:\n%1")
                                 .arg(QString::fromStdString(table.error().message())));
        return;
    }
    if (table->name.empty()) {
        table->name = QFileInfo{path}.completeBaseName().toStdString();
    }

    m_correctionTables.push_back(*table);
    auto* item = new QListWidgetItem{QString::fromStdString(table->name), m_corrections};
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Checked);
    emit configurationChanged();
}

void RunConfigDock::newLimitLine()
{
    LimitLine limit;
    limit.name = tr("New limit line").toStdString();
    limit.detector = Detector::QuasiPeak;
    limit.unit = AmplitudeUnit::dBuV;
    limit.kind = EmissionKind::Conducted;
    limit.points = {{.frequency = kilohertz(150), .amplitude = 66.0},
                    {.frequency = megahertz(30), .amplitude = 60.0}};
    CurveEditorDialog dialog{CurveEditorDialog::Mode::Limit, this};
    dialog.setLimit(limit);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto edited = dialog.limit();
    m_availableLimits.push_back(edited);
    auto* item = new QListWidgetItem{QString::fromStdString(edited.name), m_limits};
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Checked);
    emit configurationChanged();
}

void RunConfigDock::editLimitLine()
{
    const int row = m_limits->currentRow();
    if (row < 0 || row >= static_cast<int>(m_availableLimits.size())) {
        return;
    }
    const auto original = m_availableLimits[static_cast<std::size_t>(row)];
    CurveEditorDialog dialog{CurveEditorDialog::Mode::Limit, this};
    auto copy = original;
    if (original.builtIn) {
        copy.name += tr(" (edited)").toStdString();
    }
    dialog.setLimit(copy);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto edited = dialog.limit();
    if (original.builtIn) {
        // The catalogue stays as published: the edit becomes a limit of its
        // own and takes the original's place in the run.
        m_limits->item(row)->setCheckState(Qt::Unchecked);
        m_availableLimits.push_back(edited);
        auto* item = new QListWidgetItem{QString::fromStdString(edited.name), m_limits};
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
    } else {
        m_availableLimits[static_cast<std::size_t>(row)] = edited;
        m_limits->item(row)->setText(QString::fromStdString(edited.name));
    }
    emit configurationChanged();
}

void RunConfigDock::newCorrectionTable()
{
    CorrectionTable table;
    table.name = tr("New correction").toStdString();
    table.kind = CorrectionKind::CableLoss;
    table.points = {{megahertz(30), 0.5}, {gigahertz(1.0), 2.0}};
    CurveEditorDialog dialog{CurveEditorDialog::Mode::Correction, this};
    dialog.setCorrection(table);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto edited = dialog.correction();
    m_correctionTables.push_back(edited);
    auto* item = new QListWidgetItem{QString::fromStdString(edited.name), m_corrections};
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(edited.enabled ? Qt::Checked : Qt::Unchecked);
    emit configurationChanged();
}

void RunConfigDock::editCorrectionTable()
{
    const int row = m_corrections->currentRow();
    if (row < 0 || row >= static_cast<int>(m_correctionTables.size())) {
        return;
    }
    auto table = m_correctionTables[static_cast<std::size_t>(row)];
    table.enabled = m_corrections->item(row)->checkState() == Qt::Checked;
    CurveEditorDialog dialog{CurveEditorDialog::Mode::Correction, this};
    dialog.setCorrection(table);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto edited = dialog.correction();
    m_correctionTables[static_cast<std::size_t>(row)] = edited;
    m_corrections->item(row)->setText(QString::fromStdString(edited.name));
    m_corrections->item(row)->setCheckState(edited.enabled ? Qt::Checked : Qt::Unchecked);
    emit configurationChanged();
}

void RunConfigDock::removeSelectedCorrection()
{
    const int row = m_corrections->currentRow();
    if (row < 0 || row >= static_cast<int>(m_correctionTables.size())) {
        return;
    }
    m_correctionTables.erase(m_correctionTables.begin() + row);
    delete m_corrections->takeItem(row);
    emit configurationChanged();
}

} // namespace peakemi::ui
