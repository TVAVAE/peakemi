#include <peakemi/core/Ambient.h>
#include <peakemi/core/BenchCheck.h>
#include <peakemi/core/Comparison.h>
#include <peakemi/core/LimitCatalogue.h>
#include <peakemi/core/LimitEvaluator.h>
#include <peakemi/core/LimitLineIo.h>
#include <peakemi/core/Logging.h>
#include <peakemi/core/MeasurementUncertainty.h>
#include <peakemi/core/NoiseFloor.h>
#include <peakemi/core/SessionSerializer.h>
#include <peakemi/core/SetupLibrary.h>
#include <peakemi/core/TraceMath.h>
#include <peakemi/core/Version.h>
#include <peakemi/drivers/SimulatedDriver.h>
#include <peakemi/hal/DriverRegistry.h>
#include <peakemi/hal/Scpi.h>
#include <peakemi/hal/TransportFactory.h>
#include <peakemi/hal/UsbTmcTransport.h>
#include <peakemi/hal/VisaTransport.h>
#include <peakemi/reporting/CampaignReportRenderer.h>
#include <peakemi/reporting/CsvExporter.h>
#include <peakemi/reporting/JsonExporter.h>
#include <peakemi/reporting/PdfReportRenderer.h>
#include <peakemi/reporting/ReportTemplateIo.h>
#include <peakemi/reporting/XlsxExporter.h>
#include <peakemi/ui/AboutDialog.h>
#include <peakemi/ui/AnalyzerPanel.h>
#include <peakemi/ui/CalculatorDialog.h>
#include <peakemi/ui/CampaignDock.h>
#include <peakemi/ui/CampaignPlot.h>
#include <peakemi/ui/CommandPalette.h>
#include <peakemi/ui/FixJournalDialog.h>
#include <peakemi/ui/InstrumentDock.h>
#include <peakemi/ui/LiveViewServer.h>
#include <peakemi/ui/LogDock.h>
#include <peakemi/ui/MainWindow.h>
#include <peakemi/ui/MarkersDock.h>
#include <peakemi/ui/NearFieldDialog.h>
#include <peakemi/ui/PainterPlotBackend.h>
#ifdef PEAKEMI_HAVE_AUDIO
#    include <peakemi/ui/ProbeTone.h>
#endif
#include <peakemi/ui/PluginManagerDialog.h>
#include <peakemi/ui/ReportTemplateDialog.h>
#include <peakemi/ui/ResultsDock.h>
#include <peakemi/ui/RunConfigDock.h>
#include <peakemi/ui/RunController.h>
#include <peakemi/ui/RunHistoryDialog.h>
#include <peakemi/ui/ScriptServer.h>
#include <peakemi/ui/SessionPlot.h>
#include <peakemi/ui/SessionSetupDialog.h>
#include <peakemi/ui/SetupLibraryDialog.h>
#include <peakemi/ui/Theme.h>
#include <peakemi/ui/TracesDock.h>
#include <peakemi/ui/TransmissionDialog.h>
#include <peakemi/ui/UpdateDialog.h>
#include <peakemi/ui/WaterfallView.h>

#include <QActionGroup>
#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#ifdef Q_OS_WIN
#    include <qt_windows.h>
#endif
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>

namespace peakemi::ui {
namespace {

/// The item data of a quasi-peak and average pair, before the QP name.
constexpr const char* PairChoice = "pair:";
/// The limit choice that is none at all.
constexpr const char* NoLimitChoice = ":none";

/// "CISPR 32 Class B conducted (AV)" for "... (QP)"; empty for any other.
[[nodiscard]] QString averageCounterpart(const QString& quasiPeak)
{
    if (!quasiPeak.endsWith(QLatin1String("(QP)"))) {
        return {};
    }
    QString average = quasiPeak;
    average.chop(4);
    return average + QStringLiteral("(AV)");
}

[[nodiscard]] QString qs(std::string_view text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

[[nodiscard]] QString phaseName(MeasurementEngine::Phase phase)
{
    switch (phase) {
        case MeasurementEngine::Phase::Idle:
            return QObject::tr("Idle");
        case MeasurementEngine::Phase::Configured:
            return QObject::tr("Configured");
        case MeasurementEngine::Phase::Phase1Sweep:
            return QObject::tr("Phase 1 — scanning");
        case MeasurementEngine::Phase::PeakAnalysis:
            return QObject::tr("Analysing peaks");
        case MeasurementEngine::Phase::Phase2Dwell:
            return QObject::tr("Phase 2 — verifying");
        case MeasurementEngine::Phase::Paused:
            return QObject::tr("Paused");
        case MeasurementEngine::Phase::Finished:
            return QObject::tr("Finished");
        case MeasurementEngine::Phase::Failed:
            return QObject::tr("Failed");
        case MeasurementEngine::Phase::Aborted:
            return QObject::tr("Stopped");
    }
    return {};
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow{parent}
{
    setObjectName(QStringLiteral("mainWindow"));
    resize(1400, 900);

    m_controller = new RunController{this};
    m_session = Session::createNew(std::string{ProjectVersion});
    m_reportTemplate = reporting::report_template::loadDefault();

    m_plot = new PainterPlotBackend{this};
    m_scriptServer = new ScriptServer{
        [this](const QString& command) { return handleScriptCommand(command); }, this};
    connect(m_scriptServer, &ScriptServer::commandReceived, this, [this](const QString& command) {
        log(tr("Script: %1").arg(command));
    });
    // The plot, under a banner that is only there while Live sweeps less
    // than its whole span because the plot is zoomed in.
    auto* centre = new QWidget{this};
    auto* centreLayout = new QVBoxLayout{centre};
    centreLayout->setContentsMargins(0, 0, 0, 0);
    centreLayout->setSpacing(0);
    m_liveZoomBanner = new QFrame{centre};
    m_liveZoomBanner->setObjectName(QStringLiteral("liveZoomBanner"));
    auto* bannerLayout = new QHBoxLayout{m_liveZoomBanner};
    bannerLayout->setContentsMargins(8, 2, 8, 2);
    m_liveZoomText = new QLabel{m_liveZoomBanner};
    m_liveZoomText->setObjectName(QStringLiteral("liveZoomText"));
    bannerLayout->addWidget(m_liveZoomText, 1);
    auto* wholeSpan = new QToolButton{m_liveZoomBanner};
    wholeSpan->setObjectName(QStringLiteral("liveZoomWholeSpan"));
    wholeSpan->setText(tr("Sweep the whole span"));
    connect(wholeSpan, &QToolButton::clicked, this, &MainWindow::sweepWholeSpanInLive);
    bannerLayout->addWidget(wholeSpan);
    m_liveZoomBanner->setVisible(false);
    centreLayout->addWidget(m_liveZoomBanner);
    // Only there after an overload: what happened, and the fix in one click.
    m_overloadBanner = new QFrame{centre};
    m_overloadBanner->setObjectName(QStringLiteral("overloadBanner"));
    auto* overloadLayout = new QHBoxLayout{m_overloadBanner};
    overloadLayout->setContentsMargins(8, 2, 8, 2);
    m_overloadText = new QLabel{m_overloadBanner};
    m_overloadText->setObjectName(QStringLiteral("overloadText"));
    m_overloadText->setWordWrap(true);
    overloadLayout->addWidget(m_overloadText, 1);
    auto* raiseReference = new QToolButton{m_overloadBanner};
    raiseReference->setObjectName(QStringLiteral("overloadRaiseReference"));
    raiseReference->setText(tr("Reference level +10 dB"));
    connect(raiseReference, &QToolButton::clicked, this, [this] { relieveOverload(false); });
    overloadLayout->addWidget(raiseReference);
    auto* raiseAttenuation = new QToolButton{m_overloadBanner};
    raiseAttenuation->setObjectName(QStringLiteral("overloadRaiseAttenuation"));
    raiseAttenuation->setText(tr("Attenuation +10 dB"));
    connect(raiseAttenuation, &QToolButton::clicked, this, [this] { relieveOverload(true); });
    overloadLayout->addWidget(raiseAttenuation);
    auto* dismissOverload = new QToolButton{m_overloadBanner};
    dismissOverload->setObjectName(QStringLiteral("overloadDismiss"));
    dismissOverload->setText(QStringLiteral("✕"));
    dismissOverload->setToolTip(tr("Hide this; the settings stay as they are"));
    connect(dismissOverload, &QToolButton::clicked, m_overloadBanner, &QWidget::hide);
    overloadLayout->addWidget(dismissOverload);
    m_overloadBanner->setVisible(false);
    centreLayout->addWidget(m_overloadBanner);
    // The plot, with what to do next over it while there is nothing on it.
    auto* plotHolder = new QWidget{centre};
    auto* plotGrid = new QGridLayout{plotHolder};
    plotGrid->setContentsMargins(0, 0, 0, 0);
    plotGrid->addWidget(m_plot, 0, 0);
    m_emptyHint = new QFrame{plotHolder};
    m_emptyHint->setObjectName(QStringLiteral("emptyGraphHint"));
    auto* hintLayout = new QVBoxLayout{m_emptyHint};
    hintLayout->setContentsMargins(24, 16, 24, 16);
    m_emptyHintText = new QLabel{m_emptyHint};
    m_emptyHintText->setObjectName(QStringLiteral("emptyGraphHintText"));
    m_emptyHintText->setAlignment(Qt::AlignCenter);
    m_emptyHintText->setWordWrap(true);
    hintLayout->addWidget(m_emptyHintText);
    m_emptyHintButton = new QPushButton{m_emptyHint};
    m_emptyHintButton->setObjectName(QStringLiteral("emptyGraphHintButton"));
    connect(m_emptyHintButton, &QPushButton::clicked, this, [this] {
        if (!m_connected) {
            connectToBench();
        } else if (!runInProgress()) {
            m_liveAction->trigger();
        }
    });
    hintLayout->addWidget(m_emptyHintButton, 0, Qt::AlignHCenter);
    m_emptyHint->setMaximumWidth(460);
    plotGrid->addWidget(m_emptyHint, 0, 0, Qt::AlignCenter);
    centreLayout->addWidget(plotHolder, 1);
    setCentralWidget(centre);
    setAcceptDrops(true);

    // Zooming is a run of wheel steps or drags; the analyzer is retuned once
    // it has paused.
    m_liveZoomTimer = new QTimer{this};
    m_liveZoomTimer->setSingleShot(true);
    m_liveZoomTimer->setInterval(700);
    connect(m_liveZoomTimer, &QTimer::timeout, this, &MainWindow::followZoomInLive);
    connect(m_plot,
            &PainterPlotBackend::referenceLinesChanged,
            this,
            [this](const QVector<PlotReferenceLine>& lines) {
                m_session.referenceLines = referenceLinesOf(lines);
                m_dirty = true;
                updateWindowTitle();
            });
    connect(m_plot, &PainterPlotBackend::frequencyViewChangedByUser, this, [this] {
        if (!m_live) {
            return;
        }
        m_liveZoomedByUser = true;
        if (m_followZoomAction->isChecked()) {
            m_liveZoomTimer->start();
        }
    });

    createActions();
    // Unsaved work kept aside every minute, so a crash does not take it.
    m_recoveryTimer = new QTimer{this};
    m_recoveryTimer->setObjectName(QStringLiteral("recoveryTimer"));
    m_recoveryTimer->setInterval(60000);
    connect(m_recoveryTimer, &QTimer::timeout, this, &MainWindow::writeRecovery);
    m_recoveryTimer->start();
    createMenus();
    // The panels first: the bar offers the test plan's switch.
    createDocks();
    findChild<QAction*>(QStringLiteral("actionScripting"))
        ->setChecked(QSettings{}.value(QStringLiteral("scripting/enabled"), false).toBool());
    createToolBar();
    createStatusBar();
    restoreLayout();
    // The run settings are in place now: the front panel shows them from the start.
    refreshAnalyzerPanel();

    connect(
        m_controller, &RunController::connectionChanged, this, &MainWindow::onConnectionChanged);
    connect(m_controller, &RunController::phaseChanged, this, &MainWindow::onPhaseChanged);
    connect(m_controller, &RunController::traceAcquired, this, &MainWindow::onTraceAcquired);
    connect(
        m_controller, &RunController::liveSweepProgress, this, &MainWindow::onLiveSweepProgress);
    connect(m_controller, &RunController::liveSpanApplied, this, &MainWindow::onLiveSpanApplied);
    connect(m_controller, &RunController::peaksFlagged, this, &MainWindow::onPeaksFlagged);
    connect(m_controller, &RunController::pointMeasured, this, &MainWindow::onPointMeasured);
    connect(m_controller, &RunController::progress, this, &MainWindow::onProgress);
    connect(m_controller, &RunController::runFailed, this, &MainWindow::onRunFailed);
    connect(m_controller, &RunController::runFinished, this, &MainWindow::onRunFinished);
    connect(m_controller,
            &RunController::settingsReadBack,
            this,
            [this](const SweepParams& requested, const SweepParams& applied) {
                m_analyzerPanel->showReadBack(requested, applied);
            });
    connect(m_controller, &RunController::runEnded, this, [this] {
        m_runPending = false;
        updateActionStates();
    });
    connect(m_controller, &RunController::overloadDetected, this, [this](const QString& message) {
        // Kept with the measurement it bears on, and in sight.
        m_session.warnings.push_back(message.toStdString());
        statusBar()->showMessage(tr("Overload: %1").arg(message), 20000);
        m_plot->setOverloadWarning(true);
        m_overloadText->setText(message);
        m_overloadBanner->setVisible(true);
    });
    connect(m_controller, &RunController::screenCaptured, this, [this](const QByteArray& image) {
        AnalyzerScreen screen;
        screen.takenAt = std::chrono::system_clock::now();
        screen.title =
            tr("Analyzer screen, %1")
                .arg(QLocale{}.toString(QDateTime::currentDateTime(), QLocale::ShortFormat))
                .toStdString();
        screen.image.resize(static_cast<std::size_t>(image.size()));
        std::memcpy(screen.image.data(), image.constData(), screen.image.size());
        m_session.screens.push_back(screen);
        m_dirty = true;
        updateWindowTitle();
        log(tr("%1 kept with the session.").arg(QString::fromStdString(screen.title)));
        showAnalyzerScreen(screen);
    });
    connect(m_controller, &RunController::screenCaptureFailed, this, [this](const QString& reason) {
        log(tr("The analyzer's screen could not be captured: %1").arg(reason));
        QMessageBox::warning(this, tr("Analyzer screenshot"), reason);
    });
    connect(m_controller, &RunController::analyzerPreset, this, [this] {
        m_plot->setOverloadWarning(false);
        m_overloadBanner->setVisible(false);
        log(tr("The analyzer is back at its default settings. The next scan sets what it "
               "needs."));
        statusBar()->showMessage(tr("Analyzer reset"), 5000);
    });
    connect(
        m_controller, &RunController::analyzerPresetFailed, this, [this](const QString& reason) {
            log(tr("The analyzer could not be reset: %1").arg(reason));
            QMessageBox::warning(this, tr("Reset the analyzer"), reason);
        });
    connect(
        m_plot, &PainterPlotBackend::labelsChanged, this, [this](const QVector<PlotLabel>& labels) {
            m_session.labels = graphLabels(labels);
            m_dirty = true;
            updateWindowTitle();
        });
    connect(m_controller, &RunController::logMessage, this, &MainWindow::log);
    connect(m_controller, &RunController::rawResponse, this, [this](const QString& response) {
        m_logDock->appendConsole(response);
    });
    connect(m_controller,
            &RunController::instrumentIdentified,
            this,
            [this](const InstrumentId& identity) {
                m_instrumentName = QString::fromStdString(identity.displayName());
                m_analyzerPanel->setDevice(
                    m_instrumentName,
                    m_connectedTo ? QString::fromStdString(m_connectedTo->displayName())
                                  : QString{});

                refreshInstrumentButton();
                setInstrumentStatus(QString::fromStdString(identity.displayName()), true);
                log(tr("Connected to %1").arg(QString::fromStdString(identity.displayName())));
            });

    connect(
        m_plot, &PainterPlotBackend::cursorMoved, this, [this](double frequency, double amplitude) {
            m_cursorStatus->setText(tr("%1 MHz    %2 %3")
                                        .arg(frequency / 1e6, 0, 'f', 4)
                                        .arg(amplitude, 0, 'f', 1)
                                        .arg(qs(amplitudeUnitKey(AmplitudeUnit::dBuV))));
        });

    // Approved plugins contribute drivers before the first connection attempt.
    if (python::PluginRegistry::isSupported()) {
        m_plugins.rescan();
        m_plugins.publishToDriverRegistry();
        const auto loaded = std::count_if(m_plugins.plugins().begin(),
                                          m_plugins.plugins().end(),
                                          [](const python::DiscoveredPlugin& plugin) {
                                              return plugin.state == python::PluginState::Loaded;
                                          });
        if (loaded > 0) {
            log(tr("%n driver plugin(s) loaded.", nullptr, static_cast<int>(loaded)));
        }
    }

    m_session.config = m_configDock->configuration();
    m_controller->setConfiguration(m_session.config);
    // The bench chosen last time, ready but not yet connected: connecting is
    // one click on the instrument button.
    refreshBenches(QSettings{}.value(QStringLiteral("bench/setupId")).toString());
    if (m_benchSetup->currentIndex() > 0) {
        applySetupToSession(m_benches[static_cast<std::size_t>(m_benchSetup->currentIndex() - 1)],
                            false);
        m_dirty = false;
    }
    refreshLimitChoice();
    refreshInstrumentButton();
    updatePlotSettings();
    updateActionStates();
    updateWindowTitle();
    log(tr("PeakEmi %1 started. Connect the simulated analyzer to try a run without hardware.")
            .arg(qs(ProjectVersion)));
}

MainWindow::~MainWindow()
{
    // The run controller is a child object, so it is still alive when ~QObject
    // tears the children down — and its own destructor emits connectionChanged
    // while disconnecting the instrument. By then the MainWindow half of this
    // object is gone, and delivering that signal would call into a destroyed
    // receiver. Sever the wiring first, then stop the run.
    m_controller->disconnect(this);
    m_controller->abort();
}

void MainWindow::createActions()
{
    m_settingsAction = new QAction{tr("Run se&ttings…"), this};
    m_settingsAction->setIconText(tr("Settings"));
    m_settingsAction->setObjectName(QStringLiteral("actionRunSettings"));
    m_settingsAction->setToolTip(tr("Span, bandwidths, detectors, peak search, dwell, limit "
                                    "lines, corrections and commands around a run"));
    m_settingsAction->setShortcut(QKeySequence{tr("Ctrl+,")});
    connect(m_settingsAction, &QAction::triggered, this, [this] {
        m_settingsDialog->show();
        m_settingsDialog->raise();
        m_settingsDialog->activateWindow();
    });
    m_newAction = new QAction{tr("&New session"), this};
    m_newAction->setObjectName(QStringLiteral("actionNewSession"));
    m_newAction->setShortcut(QKeySequence::New);
    connect(m_newAction, &QAction::triggered, this, &MainWindow::newSession);

    m_openAction = new QAction{tr("&Open session…"), this};
    m_openAction->setObjectName(QStringLiteral("actionOpenSession"));
    m_openAction->setShortcut(QKeySequence::Open);
    connect(m_openAction, &QAction::triggered, this, &MainWindow::openSession);

    m_saveAction = new QAction{tr("&Save session"), this};
    m_saveAction->setObjectName(QStringLiteral("actionSaveSession"));
    m_saveAction->setShortcut(QKeySequence::Save);
    connect(m_saveAction, &QAction::triggered, this, [this] { (void)saveSession(); });

    m_saveAsAction = new QAction{tr("Save session &as…"), this};
    m_saveAsAction->setObjectName(QStringLiteral("actionSaveSessionAs"));
    m_saveAsAction->setShortcut(QKeySequence::SaveAs);
    connect(m_saveAsAction, &QAction::triggered, this, [this] { (void)saveSessionAs(); });

    m_metadataAction = new QAction{tr("EUT and operator &details…"), this};
    m_metadataAction->setObjectName(QStringLiteral("actionSessionMetadata"));
    connect(m_metadataAction, &QAction::triggered, this, &MainWindow::editSessionMetadata);

    m_exportResultsAction = new QAction{tr("&Results as CSV…"), this};
    m_exportResultsAction->setObjectName(QStringLiteral("actionExportResults"));
    connect(m_exportResultsAction, &QAction::triggered, this, &MainWindow::exportResultsCsv);

    m_exportTraceAction = new QAction{tr("&Trace as CSV…"), this};
    m_exportTraceAction->setObjectName(QStringLiteral("actionExportTrace"));
    connect(m_exportTraceAction, &QAction::triggered, this, &MainWindow::exportTraceCsv);

    m_exportPlotAction = new QAction{tr("&Plot as PNG or SVG…"), this};
    m_exportPlotAction->setObjectName(QStringLiteral("actionExportPlot"));
    connect(m_exportPlotAction, &QAction::triggered, this, &MainWindow::exportPlotImage);

    m_exportResultsJsonAction = new QAction{tr("Results as &JSON…"), this};
    m_exportResultsJsonAction->setObjectName(QStringLiteral("actionExportResultsJson"));
    connect(m_exportResultsJsonAction, &QAction::triggered, this, &MainWindow::exportResultsJson);

    m_reportTemplateAction = new QAction{tr("Report &template…"), this};
    m_reportTemplateAction->setObjectName(QStringLiteral("actionReportTemplate"));
    connect(m_reportTemplateAction, &QAction::triggered, this, &MainWindow::editReportTemplate);

    m_reportAction = new QAction{tr("Generate PDF re&port…"), this};
    m_reportAction->setObjectName(QStringLiteral("actionReport"));
    connect(m_reportAction, &QAction::triggered, this, &MainWindow::exportPdfReport);

    m_quitAction = new QAction{tr("&Quit"), this};
    m_quitAction->setObjectName(QStringLiteral("actionQuit"));
    m_quitAction->setShortcut(QKeySequence::Quit);
    m_quitAction->setMenuRole(QAction::QuitRole);
    connect(m_quitAction, &QAction::triggered, this, &QWidget::close);

    m_startAction = new QAction{tr("&Start run"), this};
    m_startAction->setObjectName(QStringLiteral("actionStartRun"));
    m_startAction->setShortcut(QKeySequence{Qt::Key_F5});
    connect(m_startAction, &QAction::triggered, this, &MainWindow::startRun);

    m_liveAction = new QAction{tr("&Live"), this};
    m_liveAction->setObjectName(QStringLiteral("actionLive"));
    m_liveAction->setCheckable(true);
    m_liveAction->setShortcut(QKeySequence{Qt::Key_F7});
    m_liveAction->setToolTip(tr("Sweep the span again and again until stopped, to watch an "
                                "emission change while a probe is moved or a fix tried (F7)"));
    connect(m_liveAction, &QAction::toggled, this, &MainWindow::toggleLive);

    m_snapshotAction = new QAction{tr("Snapshot with a &comment…"), this};
    m_snapshotAction->setObjectName(QStringLiteral("actionSnapshot"));
    m_snapshotAction->setShortcut(QKeySequence{Qt::Key_F9});
    m_snapshotAction->setToolTip(
        tr("Keep what the graph shows now, with the markers and a word on what was going on -- "
           "the cable moved, a ferrite on -- for the report's Live observations (F9)"));
    connect(m_snapshotAction, &QAction::triggered, this, &MainWindow::takeSnapshot);

    m_probeToneAction = new QAction{tr("Probe &tone"), this};
    m_probeToneAction->setObjectName(QStringLiteral("actionProbeTone"));
    m_probeToneAction->setCheckable(true);
    m_probeToneAction->setShortcut(QKeySequence{Qt::Key_F8});
#ifdef PEAKEMI_HAVE_AUDIO
    m_probeTone = new ProbeTone{this};
    m_probeToneAction->setToolTip(
        tr("In Live, a tone that rises with the highest level on the graph: move a near-field "
           "probe over the board and listen instead of watching (F8)"));
    connect(m_probeToneAction, &QAction::toggled, this, [this](bool on) {
        if (!on) {
            m_probeTone->stop();
        } else if (m_live) {
            startProbeTone();
        } else {
            log(tr("Probe tone on: it sounds while Live runs (F7)."));
        }
    });
#else
    m_probeToneAction->setEnabled(false);
    m_probeToneAction->setToolTip(
        tr("This PeakEmi was built without Qt Multimedia, so it plays no sound."));
#endif

    m_catchAction = new QAction{tr("&Catch intermittent emissions"), this};
    m_catchAction->setObjectName(QStringLiteral("actionCatcher"));
    m_catchAction->setCheckable(true);
    m_catchAction->setChecked(QSettings{}.value(QStringLiteral("live/catch"), false).toBool());
    m_catchAction->setToolTip(
        tr("In Live, keep every sweep in which something goes over the limit where it usually "
           "is under it, or rises %1 dB above its usual level, with the time it happened")
            .arg(m_catcher.riseThreshold(), 0, 'f', 0));
    connect(m_catchAction, &QAction::toggled, this, [this](bool on) {
        QSettings{}.setValue(QStringLiteral("live/catch"), on);
        m_catcher.reset();
        if (on && m_live) {
            log(tr("Catching intermittent emissions: the usual level is learnt from the next "
                   "%n sweep(s).",
                   nullptr,
                   IntermittentCatcher::LearningSweeps));
        }
    });

    m_fastPreviewAction = new QAction{tr("Fast &preview"), this};
    m_fastPreviewAction->setObjectName(QStringLiteral("actionFastPreview"));
    m_fastPreviewAction->setCheckable(true);
    m_fastPreviewAction->setChecked(
        QSettings{}.value(QStringLiteral("live/fastPreview"), true).toBool());
    m_fastPreviewAction->setToolTip(
        tr("In Live, a quick look: the coarsest bandwidth that takes each band in one sweep, "
           "the peak detector and the analyzer's own sweep time, so a change shows in seconds. "
           "A scan always measures with the full settings."));
    connect(m_fastPreviewAction, &QAction::toggled, this, [this](bool on) {
        QSettings{}.setValue(QStringLiteral("live/fastPreview"), on);
        if (m_live) {
            m_controller->setLiveSettings(liveSettings(m_configDock->configuration()));
            log(on ? tr("Live: fast preview from the next sweep.")
                   : tr("Live: the full settings from the next sweep."));
        }
    });

    m_followZoomAction = new QAction{tr("Live &follows the zoom"), this};
    m_followZoomAction->setObjectName(QStringLiteral("actionFollowZoom"));
    m_followZoomAction->setCheckable(true);
    m_followZoomAction->setChecked(
        QSettings{}.value(QStringLiteral("live/followZoom"), true).toBool());
    m_followZoomAction->setToolTip(
        tr("In Live, sweep only the span zoomed in on: fewer segments, so a faster sweep. "
           "Zoom out to sweep the whole span again."));
    connect(m_followZoomAction, &QAction::toggled, this, [this](bool on) {
        QSettings{}.setValue(QStringLiteral("live/followZoom"), on);
        if (!m_live) {
            return;
        }
        if (on) {
            followZoomInLive();
        } else {
            sweepWholeSpanInLive();
        }
    });

    m_minHoldAction = new QAction{tr("Mi&n hold"), this};
    m_minHoldAction->setObjectName(QStringLiteral("actionMinHold"));
    m_minHoldAction->setCheckable(true);
    m_minHoldAction->setToolTip(tr("Keep the lowest level of every live sweep: what is always "
                                   "there, without what comes and goes"));
    m_averageAction = new QAction{tr("A&verage"), this};
    m_averageAction->setObjectName(QStringLiteral("actionAverage"));
    m_averageAction->setCheckable(true);
    m_averageAction->setToolTip(tr("Average the last 10 live sweeps, in dB: a steadier trace "
                                   "over the noise"));
    m_maxHoldAction = new QAction{tr("&Max hold"), this};
    m_maxHoldAction->setObjectName(QStringLiteral("actionMaxHold"));
    m_maxHoldAction->setCheckable(true);
    m_maxHoldAction->setToolTip(tr("Keep the highest level of every live sweep; switch it off "
                                   "and on to start again"));
    // One of the three at a time, or none.
    auto* holds = new QActionGroup{this};
    holds->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    for (auto* action : {m_maxHoldAction, m_minHoldAction, m_averageAction}) {
        holds->addAction(action);
        connect(action, &QAction::toggled, this, [this] { resetHeldTrace(); });
    }

    m_pauseAction = new QAction{tr("&Pause"), this};
    m_pauseAction->setObjectName(QStringLiteral("actionPauseRun"));
    m_pauseAction->setShortcut(QKeySequence{Qt::Key_F6});
    connect(m_pauseAction, &QAction::triggered, this, &MainWindow::togglePause);

    m_abortAction = new QAction{tr("&Stop"), this};
    m_abortAction->setObjectName(QStringLiteral("actionAbortRun"));
    m_abortAction->setShortcut(QKeySequence{Qt::Key_Escape});
    connect(m_abortAction, &QAction::triggered, this, &MainWindow::abortRun);

    m_disconnectAction = new QAction{tr("&Disconnect instrument"), this};
    m_disconnectAction->setObjectName(QStringLiteral("actionDisconnect"));
    connect(m_disconnectAction, &QAction::triggered, this, [this] {
        m_controller->disconnectInstrument();
    });

    m_logFrequencyAction = new QAction{tr("&Logarithmic frequency axis"), this};
    m_logFrequencyAction->setObjectName(QStringLiteral("actionLogFrequencyAxis"));
    m_logFrequencyAction->setCheckable(true);
    connect(m_logFrequencyAction, &QAction::toggled, this, [this](bool logarithmic) {
        m_plot->setLogarithmicFrequency(logarithmic);
    });

    m_autoScaleAction = new QAction{tr("&Auto scale plot"), this};
    m_autoScaleAction->setObjectName(QStringLiteral("actionAutoScale"));
    m_autoScaleAction->setShortcut(QKeySequence{Qt::Key_Home});
    connect(m_autoScaleAction, &QAction::triggered, this, [this] { m_plot->autoScale(); });

    m_findCommandAction = new QAction{tr("&Find a command…"), this};
    m_findCommandAction->setObjectName(QStringLiteral("actionFindCommand"));
    m_findCommandAction->setShortcut(QKeySequence{Qt::CTRL | Qt::Key_K});
    m_findCommandAction->setToolTip(
        tr("Find any command by typing a few letters of what you want to do (Ctrl+K)"));
    connect(m_findCommandAction, &QAction::triggered, this, &MainWindow::findCommand);

    m_pluginManagerAction = new QAction{tr("Manage driver &plugins…"), this};
    m_pluginManagerAction->setObjectName(QStringLiteral("actionPluginManager"));
    connect(m_pluginManagerAction, &QAction::triggered, this, &MainWindow::showPluginManager);

    m_aboutAction = new QAction{tr("&About PeakEmi"), this};
    m_aboutAction->setObjectName(QStringLiteral("actionAbout"));
    m_aboutAction->setMenuRole(QAction::AboutRole);
    connect(m_aboutAction, &QAction::triggered, this, &MainWindow::showAboutDialog);

    m_aboutQtAction = new QAction{tr("About &Qt"), this};
    m_aboutQtAction->setObjectName(QStringLiteral("actionAboutQt"));
    m_aboutQtAction->setMenuRole(QAction::AboutQtRole);
    connect(m_aboutQtAction, &QAction::triggered, qApp, &QApplication::aboutQt);

    m_updates = new UpdateChecker{
        QString::fromUtf8(ProjectVersion.data(), static_cast<qsizetype>(ProjectVersion.size())),
        this};
    // For trying the updater against a release list of one's own, not GitHub's
    // (docs/updates.md); the checksum check applies all the same.
    if (const auto url = qEnvironmentVariable("PEAKEMI_UPDATE_URL"); !url.isEmpty()) {
        m_updates->setApiUrl(QUrl{url});
    }
    m_checkUpdatesAction = new QAction{tr("Check for &updates…"), this};
    m_checkUpdatesAction->setObjectName(QStringLiteral("actionCheckUpdates"));
    connect(m_checkUpdatesAction, &QAction::triggered, this, [this] { checkForUpdates(false); });
    m_autoUpdateAction = new QAction{tr("Check for updates at start-up"), this};
    m_autoUpdateAction->setObjectName(QStringLiteral("actionAutoUpdate"));
    m_autoUpdateAction->setCheckable(true);
    m_autoUpdateAction->setChecked(
        QSettings{}.value(QStringLiteral("updates/checkAtStartup"), true).toBool());
    m_autoUpdateAction->setToolTip(tr("At every start, ask GitHub whether a newer PeakEmi is "
                                      "out. Nothing is downloaded until you ask for it."));
    connect(m_autoUpdateAction, &QAction::toggled, this, [](bool on) {
        QSettings{}.setValue(QStringLiteral("updates/checkAtStartup"), on);
    });
    m_reconnectAtStartAction = new QAction{tr("Connect the last analyzer at start-up"), this};
    m_reconnectAtStartAction->setObjectName(QStringLiteral("actionReconnectAtStart"));
    m_reconnectAtStartAction->setCheckable(true);
    m_reconnectAtStartAction->setChecked(
        QSettings{}.value(QStringLiteral("connection/reconnectAtStart"), true).toBool());
    m_reconnectAtStartAction->setStatusTip(
        tr("At every start, connect the analyzer PeakEmi was connected to last time"));
    connect(m_reconnectAtStartAction, &QAction::toggled, this, [](bool on) {
        QSettings{}.setValue(QStringLiteral("connection/reconnectAtStart"), on);
    });
    connect(m_updates, &UpdateChecker::updateAvailable, this, [this](const ReleaseInfo& release) {
        m_availableUpdate = release;
        m_updateButton->setText(tr("PeakEmi %1 is available").arg(release.version));
        m_updateButton->setVisible(true);
        log(tr("PeakEmi %1 is available: Help ▸ Check for updates.").arg(release.version));
        if (!m_quietUpdateCheck) {
            offerUpdate(release);
        }
    });
    connect(m_updates, &UpdateChecker::upToDate, this, [this](const QString& latest) {
        if (!m_quietUpdateCheck) {
            QMessageBox::information(
                this, tr("Check for updates"), tr("This is the latest PeakEmi (%1).").arg(latest));
        }
    });
    connect(m_updates, &UpdateChecker::checkFailed, this, [this](const QString& reason) {
        if (m_quietUpdateCheck) {
            log(tr("Could not check for updates: %1").arg(reason));
            return;
        }
        QMessageBox::warning(this,
                             tr("Check for updates"),
                             tr("Could not reach GitHub to check for updates: %1").arg(reason));
    });
}

void MainWindow::createMenus()
{
    auto* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(m_newAction);
    fileMenu->addAction(m_openAction);
    m_recentMenu = fileMenu->addMenu(tr("Open &recent"));
    m_recentMenu->setObjectName(QStringLiteral("menuRecent"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::fillRecentMenu);
    fileMenu->addAction(m_saveAction);
    fileMenu->addAction(m_saveAsAction);
    auto* folder =
        fileMenu->addAction(tr("Sessions &folder…"), this, &MainWindow::chooseSessionsFolder);
    folder->setObjectName(QStringLiteral("actionSessionsFolder"));
    folder->setStatusTip(tr("Where Save puts a new session, named after its EUT and the time"));
    fileMenu->addSeparator();
    fileMenu->addAction(m_metadataAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_reportAction);
    // Every export in one place, the report template with them.
    auto* exportMenu = fileMenu->addMenu(tr("&Export"));
    exportMenu->setObjectName(QStringLiteral("menuExport"));
    exportMenu->addAction(m_exportResultsAction);
    exportMenu->addAction(m_exportResultsJsonAction);
    auto* excel = exportMenu->addAction(tr("&Excel workbook…"), this, [this] {
        const auto path = QFileDialog::getSaveFileName(this,
                                                       tr("Export to Excel"),
                                                       QStringLiteral("session.xlsx"),
                                                       tr("Excel workbooks (*.xlsx)"));
        if (path.isEmpty()) {
            return;
        }
        if (auto status = reporting::xlsx::write(m_session, path); !status) {
            QMessageBox::warning(
                this, tr("Export to Excel"), QString::fromStdString(status.error().message()));
            return;
        }
        log(tr("Workbook written to %1").arg(path));
    });
    excel->setObjectName(QStringLiteral("actionExportExcel"));
    excel->setStatusTip(tr("The summary, the verified points, the comparison and the trace, a "
                           "sheet each"));
    exportMenu->addAction(m_exportTraceAction);
    exportMenu->addAction(m_exportPlotAction);
    exportMenu->addSeparator();
    exportMenu->addAction(m_reportTemplateAction);
    fileMenu->addSeparator();
    // Before and after: sessions, positions and DUT off/on side by side.
    auto* compareMenu = fileMenu->addMenu(tr("Co&mpare"));
    compareMenu->setObjectName(QStringLiteral("menuCompare"));
    auto* compare = compareMenu->addAction(
        tr("Compare with an earlier session…"), this, &MainWindow::compareWithSession);
    compare->setObjectName(QStringLiteral("actionCompare"));
    compare->setStatusTip(tr("Each verified peak before and after a fix, and how much it changed; "
                             "also in the report"));
    auto* showCompared =
        compareMenu->addAction(tr("Show the comparison"), this, &MainWindow::showComparison);
    showCompared->setObjectName(QStringLiteral("actionShowComparison"));
    connect(compareMenu, &QMenu::aboutToShow, showCompared, [this, showCompared] {
        showCompared->setEnabled(m_session.before.has_value());
    });
    auto* worst = compareMenu->addAction(
        tr("Worst case of sessions…"), this, &MainWindow::worstCaseOfSessions);
    worst->setObjectName(QStringLiteral("actionWorstCase"));
    worst->setStatusTip(tr("Horizontal and vertical, or table positions: the worst point per "
                           "frequency of several runs, with where it was measured"));
    auto* openComparison = compareMenu->addAction(tr("Open DUT comparison…"), this, [this] {
        if (runInProgress())
            return;
        const auto directory =
            QFileDialog::getExistingDirectory(this, tr("Open DUT comparison folder"));
        if (!directory.isEmpty()) {
            if (auto loaded = loadDutComparison(directory); !loaded) {
                QMessageBox::warning(this,
                                     tr("Cannot load comparison"),
                                     QString::fromStdString(loaded.error().message()));
            }
        }
    });
    openComparison->setObjectName(QStringLiteral("actionOpenDutComparison"));
    auto* history = fileMenu->addAction(tr("Run &history…"), this, [this] {
        // The autosaves, where every run is, and the folders sessions were
        // saved in.
        const auto autosaves = QFileInfo{autosavePathFor(QStringLiteral("x"))}.absolutePath();
        RunHistoryDialog dialog{RunHistoryDialog::folders(autosaves), this};
        connect(&dialog, &RunHistoryDialog::openRequested, this, [this](const QString& path) {
            if (confirmDiscardChanges()) {
                openSessionFile(path);
            }
        });
        dialog.exec();
    });
    history->setObjectName(QStringLiteral("actionRunHistory"));
    history->setShortcut(QKeySequence{tr("Ctrl+H")});
    history->setStatusTip(tr("Every saved run per equipment, with its worst margin over time"));
    fileMenu->addSeparator();
    fileMenu->addAction(m_quitAction);

    auto* runMenu = menuBar()->addMenu(tr("&Run"));
    runMenu->addAction(m_startAction);
    runMenu->addAction(m_liveAction);
    runMenu->addAction(m_snapshotAction);
    // Shown only while a run is going.
    runMenu->addAction(m_pauseAction);
    runMenu->addAction(m_abortAction);
    runMenu->addSeparator();
    // What the live trace shows: one of the three, or the sweep itself.
    m_traceModeMenu = runMenu->addMenu(tr("Trace &mode"));
    m_traceModeMenu->setObjectName(QStringLiteral("menuTraceMode"));
    m_traceModeMenu->addAction(m_maxHoldAction);
    m_traceModeMenu->addAction(m_minHoldAction);
    m_traceModeMenu->addAction(m_averageAction);
    m_traceModeMenu->addSeparator();
    auto* noHold = m_traceModeMenu->addAction(tr("&Each sweep (no hold)"), this, [this] {
        for (auto* action : {m_maxHoldAction, m_minHoldAction, m_averageAction}) {
            action->setChecked(false);
        }
    });
    noHold->setObjectName(QStringLiteral("actionNoHold"));
    auto* liveOptions = runMenu->addMenu(tr("Live &options"));
    liveOptions->setObjectName(QStringLiteral("menuLiveOptions"));
    liveOptions->addAction(m_fastPreviewAction);
    liveOptions->addAction(m_followZoomAction);
    liveOptions->addAction(m_probeToneAction);
    liveOptions->addAction(m_catchAction);
    liveOptions->addSeparator();
    auto* observations =
        liveOptions->addAction(tr("Live &observations…"), this, &MainWindow::showSnapshots);
    observations->setObjectName(QStringLiteral("actionLiveObservations"));
    auto* caught = liveOptions->addAction(tr("Caught &emissions…"), this, &MainWindow::showCatches);
    caught->setObjectName(QStringLiteral("actionCaughtEmissions"));
    runMenu->addSeparator();
#ifdef Q_OS_WIN
    auto* comparisonTemplate = runMenu->addAction(
        tr("DUT off/on comparison…"), this, &MainWindow::runDutComparisonTemplate);
    comparisonTemplate->setObjectName(QStringLiteral("actionDutComparisonTemplate"));
#endif
    auto* wholePlan =
        runMenu->addAction(tr("Run the whole test &plan…"), this, &MainWindow::runWholePlan);
    wholePlan->setObjectName(QStringLiteral("actionRunWholePlan"));
    wholePlan->setStatusTip(tr("Every test of the campaign in turn, each prepared with a prompt "
                               "-- switch the LISN line, turn the antenna -- and filed under it"));
    auto* journal = runMenu->addAction(tr("Fix &journal…"), this, &MainWindow::showFixJournal);
    journal->setObjectName(QStringLiteral("actionFixJournal"));
    journal->setStatusTip(tr("Log each fix tried before the run that measures it; the report "
                             "lists what each one gained"));
    runMenu->addSeparator();
    // Checking the bench rather than measuring the equipment.
    auto* benchMenu = runMenu->addMenu(tr("&Bench"));
    benchMenu->setObjectName(QStringLiteral("menuBench"));
    auto* ambient = benchMenu->addAction(tr("&Ambient scan…"), this, &MainWindow::runAmbientScan);
    ambient->setObjectName(QStringLiteral("actionAmbientScan"));
    ambient->setStatusTip(tr("Scan with the equipment under test switched off; verified points "
                             "the ambient comes within 6 dB of are marked \"ambient\""));
    auto* clearAmbient = benchMenu->addAction(tr("Clear ambient"), this, [this] {
        m_session.ambient.reset();
        m_plot->removeSeries(QStringLiteral("ambient"));
        markAmbientPoints();
        m_dirty = true;
        updateWindowTitle();
    });
    clearAmbient->setObjectName(QStringLiteral("actionClearAmbient"));
    auto* transmission = benchMenu->addAction(tr("Measure a &cable or attenuator…"), this, [this] {
        if (!analyzerFreeFor(tr("Measuring a cable or attenuator"))) {
            return;
        }
        const auto unit = m_controller->configuration().limits.empty()
                              ? AmplitudeUnit::dBuV
                              : m_controller->configuration().limits.front().unit;
        TransmissionDialog dialog{m_controller,
                                  m_configDock->configuration(),
                                  m_session.setup,
                                  unit == AmplitudeUnit::dBm ? AmplitudeUnit::dBm
                                                             : AmplitudeUnit::dBuV,
                                  this};
        connect(
            &dialog,
            &TransmissionDialog::correctionForDevice,
            this,
            [this](const CorrectionTable& table, int device) {
                if (!m_session.setup ||
                    device >= static_cast<int>(m_session.setup->devices.size()) || device < 0)
                {
                    return;
                }
                auto setup = *m_session.setup;
                setup.devices[static_cast<std::size_t>(device)].correction = table;
                setup.modifiedAt = std::chrono::system_clock::now();
                storeSetup(setup);
                applySetupToSession(setup);
                log(tr("'%1' measured with the tracking generator is on the set-up's %2.")
                        .arg(QString::fromStdString(table.name),
                             QString::fromStdString(
                                 setup.devices[static_cast<std::size_t>(device)].equipment.role)));
            });
        dialog.exec();
    });
    transmission->setObjectName(QStringLiteral("actionMeasureTransmission"));
    transmission->setStatusTip(tr("A cable, attenuator or limiter measured with the analyzer's "
                                  "tracking generator, as a correction table"));
    auto* benchCheck = benchMenu->addAction(tr("&Bench check…"), this, &MainWindow::runBenchCheck);
    benchCheck->setObjectName(QStringLiteral("actionBenchCheck"));
    benchCheck->setStatusTip(tr("Measure the reference source -- a comb generator -- and check the "
                                "bench still reads what it did"));
    auto* noiseFloor =
        benchMenu->addAction(tr("&Noise floor check…"), this, &MainWindow::runNoiseFloorCheck);
    noiseFloor->setObjectName(QStringLiteral("actionNoiseFloor"));
    noiseFloor->setStatusTip(tr("Scan the bench's own noise and check it stays 6 dB under the "
                                "limit, so a pass means something"));
    // In the Analyzer menu, with the rest that acts on the analyzer itself.
    auto* screen = new QAction{tr("Analyzer scree&nshot"), this};
    connect(screen, &QAction::triggered, this, &MainWindow::captureAnalyzerScreen);
    screen->setObjectName(QStringLiteral("actionAnalyzerScreen"));
    screen->setStatusTip(tr("The analyzer's own screen, kept with the session and printed in "
                            "its report"));
    auto* reset = new QAction{tr("&Reset the analyzer…"), this};
    connect(reset, &QAction::triggered, this, &MainWindow::resetAnalyzer);
    reset->setObjectName(QStringLiteral("actionResetAnalyzer"));
    reset->setStatusTip(tr("Every analyzer setting back to its defaults, without switching it "
                           "off and on"));
    // Where the next run is made from, carried by its points.
    auto* positionMenu = runMenu->addMenu(tr("&Position"));
    positionMenu->setObjectName(QStringLiteral("menuPosition"));
    auto* positions = new QActionGroup{positionMenu};
    for (const auto& name : {QString{}, tr("Horizontal"), tr("Vertical")}) {
        auto* action = positionMenu->addAction(name.isEmpty() ? tr("None") : name);
        action->setCheckable(true);
        action->setChecked(name.isEmpty());
        action->setData(name);
        positions->addAction(action);
        connect(action, &QAction::triggered, this, [this, name] { setPosition(name); });
    }
    auto* otherPosition = positionMenu->addAction(tr("Other…"));
    otherPosition->setCheckable(true);
    positions->addAction(otherPosition);
    connect(otherPosition, &QAction::triggered, this, [this] {
        bool ok = false;
        const auto text = QInputDialog::getText(this,
                                                tr("Position"),
                                                tr("Where the next run is made from:"),
                                                QLineEdit::Normal,
                                                QString::fromStdString(m_session.meta.position),
                                                &ok);
        if (ok) {
            setPosition(text.trimmed());
        }
    });
    // The analyzer and how it sweeps: connecting it, its settings, the
    // benches they are kept in.
    auto* analyzerMenu = menuBar()->addMenu(tr("&Analyzer"));
    analyzerMenu->setObjectName(QStringLiteral("menuAnalyzer"));
    m_instrumentsAction =
        analyzerMenu->addAction(tr("&Instruments…"), this, [this] { m_instrumentDialog->show(); });
    m_instrumentsAction->setObjectName(QStringLiteral("actionInstruments"));
    m_instrumentsAction->setStatusTip(tr("Find and connect an analyzer"));
    analyzerMenu->addAction(m_disconnectAction);
    analyzerMenu->addAction(m_reconnectAtStartAction);
    analyzerMenu->addSeparator();
    analyzerMenu->addAction(m_settingsAction);
    m_undoSettingsAction =
        analyzerMenu->addAction(tr("&Undo settings change"), this, &MainWindow::undoSettingsChange);
    m_undoSettingsAction->setObjectName(QStringLiteral("actionUndoSettings"));
    m_undoSettingsAction->setShortcut(QKeySequence::Undo);
    m_undoSettingsAction->setStatusTip(
        tr("The run settings as they were before the last change: reference level, "
           "attenuation, span, limit lines and the rest"));
    m_undoSettingsAction->setEnabled(false);
    m_analyzerSettingsAction =
        analyzerMenu->addAction(tr("&Analyzer settings…"), this, &MainWindow::showAnalyzerSettings);
    m_analyzerSettingsAction->setObjectName(QStringLiteral("actionAnalyzerSettings"));
    m_setupsAction =
        analyzerMenu->addAction(tr("Test &set-ups…"), this, &MainWindow::openSetupLibrary);
    m_setupsAction->setObjectName(QStringLiteral("actionTestSetups"));
    analyzerMenu->addSeparator();
    analyzerMenu->addAction(screen);
    analyzerMenu->addAction(reset);
    analyzerMenu->addSeparator();
    analyzerMenu->addAction(m_pluginManagerAction);

    // The marker keys of an analyzer's front panel.
    auto* markers = menuBar()->addMenu(tr("&Markers"));
    markers->setObjectName(QStringLiteral("menuMarkers"));
    const auto markerKey =
        [this,
         markers](const QString& text, const QKeySequence& key, const char* name, auto&& action) {
            auto* item = markers->addAction(text, this, std::forward<decltype(action)>(action));
            item->setShortcut(key);
            item->setObjectName(QString::fromLatin1(name));
            return item;
        };
    markerKey(tr("Peak search"), QKeySequence{Qt::Key_P}, "actionPeakSearch", [this] {
        markerPeakKey(0);
    });
    markerKey(
        tr("Next peak"), QKeySequence{Qt::Key_N}, "actionNextPeak", [this] { markerPeakKey(1); });
    markerKey(tr("Next peak left"),
              QKeySequence{Qt::CTRL | Qt::Key_Left},
              "actionNextPeakLeft",
              [this] { markerPeakKey(2); });
    markerKey(tr("Next peak right"),
              QKeySequence{Qt::CTRL | Qt::Key_Right},
              "actionNextPeakRight",
              [this] { markerPeakKey(3); });
    markers->addSeparator();
    markerKey(tr("Marker 2 to peak"),
              QKeySequence{Qt::SHIFT | Qt::Key_P},
              "actionPeakSearch2",
              [this] { m_plot->peakSearch(2); });
    markerKey(tr("Add a marker at the next peak"),
              QKeySequence{Qt::Key_M},
              "actionAddMarker",
              [this] { addMarkerAtNextPeak(); });
    markerKey(tr("Mark the highest peaks"),
              QKeySequence{Qt::SHIFT | Qt::Key_M},
              "actionMarkHighest",
              [this] { markHighestPeaks(); });
    markerKey(tr("Clear markers"), QKeySequence{}, "actionClearMarkers", [this] {
        m_markerNotes.clear();
        m_plot->clearUserMarkers();
    });

    // How the graph and the window look; the panels are added with the docks.
    auto* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->setObjectName(QStringLiteral("menuView"));
    viewMenu->addAction(m_logFrequencyAction);
    viewMenu->addAction(m_autoScaleAction);
    auto* radioBands = viewMenu->addAction(tr("&Radio bands"));
    radioBands->setObjectName(QStringLiteral("actionRadioBands"));
    radioBands->setCheckable(true);
    radioBands->setShortcut(QKeySequence{tr("Ctrl+B")});
    radioBands->setStatusTip(tr("Shade the broadcast, mobile and ISM bands (European allocations), "
                                "to tell ambient transmitters from the equipment"));
    radioBands->setChecked(QSettings{}.value(QStringLiteral("view/radioBands"), false).toBool());
    m_plot->setRadioBandsVisible(radioBands->isChecked());
    connect(radioBands, &QAction::toggled, this, [this](bool on) {
        m_plot->setRadioBandsVisible(on);
        QSettings{}.setValue(QStringLiteral("view/radioBands"), on);
    });
    // Light or dark: as Windows is, or chosen here, for screenshots in light
    // while Windows stays dark, say.
    auto* appearance = viewMenu->addMenu(tr("&Appearance"));
    appearance->setObjectName(QStringLiteral("menuAppearance"));
    auto* schemes = new QActionGroup{appearance};
    const auto saved = savedScheme();
    for (const auto& [label, name, scheme] :
         {std::tuple{tr("As &Windows is"), "actionAppearanceSystem", std::optional<Scheme>{}},
          std::tuple{tr("&Light"), "actionAppearanceLight", std::optional{Scheme::Light}},
          std::tuple{tr("&Dark"), "actionAppearanceDark", std::optional{Scheme::Dark}}})
    {
        auto* action = appearance->addAction(label);
        action->setObjectName(QString::fromLatin1(name));
        action->setCheckable(true);
        action->setChecked(saved == scheme);
        schemes->addAction(action);
        connect(action, &QAction::triggered, this, [scheme] {
            saveScheme(scheme);
            setScheme(scheme);
        });
    }
    viewMenu->addSeparator();

    auto* toolsMenu = menuBar()->addMenu(tr("&Tools"));
    auto* scripting = toolsMenu->addAction(tr("&Scripting interface"));
    scripting->setObjectName(QStringLiteral("actionScripting"));
    scripting->setCheckable(true);
    scripting->setStatusTip(tr("Let scripts on this PC drive PeakEmi over TCP port %1 (127.0.0.1)")
                                .arg(ScriptServer::DefaultPort));
    connect(scripting, &QAction::toggled, this, [this](bool on) {
        QSettings{}.setValue(QStringLiteral("scripting/enabled"), on);
        if (!on) {
            m_scriptServer->stop();
            log(tr("Scripting interface off."));
            return;
        }
        const auto port = static_cast<quint16>(
            QSettings{}
                .value(QStringLiteral("scripting/port"), ScriptServer::DefaultPort)
                .toUInt());
        if (m_scriptServer->start(port)) {
            log(tr("Scripting interface on 127.0.0.1:%1.").arg(m_scriptServer->port()));
        } else {
            log(tr("The scripting interface could not listen on port %1.").arg(port));
        }
    });
    auto* nearField = toolsMenu->addAction(tr("&Near-field map…"));
    nearField->setObjectName(QStringLiteral("actionNearField"));
    nearField->setStatusTip(tr("Readings of a near-field probe on a photo of the board, as a "
                               "colour map of where it radiates"));
    connect(nearField, &QAction::triggered, this, [this] {
        // One, kept open beside the spectrum while the probe is moved.
        auto* dialog = findChild<NearFieldDialog*>();
        if (dialog == nullptr) {
            dialog = new NearFieldDialog{this};
            if (m_session.nearField) {
                dialog->setMap(*m_session.nearField);
            } else {
                dialog->setBand(m_configDock->configuration().span);
            }
            connect(dialog, &NearFieldDialog::mapChanged, this, [this](const NearFieldMap& map) {
                m_session.nearField = map;
                m_dirty = true;
                updateWindowTitle();
            });
        }
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
    });
    m_liveView = new LiveViewServer{this};
    // The tablet shows this window's graph: every trace on it, as zoomed.
    m_liveView->setRenderer(
        [this](QSize size, qreal scale) { return m_plot->renderToImage(size, scale); });
    m_liveViewAction = toolsMenu->addAction(tr("Live &view on a tablet"));
    m_liveViewAction->setObjectName(QStringLiteral("actionLiveView"));
    m_liveViewAction->setCheckable(true);
    m_liveViewAction->setStatusTip(
        tr("Show the spectrum as a web page on the lab network, to watch on a tablet or phone "
           "beside the equipment; read-only"));
    connect(m_liveViewAction, &QAction::toggled, this, &MainWindow::toggleLiveView);
    auto* known = toolsMenu->addAction(tr("&Known emissions…"));
    known->setObjectName(QStringLiteral("actionKnownEmissions"));
    known->setStatusTip(tr("The emissions named so far, which every run recognises"));
    connect(known, &QAction::triggered, this, &MainWindow::showKnownEmissions);
    auto* clock = toolsMenu->addAction(tr("Find the culprit &clock…"));
    clock->setObjectName(QStringLiteral("actionFindClock"));
    clock->setStatusTip(tr("Which peaks are harmonics of one fundamental: the clock, switcher or "
                           "data line to look for on the board"));
    connect(clock, &QAction::triggered, this, &MainWindow::showHarmonicFamilies);
    auto* calculator = toolsMenu->addAction(tr("EMC &calculator…"));
    calculator->setObjectName(QStringLiteral("actionCalculator"));
    calculator->setStatusTip(tr("Levels in every unit, another measurement distance, a reading "
                                "through an antenna or a current probe"));
    connect(calculator, &QAction::triggered, this, [this] {
        // One, kept open beside the plot while measuring.
        auto* dialog = findChild<CalculatorDialog*>();
        if (dialog == nullptr) {
            dialog = new CalculatorDialog{this};
        }
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
    });
    // What reaches outside the window last: the tablet and scripts.
    for (auto* action : {m_liveViewAction, scripting}) {
        toolsMenu->removeAction(action);
    }
    toolsMenu->addSeparator();
    toolsMenu->addAction(m_liveViewAction);
    toolsMenu->addAction(scripting);

    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(m_findCommandAction);
    helpMenu->addSeparator();
    helpMenu->addAction(m_checkUpdatesAction);
    helpMenu->addAction(m_autoUpdateAction);
    helpMenu->addSeparator();
    helpMenu->addAction(m_aboutAction);
    helpMenu->addAction(m_aboutQtAction);
}

void MainWindow::createToolBar()
{
    // One bar for the measurement: which bench, which analyzer, which limit,
    // then the actions. Everything else is a click behind it.
    auto* toolBar = addToolBar(tr("Measurement"));
    toolBar->setObjectName(QStringLiteral("runToolBar"));

    toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolBar->setIconSize(QSize{16, 16});
    toolBar->setMovable(false);
    toolBar->setFloatable(false);
    toolBar->toggleViewAction()->setVisible(false);

    m_benchSetup = new QComboBox{toolBar};
    m_benchSetup->setObjectName(QStringLiteral("benchSetup"));
    m_benchSetup->setToolTip(tr("The bench this measurement is made on: its analyzer, run "
                                "settings and corrections"));
    m_benchSetup->setMinimumContentsLength(24);
    m_benchSetup->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    toolBar->addWidget(m_benchSetup);
    connect(m_benchSetup, &QComboBox::activated, this, &MainWindow::chooseBench);

    m_instrumentButton = new QToolButton{toolBar};
    m_instrumentButton->setObjectName(QStringLiteral("instrumentButton"));
    m_instrumentButton->setPopupMode(QToolButton::MenuButtonPopup);
    auto* instrumentMenu = new QMenu{m_instrumentButton};
    instrumentMenu->addAction(m_instrumentsAction);
    instrumentMenu->addAction(m_analyzerSettingsAction);
    instrumentMenu->addAction(m_disconnectAction);
    m_instrumentButton->setMenu(instrumentMenu);
    toolBar->addWidget(m_instrumentButton);
    connect(m_instrumentButton, &QToolButton::clicked, this, &MainWindow::connectToBench);

    m_benchLimit = new QComboBox{toolBar};
    m_benchLimit->setObjectName(QStringLiteral("benchLimit"));
    m_benchLimit->setToolTip(tr("The limit line the run is judged against"));
    m_benchLimit->setMinimumContentsLength(28);
    m_benchLimit->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    toolBar->addWidget(m_benchLimit);
    connect(m_benchLimit, &QComboBox::activated, this, [this](int index) {
        const auto name = m_benchLimit->itemData(index).toString();
        if (name == QLatin1String(NoLimitChoice)) {
            chooseLimits({});
            return;
        }
        if (name.startsWith(QLatin1String(PairChoice))) {
            // The quasi-peak and the average limit together, both judged.
            const auto quasiPeak = name.mid(static_cast<qsizetype>(std::strlen(PairChoice)));
            const auto average = builtInLimitLine(averageCounterpart(quasiPeak).toStdString());
            const auto first = builtInLimitLine(quasiPeak.toStdString());
            if (first && average) {
                chooseLimits({*first, *average});
            }
            return;
        }
        if (const auto limit = builtInLimitLine(name.toStdString())) {
            chooseLimits({*limit});
        }
    });

    auto* spacer = new QWidget{toolBar};
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolBar->addWidget(spacer);
    toolBar->addAction(m_findCommandAction);
    toolBar->addAction(m_campaignDock->toggleViewAction());
    toolBar->addAction(m_settingsAction);
    toolBar->addAction(m_autoScaleAction);
    toolBar->addAction(m_reportAction);
    toolBar->addSeparator();
    toolBar->addAction(m_pauseAction);
    toolBar->addAction(m_abortAction);
    m_traceModeButton = new QToolButton{toolBar};
    m_traceModeButton->setObjectName(QStringLiteral("traceModeButton"));
    m_traceModeButton->setMenu(m_traceModeMenu);
    m_traceModeButton->setPopupMode(QToolButton::InstantPopup);
    m_traceModeButton->setToolTip(tr("What the live trace shows: the highest or lowest level of "
                                     "every sweep, their average, or each sweep as it comes"));
    toolBar->addWidget(m_traceModeButton);
    for (auto* action : {m_maxHoldAction, m_minHoldAction, m_averageAction}) {
        connect(action, &QAction::toggled, this, &MainWindow::showTraceMode);
    }
    showTraceMode();
    toolBar->addAction(m_liveAction);
    toolBar->addAction(m_snapshotAction);
    toolBar->addAction(m_startAction);
    // How long the run the Start button starts would take.
    m_estimateLabel = new QLabel{toolBar};
    m_estimateLabel->setObjectName(QStringLiteral("runEstimate"));
    m_estimateLabel->setContentsMargins(6, 0, 6, 0);
    toolBar->addWidget(m_estimateLabel);

    // The one action every run starts with gets the accent colour.
    if (auto* start = toolBar->widgetForAction(m_startAction)) {
        start->setObjectName(QStringLiteral("primaryToolButton"));
    }
    refreshThemeIcons();
}

void MainWindow::findCommand()
{
    CommandPalette palette{CommandPalette::commandsOf(this),
                           [this](const QAction* action) { return unavailableReason(action); },
                           this};
    if (palette.exec() != QDialog::Accepted) {
        return;
    }
    // Run once the palette has closed, so a dialog the command opens is not
    // opened on top of it.
    const QPointer<QAction> chosen = palette.chosen();
    QTimer::singleShot(0, this, [chosen] {
        if (!chosen.isNull() && chosen->isEnabled()) {
            chosen->trigger();
        }
    });
}

QString MainWindow::unavailableReason(const QAction* action) const
{
    const bool running = runInProgress();
    const auto name = action != nullptr ? action->objectName() : QString{};
    if (action == m_startAction || action == m_liveAction || action == m_disconnectAction ||
        name == QLatin1String("actionAnalyzerSettings"))
    {
        if (!m_connected) {
            return tr("connect the analyzer first, with the instrument button in the top bar.");
        }
        if (m_live) {
            return tr("Live is running: stop it first (Live button or F7).");
        }
        if (running) {
            return tr("a run is in progress: wait for it or stop it (Esc).");
        }
    }
    if (action == m_exportResultsAction || action == m_exportResultsJsonAction) {
        return tr("there are no results yet: run a measurement first.");
    }
    if (name == QLatin1String("actionShowComparison")) {
        return tr("there is no comparison yet: compare with an earlier session first.");
    }
    if (m_live) {
        return tr("Live is running: stop it first (Live button or F7).");
    }
    if (running) {
        return tr("a run is in progress: wait for it or stop it (Esc).");
    }
    return {};
}

void MainWindow::showTraceMode()
{
    if (m_traceModeButton == nullptr) {
        return;
    }
    QString mode = tr("Each sweep");
    for (auto* action : {m_maxHoldAction, m_minHoldAction, m_averageAction}) {
        if (action->isChecked()) {
            mode = action->text().remove(QLatin1Char('&'));
        }
    }
    m_traceModeButton->setText(mode);
}

void MainWindow::refreshThemeIcons()
{
    // A palette change can arrive while the window is still being built.
    if (m_startAction == nullptr || m_reportAction == nullptr) {
        return;
    }
    const Theme theme = currentTheme();
    m_startAction->setIcon(toolIcon(ToolIcon::Start, theme.accentText));
    m_pauseAction->setIcon(toolIcon(ToolIcon::Pause, theme.text));
    m_abortAction->setIcon(toolIcon(ToolIcon::Abort, theme.fail));
    m_autoScaleAction->setIcon(toolIcon(ToolIcon::AutoScale, theme.text));
    m_reportAction->setIcon(toolIcon(ToolIcon::Report, theme.text));
    m_findCommandAction->setIcon(toolIcon(ToolIcon::Search, theme.text));
}

void MainWindow::changeEvent(QEvent* event)
{
    // The icons are painted in the theme's colours, so they are painted again
    // when Windows switches between light and dark.
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        refreshThemeIcons();
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::setInstrumentStatus(const QString& /*text*/, bool /*connected*/)
{
    refreshBenchBadge();
}

void MainWindow::refreshBenchBadge()
{
    if (m_instrumentStatus == nullptr || m_configDock == nullptr) {
        return;
    }
    QString text;
    QString tip;
    QString state = QStringLiteral("connected");
    if (!m_connected) {
        text = tr("No analyzer · connect");
        tip = tr("Click to connect the analyzer");
        state = QStringLiteral("disconnected");
    } else {
        QString name = m_instrumentName;
        if (name.isEmpty() && m_connectedTo) {
            name = QString::fromStdString(m_connectedTo->displayName());
        }
        const auto span = m_live ? m_liveSpan : m_configDock->configuration().span;
        const auto spanText = tr("%1–%2 MHz")
                                  .arg(toMegahertz(span.start), 0, 'g', 6)
                                  .arg(toMegahertz(span.stop), 0, 'g', 6);
        if (m_live) {
            text = tr("● %1 · Live · %2").arg(name, spanText);
            tip = tr("Click to stop Live");
            state = QStringLiteral("busy");
        } else if (runInProgress()) {
            text = tr("● %1 · Measuring · %2").arg(name, spanText);
            tip = tr("Click to stop the run");
            state = QStringLiteral("busy");
        } else {
            text = tr("● %1 · Ready · %2").arg(name, spanText);
            tip = tr("Click for the analyzer settings");
        }
    }
    m_instrumentStatus->setText(text);
    m_instrumentStatus->setToolTip(tip);
    m_instrumentStatus->setProperty("state", state);
    repolish(m_instrumentStatus);
}

void MainWindow::recordSettingsChange()
{
    const auto now = m_configDock->configuration();
    if (m_undoingSettings || m_loadingTest) {
        m_settingsBaseline = now;
        return;
    }
    if (now == m_settingsBaseline) {
        return;
    }
    // A run of quick edits -- typing a number, a spin box held down -- is
    // undone as one.
    constexpr qint64 CoalesceMs = 1500;
    constexpr std::size_t Depth = 50;
    if (!m_lastSettingsChange.isValid() || m_lastSettingsChange.elapsed() > CoalesceMs) {
        m_settingsUndo.push_back(m_settingsBaseline);
        if (m_settingsUndo.size() > Depth) {
            m_settingsUndo.erase(m_settingsUndo.begin());
        }
    }
    m_lastSettingsChange.restart();
    m_settingsBaseline = now;
    if (m_undoSettingsAction != nullptr) {
        m_undoSettingsAction->setEnabled(!m_settingsUndo.empty());
    }
}

void MainWindow::undoSettingsChange()
{
    if (m_settingsUndo.empty()) {
        return;
    }
    const auto previous = m_settingsUndo.back();
    m_settingsUndo.pop_back();
    m_undoingSettings = true;
    m_configDock->setConfiguration(previous);
    emit m_configDock->configurationChanged();
    m_undoingSettings = false;
    m_lastSettingsChange.invalidate();
    refreshAnalyzerPanel();
    if (m_live) {
        m_controller->setLiveSettings(liveSettings(previous));
    }
    m_undoSettingsAction->setEnabled(!m_settingsUndo.empty());
    log(m_live ? tr("Settings change undone; Live uses it from the next sweep.")
               : tr("Settings change undone."));
}

std::optional<double> MainWindow::marginAt(Hertz frequency, double level) const
{
    if (!std::isfinite(level)) {
        return std::nullopt;
    }
    std::optional<double> margin;
    for (const auto& limit : m_session.config.limits) {
        if (!limit.covers(frequency)) {
            continue;
        }
        const double here = limit.evaluateAt(frequency) - level;
        margin = margin ? std::min(*margin, here) : here;
    }
    return margin;
}

void MainWindow::syncMarkersToSession()
{
    m_session.markers.clear();
    for (const auto& marker : m_plot->userMarkers()) {
        m_session.markers.push_back(GraphMarker{
            .number = marker.number,
            .frequency = Hertz{static_cast<std::int64_t>(std::llround(marker.frequency))},
            .level = m_plot->userMarkerLevel(marker),
            .note = m_markerNotes.value(marker.number).toStdString(),
            .colour = marker.colour.isValid() ? marker.colour.name().toStdString() : std::string{},
            .trace = marker.trace.toStdString()});
    }
}

void MainWindow::refreshMarkerTable()
{
    if (m_markersDock == nullptr) {
        return;
    }
    AmplitudeUnit unit = AmplitudeUnit::dBuV;
    if (m_live && m_liveTrace) {
        unit = m_liveTrace->unit;
    } else if (!m_session.traces.empty()) {
        unit = m_session.traces.back().unit;
    }
    QVector<MarkersDock::Row> rows;
    for (const auto& marker : m_plot->userMarkers()) {
        const double level = m_plot->userMarkerLevel(marker);
        const Hertz frequency{static_cast<std::int64_t>(std::llround(marker.frequency))};
        rows.append(MarkersDock::Row{.number = marker.number,
                                     .frequencyHz = marker.frequency,
                                     .level = level,
                                     .unit = qs(amplitudeUnitKey(unit)),
                                     .marginDb = marginAt(frequency, level),
                                     .note = m_markerNotes.value(marker.number),
                                     .colour = m_plot->userMarkerColour(marker.number),
                                     .trace = marker.trace});
    }
    QVector<MarkersDock::TraceChoice> choices;
    for (const auto& choice : m_plot->traceChoices()) {
        choices.append(MarkersDock::TraceChoice{
            .name = choice.name, .label = choice.label, .colour = choice.colour});
    }
    m_markersDock->setTraceChoices(choices, m_plot->markerTrace());
    m_markersDock->setRows(rows);
    m_markersDock->selectMarker(m_activeMarker);
}

void MainWindow::markerPeakKey(int step)
{
    const int number = std::clamp(m_activeMarker, 1, PainterPlotBackend::MaximumUserMarkers);
    switch (step) {
        case 0:
            m_plot->peakSearch(number);
            break;
        case 1:
            m_plot->nextPeak(PainterPlotBackend::PeakStep::Lower, number);
            break;
        case 2:
            m_plot->nextPeak(PainterPlotBackend::PeakStep::Left, number);
            break;
        default:
            m_plot->nextPeak(PainterPlotBackend::PeakStep::Right, number);
            break;
    }
}

void MainWindow::addMarkerAtNextPeak()
{
    if (m_plot->userMarkers().size() >= PainterPlotBackend::MaximumUserMarkers) {
        log(tr("All six markers are in use: remove one first."));
        return;
    }
    // On the trace markers go on, which a session of references alone has
    // as one of them.
    const QString trace = m_plot->markerTrace();
    auto peaks = m_plot->peaksInView(trace);
    std::sort(peaks.begin(), peaks.end(), [](const QPointF& a, const QPointF& b) {
        return a.y() > b.y();
    });
    // A peak counts as marked when a marker sits within half a percent of
    // the span in view from it.
    const auto view = m_plot->frequencyView();
    const double closeBy = std::abs(view.second - view.first) * 0.005;
    for (const auto& peak : peaks) {
        const auto markers = m_plot->userMarkers();
        const bool marked = std::any_of(markers.begin(), markers.end(), [&](const auto& marker) {
            return std::abs(marker.frequency - peak.x()) <= closeBy;
        });
        if (marked) {
            continue;
        }
        if (const int number = m_plot->addUserMarker(peak.x(), trace); number > 0) {
            m_activeMarker = number;
            refreshMarkerTable();
        }
        return;
    }
    log(tr("No peak in view without a marker."));
}

void MainWindow::markHighestPeaks()
{
    const QString trace = m_plot->markerTrace();
    auto peaks = m_plot->peaksInView(trace);
    if (peaks.isEmpty()) {
        log(tr("No peaks in view to mark."));
        return;
    }
    std::sort(peaks.begin(), peaks.end(), [](const QPointF& a, const QPointF& b) {
        return a.y() > b.y();
    });
    QMap<int, QColor> previousColours;
    for (const auto& marker : m_plot->userMarkers()) {
        previousColours.insert(marker.number, marker.colour);
    }
    QVector<PainterPlotBackend::UserMarker> markers;
    for (int i = 0; i < peaks.size() && i < PainterPlotBackend::MaximumUserMarkers; ++i) {
        // A marker number keeps the colour it was given.
        markers.append(PainterPlotBackend::UserMarker{.number = i + 1,
                                                      .frequency = peaks[i].x(),
                                                      .colour = previousColours.value(i + 1),
                                                      .trace = trace});
    }
    m_markerNotes.clear();
    m_plot->setUserMarkers(markers);
    m_activeMarker = 1;
    syncMarkersToSession();
    refreshMarkerTable();
    m_dirty = true;
    updateWindowTitle();
    if (m_bottomStripAction->isChecked()) {
        m_markersDock->raise();
    }
    log(tr(
        "Markers on the %n highest peak(s) in view.", nullptr, static_cast<int>(markers.size())));
}

void MainWindow::refreshEmptyHint()
{
    if (m_emptyHint == nullptr || m_tracesDock == nullptr) {
        return;
    }
    const bool empty = m_session.traces.empty() && !m_liveTrace &&
                       !(m_maxHold && !m_maxHold->isEmpty()) &&
                       m_tracesDock->referenceCount() == 0 && !m_live && !runInProgress();
    m_emptyHint->setVisible(empty);
    if (!empty) {
        return;
    }
    if (!m_connected) {
        m_emptyHintText->setText(tr("No analyzer is connected.\n"
                                    "Connect it, or drop a session, a trace or a limit line "
                                    "here."));
        m_emptyHintButton->setText(tr("Connect"));
        return;
    }
    const auto name = m_instrumentName.isEmpty() ? tr("The analyzer") : m_instrumentName;
    m_emptyHintText->setText(tr("%1 is ready.\n"
                                "F7 starts Live, F5 a scan; or drop a session or a trace here.")
                                 .arg(name));
    m_emptyHintButton->setText(tr("Start Live"));
}

void MainWindow::clickBenchBadge()
{
    if (!m_connected) {
        connectToBench();
        return;
    }
    if (m_live) {
        m_liveAction->trigger();
        return;
    }
    if (runInProgress()) {
        m_abortAction->trigger();
        return;
    }
    showAnalyzerSettings();
}

void MainWindow::updatePlotSettings()
{
    if (m_benchLimit != nullptr) {
        refreshLimitChoice();
    }
    // What the trace on screen was measured with, or, before there is one,
    // what the next run will use.
    if (!m_session.traces.empty()) {
        const auto& trace = m_session.traces.back();
        m_plot->setSettingsSummary(settingsSummary(trace.params, trace.unit));
        return;
    }
    const auto unit = m_session.config.limits.empty() ? AmplitudeUnit::dBuV
                                                      : m_session.config.limits.front().unit;
    m_plot->setSettingsSummary(
        settingsSummary(m_session.config.phase1SweepParams(m_session.config.span), unit));
}

void MainWindow::createDocks()
{
    // The instrument list and the full run configuration are opened when
    // needed rather than taking room beside the spectrum all the time.
    const auto embed = [](QDockWidget* dock) {
        dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        dock->setTitleBarWidget(new QWidget{dock});
    };
    m_instrumentDialog = new QDialog{this};
    m_instrumentDialog->setObjectName(QStringLiteral("instrumentDialog"));
    m_instrumentDialog->setWindowTitle(tr("Instruments"));
    m_instrumentDialog->resize(560, 460);
    m_instrumentDock = new InstrumentDock{m_instrumentDialog};
    embed(m_instrumentDock);
    {
        auto* layout = new QVBoxLayout{m_instrumentDialog};
        layout->addWidget(m_instrumentDock, 1);
        auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, m_instrumentDialog};
        auto* keep = buttons->addButton(tr("Save to set-up"), QDialogButtonBox::ActionRole);
        keep->setObjectName(QStringLiteral("saveInstrumentToSetup"));
        keep->setToolTip(tr("Remember this connection in the selected set-up, so choosing the "
                            "set-up connects it"));
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, m_instrumentDialog, &QDialog::close);
        connect(keep, &QPushButton::clicked, this, &MainWindow::saveInstrumentToSetup);
    }
    connect(
        m_instrumentDock, &InstrumentDock::connectRequested, this, &MainWindow::onConnectRequested);
    connect(m_instrumentDock, &InstrumentDock::disconnectRequested, this, [this] {
        m_controller->disconnectInstrument();
    });
    connect(m_instrumentDock, &InstrumentDock::statusMessage, this, &MainWindow::log);

    m_settingsDialog = new QDialog{this};
    m_settingsDialog->setObjectName(QStringLiteral("runSettingsDialog"));
    m_settingsDialog->setWindowTitle(tr("Settings"));
    m_settingsDialog->resize(520, 760);
    m_configDock = new RunConfigDock{m_settingsDialog};
    embed(m_configDock);
    {
        auto* layout = new QVBoxLayout{m_settingsDialog};
        // The analyzer first: the connected one and its settings, read back
        // from it; then everything else about the run.
        auto* tabs = new QTabWidget{m_settingsDialog};
        tabs->setObjectName(QStringLiteral("settingsTabs"));
        m_analyzerPanel = new AnalyzerPanel{tabs};
        auto* analyzerScroll = new QScrollArea{tabs};
        analyzerScroll->setWidgetResizable(true);
        analyzerScroll->setFrameShape(QFrame::NoFrame);
        analyzerScroll->setWidget(m_analyzerPanel);
        tabs->addTab(analyzerScroll, tr("Analyzer"));
        tabs->addTab(m_configDock, tr("Run"));
        m_analyzerSettings = analyzerScroll;
        m_settingsTabs = tabs;
        layout->addWidget(tabs, 1);
        connect(m_analyzerPanel, &AnalyzerPanel::edited, this, &MainWindow::applyAnalyzerPanel);
        auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, m_settingsDialog};
        auto* keep = buttons->addButton(tr("Save to set-up"), QDialogButtonBox::ActionRole);
        keep->setObjectName(QStringLiteral("saveRunSettingsToSetup"));
        keep->setToolTip(tr("Make these the selected set-up's run settings"));
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, m_settingsDialog, &QDialog::close);
        connect(keep, &QPushButton::clicked, this, &MainWindow::saveRunSettingsToSetup);
    }
    m_estimateTimer = new QTimer{this};
    m_estimateTimer->setSingleShot(true);
    m_estimateTimer->setInterval(1500);
    connect(m_estimateTimer, &QTimer::timeout, this, &MainWindow::requestEstimate);
    connect(m_controller, &RunController::runEstimated, this, &MainWindow::showEstimate);
    connect(m_configDock,
            &RunConfigDock::configurationChanged,
            this,
            &MainWindow::refreshAnalyzerPanel);
    connect(m_configDock, &RunConfigDock::configurationChanged, m_estimateTimer, [this] {
        m_estimateTimer->start();
    });
    m_estimateTimer->start();
    m_settingsBaseline = m_configDock->configuration();
    connect(m_configDock, &RunConfigDock::configurationChanged, this, [this] {
        recordSettingsChange();
        m_session.config = m_configDock->configuration();
        m_controller->setConfiguration(m_session.config);
        refreshBenchBadge();
        // While a campaign test is selected, the run configuration is that test's.
        if (!m_loadingTest && m_campaignDock != nullptr) {
            m_campaignDock->setActiveTestConfiguration(m_session.config);
        }
        showLimitOverlays();
        updatePlotSettings();
        refreshLimitChoice();
        if (rejudgeMeasurement()) {
            fitView();
        }
        m_dirty = true;
        updateWindowTitle();
    });

    m_resultsDock = new ResultsDock{this};
    addDockWidget(Qt::BottomDockWidgetArea, m_resultsDock);
    connect(m_resultsDock, &ResultsDock::pointSelected, this, [this](Hertz frequency) {
        m_selectedFrequency = frequency;
        refreshMarkers();
    });

    m_logDock = new LogDock{this};
    addDockWidget(Qt::BottomDockWidgetArea, m_logDock);
    connect(m_logDock, &LogDock::commandEntered, m_controller, &RunController::sendRawCommand);

    tabifyDockWidget(m_resultsDock, m_logDock);

    // The test plan is a mode: beside the spectrum while a campaign is
    // worked through, out of the way otherwise.
    m_campaignDock = new CampaignDock{this};
    addDockWidget(Qt::LeftDockWidgetArea, m_campaignDock);
    m_campaignDock->setFeatures(QDockWidget::DockWidgetClosable);
    m_campaignDock->hide();
    m_campaignDock->toggleViewAction()->setText(tr("Test plan"));
    m_campaignDock->toggleViewAction()->setObjectName(QStringLiteral("actionTestPlan"));
    m_campaignDock->toggleViewAction()->setToolTip(
        tr("Work through a campaign: the test plan beside the spectrum"));
    connect(m_campaignDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible) {
            resizeDocks({m_campaignDock}, {480}, Qt::Horizontal);
        }
    });
    connect(m_campaignDock, &CampaignDock::testSelected, this, &MainWindow::onTestSelected);
    connect(m_campaignDock, &CampaignDock::runTestRequested, this, &MainWindow::runCampaignTest);
    connect(m_campaignDock, &CampaignDock::ambientRequested, this, &MainWindow::runAmbientScan);
    connect(
        m_campaignDock, &CampaignDock::reportRequested, this, &MainWindow::exportCampaignReport);
    connect(m_campaignDock, &CampaignDock::statusMessage, this, &MainWindow::log);
    connect(
        m_campaignDock, &CampaignDock::setupLibraryRequested, this, &MainWindow::openSetupLibrary);
    connect(m_campaignDock,
            &CampaignDock::saveAsSetupRequested,
            this,
            [this](const TestSetup& setup) { showSetupLibrary(setup); });
    QAction* helpMenu = nullptr;
    for (auto* action : menuBar()->actions()) {
        if (action->menu() != nullptr && action->text() == tr("&Help")) {
            helpMenu = action;
        }
    }
    menuBar()->insertMenu(helpMenu, m_campaignDock->menu());

    // Reference traces and trace math, overlaid on the measurement.
    m_tracesDock = new TracesDock{this};
    addDockWidget(Qt::BottomDockWidgetArea, m_tracesDock);
    tabifyDockWidget(m_resultsDock, m_tracesDock);
    connect(m_tracesDock, &TracesDock::resetMaxHoldRequested, this, &MainWindow::resetHeldTrace);
    connect(m_tracesDock, &TracesDock::liveTraceVisibilityChanged, this, [this](bool visible) {
        m_liveTraceVisible = visible;
        if (m_live || m_liveTrace) {
            m_plot->setSeriesVisible(QStringLiteral("trace:live"), visible);
            m_plot->setSeriesVisible(QStringLiteral("trace:live-previous"), visible);
        }
    });
    connect(
        m_tracesDock, &TracesDock::liveDifferenceChanged, this, &MainWindow::applyLiveDifference);
    // Every reference is part of the session, so a save keeps what is on the
    // graph: added, removed, renamed, shown or hidden, the session follows.
    connect(m_tracesDock, &TracesDock::referencesChanged, this, [this] {
        refreshEmptyHint();
        m_session.references = m_tracesDock->references();
        m_dirty = true;
        updateWindowTitle();
    });
    connect(m_tracesDock, &TracesDock::overlaysChanged, this, [this] {
        if (m_differenceReference) {
            return; // the references stay hidden while Live is shown as a difference
        }
        // A reference just added is brought into view, with room for its
        // legend entry; hiding or removing one leaves the view alone.
        const auto overlays = m_tracesDock->overlaySeries();
        const bool added = overlays.size() > m_overlayCount;
        m_overlayCount = overlays.size();
        m_plot->setOverlaySeries(overlays);
        if (added && !m_live) {
            m_plot->autoScale();
        }
        // A marker on a reference reads it, or nothing once it is hidden.
        refreshMarkerTable();
    });
    connect(m_tracesDock, &TracesDock::statusMessage, this, &MainWindow::log);
    connect(m_resultsDock, &ResultsDock::remeasureRequested, this, &MainWindow::verifyFrequencies);
    connect(m_resultsDock,
            &ResultsDock::comparisonRemeasureRequested,
            this,
            &MainWindow::measureComparisonPeaks);
    connect(m_resultsDock, &ResultsDock::nameRequested, this, &MainWindow::nameEmission);
    connect(m_plot, &PainterPlotBackend::measurePeakRequested, this, [this](double frequency) {
        verifyFrequencies({Hertz{static_cast<std::int64_t>(std::llround(frequency))}});
    });
    // Live sweeps over time, to catch what comes and goes.
    m_waterfallDock = new QDockWidget{tr("Waterfall"), this};
    m_waterfallDock->setObjectName(QStringLiteral("waterfallDock"));
    m_waterfall = new WaterfallView{m_waterfallDock};
    m_waterfallDock->setWidget(m_waterfall);
    addDockWidget(Qt::BottomDockWidgetArea, m_waterfallDock);
    tabifyDockWidget(m_resultsDock, m_waterfallDock);
    // The markers on the graph, as a table to read, type into and annotate.
    m_markersDock = new MarkersDock{this};
    addDockWidget(Qt::BottomDockWidgetArea, m_markersDock);
    tabifyDockWidget(m_resultsDock, m_markersDock);
    connect(m_plot, &PainterPlotBackend::userMarkersChanged, this, [this] {
        syncMarkersToSession();
        refreshMarkerTable();
        m_dirty = true;
        updateWindowTitle();
    });
    connect(m_markersDock, &MarkersDock::frequencyEdited, this, [this](int number, double hertz) {
        m_activeMarker = number;
        m_plot->placeUserMarker(number, hertz);
    });
    connect(m_markersDock, &MarkersDock::noteEdited, this, [this](int number, const QString& note) {
        m_markerNotes[number] = note;
        syncMarkersToSession();
        // After the editor closes: the row shows the note as kept.
        QTimer::singleShot(0, this, [this] { refreshMarkerTable(); });
        m_dirty = true;
        updateWindowTitle();
    });
    connect(m_markersDock, &MarkersDock::addRequested, this, &MainWindow::addMarkerAtNextPeak);
    connect(m_markersDock, &MarkersDock::removeRequested, this, [this](int number) {
        m_markerNotes.remove(number);
        m_plot->removeUserMarker(number);
    });
    connect(m_markersDock, &MarkersDock::clearRequested, this, [this] {
        m_markerNotes.clear();
        m_plot->clearUserMarkers();
    });
    connect(m_markersDock, &MarkersDock::peakRequested, this, [this](int number, int step) {
        m_activeMarker = number;
        markerPeakKey(step);
    });
    connect(m_markersDock, &MarkersDock::markHighestRequested, this, &MainWindow::markHighestPeaks);
    connect(m_markersDock, &MarkersDock::activeMarkerChanged, this, [this](int number) {
        m_activeMarker = number;
    });
    connect(
        m_markersDock, &MarkersDock::traceChosen, m_plot, &PainterPlotBackend::setUserMarkerTrace);
    connect(m_markersDock,
            &MarkersDock::markerTraceChosen,
            m_plot,
            &PainterPlotBackend::setMarkerTrace);
    connect(m_plot, &PainterPlotBackend::markerTraceChanged, this, &MainWindow::refreshMarkerTable);
    connect(m_markersDock, &MarkersDock::colourRequested, this, [this](int number) {
        const QColor colour = QColorDialog::getColor(
            m_plot->userMarkerColour(number), this, tr("Colour of marker %1").arg(number));
        if (colour.isValid()) {
            m_plot->setUserMarkerColour(number, colour);
        }
    });
    // Results, references, the waterfall and the log share one strip under
    // the spectrum: tabs that stay where they are, and the strip folds away
    // as one.
    for (QDockWidget* dock : {static_cast<QDockWidget*>(m_resultsDock),
                              static_cast<QDockWidget*>(m_tracesDock),
                              m_waterfallDock,
                              static_cast<QDockWidget*>(m_markersDock),
                              static_cast<QDockWidget*>(m_logDock)})
    {
        embed(dock);
    }
    m_resultsDock->raise();
    // The spectrum is the main thing on screen; the strip starts low.
    resizeDocks({m_resultsDock}, {230}, Qt::Vertical);
    m_bottomStripAction = new QAction{tr("Results strip"), this};
    m_bottomStripAction->setObjectName(QStringLiteral("actionBottomStrip"));
    m_bottomStripAction->setCheckable(true);
    m_bottomStripAction->setChecked(true);
    m_bottomStripAction->setShortcut(QKeySequence{tr("Ctrl+J")});
    m_bottomStripAction->setToolTip(tr("Show or hide the results, references and log"));
    connect(m_bottomStripAction, &QAction::toggled, this, [this](bool shown) {
        for (QDockWidget* dock : {static_cast<QDockWidget*>(m_resultsDock),
                                  static_cast<QDockWidget*>(m_tracesDock),
                                  m_waterfallDock,
                                  static_cast<QDockWidget*>(m_markersDock),
                                  static_cast<QDockWidget*>(m_logDock)})
        {
            dock->setVisible(shown);
        }
        if (shown) {
            m_resultsDock->raise();
        }
    });

    for (auto* action : menuBar()->actions()) {
        if (action->menu() != nullptr && action->text() == tr("&View")) {
            action->menu()->addAction(m_bottomStripAction);
            action->menu()->addAction(m_campaignDock->toggleViewAction());
        }
    }
}

void MainWindow::createStatusBar()
{
    // What is connected, what it is doing, and one click to the next step:
    // connect, stop, or its settings.
    m_instrumentStatus = new QToolButton{this};
    m_instrumentStatus->setObjectName(QStringLiteral("instrumentStatus"));
    m_instrumentStatus->setAutoRaise(true);
    m_instrumentStatus->setProperty("state", QStringLiteral("disconnected"));
    m_instrumentStatus->setText(tr("No analyzer · connect"));
    connect(m_instrumentStatus, &QToolButton::clicked, this, &MainWindow::clickBenchBadge);
    m_phaseStatus = new QLabel{phaseName(MeasurementEngine::Phase::Idle), this};
    m_phaseStatus->setObjectName(QStringLiteral("phaseStatus"));
    m_phaseStatus->setProperty("phase", QStringLiteral("idle"));
    m_cursorStatus = new QLabel{QString{}, this};
    m_cursorStatus->setObjectName(QStringLiteral("cursorStatus"));
    m_progress = new QProgressBar{this};
    m_progress->setMaximumWidth(220);
    m_progress->setVisible(false);

    // How many sweeps the catcher kept, once it has kept one.
    m_catchStatus = new QToolButton{this};
    m_catchStatus->setObjectName(QStringLiteral("catchStatus"));
    m_catchStatus->setAutoRaise(true);
    m_catchStatus->setVisible(false);
    connect(m_catchStatus, &QToolButton::clicked, this, &MainWindow::showCatches);
    statusBar()->addPermanentWidget(m_catchStatus);

    // Only there while the live view is shared.
    m_liveViewStatus = new QLabel{this};
    m_liveViewStatus->setObjectName(QStringLiteral("liveViewStatus"));
    m_liveViewStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_liveViewStatus->setVisible(false);
    statusBar()->addPermanentWidget(m_liveViewStatus);

    // Only there when a newer PeakEmi is out.
    m_updateButton = new QToolButton{this};
    m_updateButton->setObjectName(QStringLiteral("updateAvailableButton"));
    m_updateButton->setVisible(false);
    connect(m_updateButton, &QToolButton::clicked, this, [this] {
        if (m_availableUpdate) {
            offerUpdate(*m_availableUpdate);
        }
    });
    statusBar()->addPermanentWidget(m_updateButton);

    // Permanent, so a status message never hides which instrument is connected.
    statusBar()->addPermanentWidget(m_instrumentStatus);
    statusBar()->addPermanentWidget(m_cursorStatus);
    statusBar()->addPermanentWidget(m_phaseStatus);
    statusBar()->addPermanentWidget(m_progress);
}

void MainWindow::restoreLayout()
{
    const QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("mainWindow/geometry")).toByteArray());
    // Version 2: the bench layout. A state saved by the dock layout before it
    // is not restored over it.
    restoreState(settings.value(QStringLiteral("mainWindow/state")).toByteArray(), 2);
    m_logFrequencyAction->setChecked(
        // Logarithmic unless chosen otherwise: it is how EMI spectra are read.
        settings.value(QStringLiteral("plot/logarithmicFrequency"), true).toBool());
}

void MainWindow::saveLayout()
{
    QSettings settings;
    settings.setValue(QStringLiteral("mainWindow/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("mainWindow/state"), saveState(2));
    settings.setValue(QStringLiteral("plot/logarithmicFrequency"),
                      m_logFrequencyAction->isChecked());
}

void MainWindow::log(const QString& message)
{
    m_logDock->appendLog(message);
    statusBar()->showMessage(message, 6000);
}

void MainWindow::updateActionStates()
{
    const bool running = m_phase == MeasurementEngine::Phase::Phase1Sweep ||
                         m_phase == MeasurementEngine::Phase::PeakAnalysis ||
                         m_phase == MeasurementEngine::Phase::Phase2Dwell ||
                         m_phase == MeasurementEngine::Phase::Paused;

    refreshBenchBadge();
    refreshEmptyHint();
    m_startAction->setEnabled(m_connected && !running);
    m_liveAction->setEnabled(m_connected && (!running || m_live));
    m_pauseAction->setEnabled(running);
    // Out of the way until there is something to pause or stop.
    m_pauseAction->setVisible(running);
    m_abortAction->setVisible(running);
    m_pauseAction->setText(m_phase == MeasurementEngine::Phase::Paused ? tr("Resu&me")
                                                                       : tr("&Pause"));
    m_abortAction->setEnabled(running);
    m_disconnectAction->setEnabled(m_connected && !running);
    m_configDock->setEditingEnabled(!running);
    m_instrumentDock->setConnected(m_connected);
    m_campaignDock->setRunState(m_connected, running);
    m_resultsDock->setRemeasureEnabled(m_connected && !running);

    const bool hasResults = !m_session.results.empty();
    m_exportResultsAction->setEnabled(hasResults);
    m_exportResultsJsonAction->setEnabled(hasResults);
    m_reportAction->setEnabled(hasResults || !m_session.traces.empty());
    m_exportTraceAction->setEnabled(!m_session.traces.empty());
}

void MainWindow::updateWindowTitle()
{
    const QString name =
        m_sessionPath.isEmpty() ? tr("Untitled session") : QFileInfo{m_sessionPath}.fileName();
    setWindowTitle(tr("%1%2 — PeakEmi %3")
                       .arg(name, m_dirty ? QStringLiteral("*") : QString{}, qs(ProjectVersion)));
}

void MainWindow::showLimitOverlays()
{
    // Exactly the chosen limits: a line drawn for a limit chosen before, and
    // no longer, would stay on the plot and in its legend.
    for (const auto& id : std::as_const(m_limitSeriesIds)) {
        m_plot->removeSeries(id);
    }
    m_limitSeriesIds.clear();
    if (m_differenceReference) {
        // A difference has no limit: the levels it would be judged by are gone.
        m_plot->setAmplitudeLabel(tr("dB, live − reference"));
        return;
    }
    for (const auto& limit : m_session.config.limits) {
        auto series =
            limitSeries(limit, m_session.config.span, m_session.config.marginalThresholdDb);
        m_limitSeriesIds.append(series.id);
        m_plot->setSeries(series);
    }
    m_plot->setAmplitudeLabel(m_session.config.limits.empty()
                                  ? qs(amplitudeUnitKey(AmplitudeUnit::dBuV))
                                  : qs(amplitudeUnitKey(m_session.config.limits.front().unit)));
}

QString MainWindow::autosavePathFor(const QString& runId) const
{
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                           QStringLiteral("/autosave");
    QDir{}.mkpath(directory);
    return directory + QStringLiteral("/run-") + runId + QStringLiteral(".peakemi.json");
}

void MainWindow::tellConnectFailed(QWidget* parent, const QString& title, const QString& text)
{
    if (std::exchange(m_autoConnecting, false)) {
        // The start-up connect: said, not asked about.
        log(tr("The analyzer used last time did not connect: %1 Connect it with the instrument "
               "button when it is ready.")
                .arg(QString{text}.replace(QLatin1Char('\n'), QLatin1Char(' '))));
        statusBar()->showMessage(tr("The analyzer used last time did not connect."), 10000);
        return;
    }
    QMessageBox::warning(parent, title, text);
}

void MainWindow::onConnectRequested(const TransportDescriptor& descriptor, const QString& driverId)
{
    TransportPtr transport;
    DriverPtr driver;

    if (descriptor.kind == TransportKind::Simulated) {
        auto simulated = std::make_shared<drivers::SimulatedDriver>();
        auto config = simulated->config();
        config.timeScale = 0.15; // lifelike pacing without a 20 minute demo
        simulated->setConfig(config);
        driver = simulated;
    } else {
        // The two optional buses get their own message: "not built in" and "not
        // installed" are different problems with different fixes, and the
        // factory's diagnostic detail is not the place to explain either.
        if (descriptor.kind == TransportKind::UsbTmc && !hal::UsbTmcTransport::isSupported()) {
            tellConnectFailed(this,
                              tr("USB support not built in"),
                              tr("This build has no USBTMC transport. Configure PeakEmi with "
                                 "-DPEAKEMI_WITH_USBTMC=ON to talk to USB instruments."));
            return;
        }
        if (descriptor.kind == TransportKind::Visa && !hal::VisaTransport::isAvailable()) {
            tellConnectFailed(
                this,
                tr("No VISA runtime"),
                tr("No VISA runtime was found on this machine. PeakEmi talks to "
                   "instruments directly over TCP, VXI-11, USB and serial without it."));
            return;
        }
        auto made = hal::makeTransport(descriptor);
        if (!made) {
            tellConnectFailed(
                this, tr("Connection failed"), QString::fromStdString(made.error().message()));
            return;
        }
        transport = *made;
    }

    if (!driver) {
        auto& registry = hal::DriverRegistry::instance();
        auto created = driverId.isEmpty() ? registry.createBestMatch(InstrumentId{})
                                          : registry.create(driverId.toStdString());
        if (!created && driverId.isEmpty()) {
            // No identity yet: probe the endpoint, then match on the response.
            auto identity = hal::identifyEndpoint(descriptor, descriptor.defaultTimeout);
            if (!identity) {
                tellConnectFailed(this,
                                  tr("Connection failed"),
                                  tr("%1 did not answer *IDN?:\n%2")
                                      .arg(QString::fromStdString(descriptor.displayName()),
                                           QString::fromStdString(identity.error().message())));
                return;
            }
            created = registry.createBestMatch(*identity);
            if (!created) {
                tellConnectFailed(this,
                                  tr("Select a driver"),
                                  tr("%1\n\nChoose a driver manually in the instrument dock.")
                                      .arg(QString::fromStdString(created.error().message())));
                return;
            }
        } else if (!created) {
            tellConnectFailed(
                this, tr("Driver unavailable"), QString::fromStdString(created.error().message()));
            return;
        }
        driver = *created;
    }

    m_connectedTo = descriptor;
    m_connectedDriver = driverId;
    m_controller->connectInstrument(driver, transport);
}

void MainWindow::onConnectionChanged(bool connected)
{
    m_connected = connected;
    m_analyzerPanel->setCapabilities(m_controller->capabilities());
    if (!connected) {
        m_analyzerPanel->setDevice({}, {});
        m_analyzerPanel->clearReadBack();
    }
    refreshAnalyzerPanel();
    m_estimateTimer->start();
    if (connected) {
        m_autoConnecting = false;
        rememberConnection();
        m_configDock->applyCapabilities(m_controller->capabilities());
        m_instrumentDialog->close();
    } else {
        m_instrumentName.clear();
        setInstrumentStatus(tr("No instrument connected"), false);
    }
    refreshInstrumentButton();
    updateActionStates();
}

void MainWindow::onPhaseChanged(MeasurementEngine::Phase phase)
{
    m_phase = phase;
    m_phaseStatus->setText(phaseName(phase));

    QString state = QStringLiteral("idle");
    switch (phase) {
        case MeasurementEngine::Phase::Phase1Sweep:
        case MeasurementEngine::Phase::PeakAnalysis:
        case MeasurementEngine::Phase::Phase2Dwell:
        case MeasurementEngine::Phase::Paused:
            state = QStringLiteral("running");
            break;
        case MeasurementEngine::Phase::Finished:
            state = QStringLiteral("finished");
            break;
        case MeasurementEngine::Phase::Failed:
        case MeasurementEngine::Phase::Aborted:
            state = QStringLiteral("failed");
            break;
        case MeasurementEngine::Phase::Idle:
        case MeasurementEngine::Phase::Configured:
            break;
    }
    m_phaseStatus->setProperty("phase", state);
    repolish(m_phaseStatus);
    updateActionStates();
}

void MainWindow::onTraceAcquired(const TracePtr& trace)
{
    if (!trace) {
        return;
    }
    // Once the graph has the sweep, the markers read it.
    QTimer::singleShot(0, this, [this] { refreshMarkerTable(); });
    if (m_live) {
        // Drawn and gone: a live sweep is not part of the session, though the
        // last one can be kept as a reference.
        m_tracesDock->setCurrentTrace(*trace);
        m_waterfall->addSweep(*trace);
        if (auto* map = findChild<NearFieldDialog*>(); map != nullptr && map->isVisible()) {
            map->addSweep(*trace);
        }
        feedProbeTone(*trace);
        feedLiveView(*trace);
        feedCatcher(*trace);
        m_liveTrace = trace;
        PlotSeries live;
        live.id = QStringLiteral("trace:live");
        live.label = m_differenceReference ? tr("Live − %1").arg(m_tracesDock->differenceName())
                                           : tr("Live");
        live.colour = traceColour();
        live.role = PlotRole::Trace;
        live.visible = m_liveTraceVisible;
        live.points = tracePoints(liveShown(*trace));
        m_plot->setSeries(live);
        // Faint under the next sweep while it fills in, segment by segment.
        if (m_liveSegments > 1) {
            PlotSeries previous = live;
            previous.id = QStringLiteral("trace:live-previous");
            previous.label = tr("Previous sweep");
            previous.colour.setAlpha(70);
            previous.role = PlotRole::Custom;
            m_plot->setSeries(previous);
        }
        const bool maximum = m_maxHoldAction->isChecked();
        const bool minimum = m_minHoldAction->isChecked();
        const bool average = m_averageAction->isChecked();
        if (maximum || minimum || average) {
            if (!m_maxHold || m_maxHold->axis != trace->axis || m_maxHold->unit != trace->unit ||
                m_maxHold->amplitudes.size() != trace->amplitudes.size())
            {
                m_maxHold = *trace;
                m_averaged = 1;
            } else {
                // The average of the last AverageCount sweeps, as an analyzer's
                // running average: each new one weighs 1/n until n reaches it.
                constexpr int AverageCount = 10;
                m_averaged = std::min(m_averaged + 1, AverageCount);
                for (std::size_t i = 0; i < trace->amplitudes.size(); ++i) {
                    auto& held = m_maxHold->amplitudes[i];
                    const double level = trace->amplitudes[i];
                    held = maximum   ? std::max(held, level)
                           : minimum ? std::min(held, level)
                                     : held + (level - held) / m_averaged;
                }
            }
            const QString name = maximum   ? tr("Max hold")
                                 : minimum ? tr("Min hold")
                                           : tr("Average of %n", nullptr, m_averaged);
            m_maxHold->label = name.toStdString();
            m_tracesDock->setMaxHoldTrace(maximum ? m_maxHold : std::nullopt);
            showHeldTrace();
        }
        captureScriptSweep(*trace);
        m_plot->setSettingsSummary(settingsSummary(trace->params, trace->unit));
        m_plot->setAmplitudeLabel(m_differenceReference ? QStringLiteral("dB")
                                                        : qs(amplitudeUnitKey(trace->unit)));
        if (std::exchange(m_differenceFitPending, false)) {
            m_plot->autoScale();
        }
        // Fitted once, unless the user has zoomed in the meantime.
        if (m_liveSweeps++ == 0 && !m_liveZoomedByUser) {
            m_plot->autoScale();
        }
        return;
    }
    m_liveTrace.reset();
    m_session.traces.push_back(*trace);
    m_tracesDock->setCurrentTrace(*trace);
    feedLiveView(*trace);

    PlotSeries series;
    series.id = QStringLiteral("trace:live");
    series.label = tr("Phase 1 scan");
    series.colour = traceColour();
    series.role = PlotRole::Trace;
    series.points = tracePoints(*trace);
    m_plot->setSeries(series);
    m_plot->setAmplitudeLabel(qs(amplitudeUnitKey(trace->unit)));
    m_plot->setSettingsSummary(settingsSummary(trace->params, trace->unit));
    m_plot->autoScale();

    m_dirty = true;
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::onPeaksFlagged(std::vector<PeakCandidate> peaks)
{
    m_peaks = std::move(peaks);
    refreshMarkers();
    if (!m_peaks.empty()) {
        log(tr("%n peak(s) flagged for Phase 2 verification.",
               nullptr,
               static_cast<int>(m_peaks.size())));
    }
}

void MainWindow::fitView()
{
    // A measurement from the other band stays in the session but out of view.
    m_plot->autoScale();
    m_plot->setFrequencyRange(m_session.config.span);
}

void MainWindow::captureScriptSweep(const Trace& trace)
{
    if (!m_scriptCaptureActive || !m_scriptCaptureError.isEmpty() ||
        m_scriptCaptureCount >= m_scriptCaptureTarget)
    {
        return;
    }
    if (m_configDock->configuration() != m_scriptCaptureConfig) {
        m_scriptCaptureError = tr("Settings changed during capture; repeat this measurement.");
    } else if (trace.size() < 2 || trace.axis.size() != trace.size() ||
               !std::all_of(trace.amplitudes.begin(), trace.amplitudes.end(), [](double level) {
                   return std::isfinite(level);
               }))
    {
        m_scriptCaptureError = tr("Capture received an invalid or incomplete sweep.");
    } else if (trace.maximumAmplitude() >= trace.params.refLevel.value() - 0.5) {
        m_scriptCaptureError =
            tr("Capture reached the reference level; adjust the input settings.");
    } else if (!m_scriptCaptureTrace) {
        m_scriptCaptureTrace = trace;
    } else if (trace.params != m_scriptCaptureTrace->params ||
               trace.detector != m_scriptCaptureTrace->detector ||
               trace.corrected != m_scriptCaptureTrace->corrected ||
               trace.source != m_scriptCaptureTrace->source)
    {
        m_scriptCaptureError = tr("Sweep settings or instrument changed during capture.");
    } else if (auto merged = m_scriptCaptureTrace->mergeMaxHold(trace); !merged) {
        m_scriptCaptureError = QString::fromStdString(merged.error().message());
    }
    if (m_scriptCaptureError.isEmpty()) {
        ++m_scriptCaptureCount;
    }
    if (!m_scriptCaptureError.isEmpty() || m_scriptCaptureCount == m_scriptCaptureTarget) {
        // Freeze exactly N complete sweeps, even if another queued sweep arrives.
        m_controller->abort();
    }
}

void MainWindow::resetHeldTrace()
{
    m_maxHold.reset();
    m_averaged = 0;
    m_plot->removeSeries(QStringLiteral("trace:maxhold"));
    if (m_tracesDock != nullptr) {
        m_tracesDock->setMaxHoldTrace(std::nullopt);
    }
}

void MainWindow::toggleLive(bool on)
{
    if (!on) {
        if (m_live) {
            m_controller->abort();
        }
        return;
    }
    if (runInProgress()) {
        const QSignalBlocker blocker{m_liveAction};
        m_liveAction->setChecked(false);
        return;
    }
    auto config = m_configDock->configuration();
    config.live = true;
    config.livePreview = m_fastPreviewAction->isChecked();
    config.autosave = false;
    if (auto status = config.validate(); !status) {
        const QSignalBlocker blocker{m_liveAction};
        m_liveAction->setChecked(false);
        QMessageBox::warning(
            this, tr("Configuration incomplete"), QString::fromStdString(status.error().message()));
        return;
    }
    m_live = true;
    m_liveSweeps = 0;
    m_liveTrace.reset();
    resetHeldTrace();
    m_liveFullSpan = config.span;
    m_catcher.reset();
    m_catcher.setLimits(config.limits, config.marginalThresholdDb);
    // Every standard on offer while Live runs.
    refreshLimitChoice();
    m_liveZoomedByUser = false;
    m_liveSpan = config.span;
    m_liveSegments = static_cast<int>(config.phase1Plan().size());
    m_plot->removeSeries(QStringLiteral("trace:live-previous"));
    showLiveSpan(false);
    if (m_probeToneAction->isChecked()) {
        startProbeTone();
    }
    // A new waterfall, in view.
    m_waterfall->clear();
    if (m_bottomStripAction->isChecked()) {
        m_waterfallDock->raise();
    }
    m_controller->setConfiguration(config);
    m_controller->setSessionMeta(m_session.meta);
    startController();
    log(tr("Live started; press Live again, or F7, to stop."));
    updateActionStates();
}

void MainWindow::followZoomInLive()
{
    if (!m_live || !m_followZoomAction->isChecked()) {
        return;
    }
    const QRectF view = m_plot->view();
    const double fullStart = static_cast<double>(m_liveFullSpan.start.value());
    const double fullStop = static_cast<double>(m_liveFullSpan.stop.value());
    const double start = std::max(view.left(), fullStart);
    const double stop = std::min(view.right(), fullStop);
    if (!(stop > start)) {
        return; // zoomed or panned off the span altogether
    }
    // Most of the span in view is the whole span: no gain in leaving a sliver out.
    constexpr double WholeFraction = 0.9;
    FrequencyRange wanted = m_liveFullSpan;
    if (stop - start < WholeFraction * (fullStop - fullStart)) {
        wanted = FrequencyRange{Hertz{static_cast<std::int64_t>(std::floor(start))},
                                Hertz{static_cast<std::int64_t>(std::ceil(stop))}};
    }
    // A pan of a pixel or two is not worth a new sweep.
    const double tolerance = 0.02 * static_cast<double>(wanted.width().value());
    const auto moved = [tolerance](Hertz a, Hertz b) {
        return std::abs(static_cast<double>(a.value() - b.value())) > tolerance;
    };
    if (!moved(wanted.start, m_liveSpan.start) && !moved(wanted.stop, m_liveSpan.stop)) {
        return;
    }
    m_liveSpan = wanted;
    m_controller->setLiveSpan(wanted);
    showLiveSpan(true);
}

void MainWindow::sweepWholeSpanInLive()
{
    if (!m_live) {
        return;
    }
    m_liveZoomTimer->stop();
    if (m_liveSpan != m_liveFullSpan) {
        m_liveSpan = m_liveFullSpan;
        m_controller->setLiveSpan(m_liveFullSpan);
        showLiveSpan(true);
    }
    m_plot->setFrequencyRange(m_liveFullSpan);
}

void MainWindow::showLiveSpan(bool retuning)
{
    const bool zoomed = m_live && m_liveSpan != m_liveFullSpan;
    if (!zoomed && !retuning) {
        m_liveZoomBanner->setVisible(false);
        return;
    }
    const auto megahertz = [](Hertz frequency) {
        return QLocale{}.toString(toMegahertz(frequency), 'f', 3);
    };
    const QString span =
        tr("%1 to %2 MHz").arg(megahertz(m_liveSpan.start), megahertz(m_liveSpan.stop));
    if (retuning) {
        m_liveZoomText->setText(
            zoomed ? tr("Live follows the zoom: retuning the analyzer to %1…").arg(span)
                   : tr("Live: retuning the analyzer to the whole span, %1…").arg(span));
    } else {
        m_liveZoomText->setText(tr("Live follows the zoom: the analyzer sweeps only %1, in "
                                   "%n segment(s), not the whole span.",
                                   nullptr,
                                   m_liveSegments)
                                    .arg(span));
    }
    m_liveZoomBanner->findChild<QToolButton*>(QStringLiteral("liveZoomWholeSpan"))
        ->setVisible(zoomed);
    m_liveZoomBanner->setVisible(true);
}

void MainWindow::onLiveSpanApplied(double startHz, double stopHz, int segments)
{
    if (!m_live) {
        return;
    }
    const FrequencyRange applied{Hertz{static_cast<std::int64_t>(startHz)},
                                 Hertz{static_cast<std::int64_t>(stopHz)}};
    m_liveSegments = segments;
    // Another span: what was held or averaged, and the faint previous sweep,
    // belong to the old one.
    resetHeldTrace();
    m_plot->removeSeries(QStringLiteral("trace:live-previous"));
    if (applied == m_liveSpan) {
        showLiveSpan(false);
    }
}

void MainWindow::startProbeTone()
{
#ifdef PEAKEMI_HAVE_AUDIO
    if (const auto refused = m_probeTone->start()) {
        log(tr("No probe tone: %1.").arg(*refused));
        const QSignalBlocker blocker{m_probeToneAction};
        m_probeToneAction->setChecked(false);
        return;
    }
    log(tr("Probe tone on: higher is louder, over the levels heard since it started. Zoom in "
           "on the emission to follow it alone."));
#endif
}

void MainWindow::toggleLiveView(bool on)
{
    if (!on) {
        m_liveView->stop();
        m_liveViewStatus->setVisible(false);
        log(tr("Live view no longer shared."));
        return;
    }
    if (const auto refused = m_liveView->start()) {
        const QSignalBlocker blocker{m_liveViewAction};
        m_liveViewAction->setChecked(false);
        QMessageBox::warning(this,
                             tr("Live view on a tablet"),
                             tr("The live view could not be shared on port %1: %2")
                                 .arg(LiveViewServer::DefaultPort)
                                 .arg(*refused));
        return;
    }
    const auto addresses = m_liveView->addresses();
    m_liveViewStatus->setText(
        tr("Shared: %1").arg(addresses.value(0, tr("port %1").arg(m_liveView->port()))));
    m_liveViewStatus->setToolTip(addresses.join(QLatin1Char('\n')));
    m_liveViewStatus->setVisible(true);
    // The last scan, so the page has something before the next sweep.
    if (!m_session.traces.empty()) {
        feedLiveView(m_session.traces.back());
    }
    log(tr("Live view shared at %1").arg(addresses.join(QStringLiteral(", "))));
    QMessageBox::information(
        this,
        tr("Live view on a tablet"),
        tr("Open this address in the browser of a tablet or phone on the same network:\n\n%1"
           "\n\nIt shows the spectrum on this screen, refreshed every second, and nothing on it "
           "can change the run. If Windows asks whether PeakEmi may use the network, allow it "
           "for private networks. Switch it off in the Tools menu when done.")
            .arg(addresses.isEmpty() ? tr("(no network found)")
                                     : addresses.join(QLatin1Char('\n'))));
}

void MainWindow::feedLiveView(const Trace& trace)
{
    if (!m_liveView->isListening()) {
        return;
    }
    const auto title = !m_session.meta.eutName.empty()     ? m_session.meta.eutName
                       : !m_session.meta.testSetup.empty() ? m_session.meta.testSetup
                                                           : std::string{"PeakEmi"};
    m_liveView->setTitle(QString::fromStdString(title));
    m_liveView->setStatus(m_live ? tr("Live, %n sweep(s)", nullptr, m_liveSweeps)
                                 : m_phaseStatus->text());
    m_liveView->setLimits(m_session.config.limits);
    m_liveView->setLogarithmic(m_logFrequencyAction->isChecked());
    m_liveView->setTrace(trace);
}

Trace MainWindow::liveShown(const Trace& sweep)
{
    if (!m_differenceReference) {
        return sweep;
    }
    auto difference = combineTraces(sweep, *m_differenceReference, TraceOperation::Difference);
    if (!difference) {
        if (!m_differenceUnitWarned) {
            m_differenceUnitWarned = true;
            log(tr("Live cannot be shown against %1: %2")
                    .arg(m_tracesDock->differenceName(),
                         QString::fromStdString(difference.error().message())));
        }
        // Never put absolute levels onto an axis labelled as a difference.
        Trace unavailable = sweep;
        unavailable.amplitudes.clear();
        return unavailable;
    }
    return *difference;
}

void MainWindow::showHeldTrace()
{
    if (!m_maxHold) {
        return;
    }
    PlotSeries held;
    held.id = QStringLiteral("trace:maxhold");
    const auto name = QString::fromStdString(m_maxHold->label);
    held.label =
        m_differenceReference ? tr("%1 − %2").arg(name, m_tracesDock->differenceName()) : name;
    held.colour = QColor{0xE6, 0x7E, 0x22};
    held.points = tracePoints(liveShown(*m_maxHold));
    m_plot->setSeries(held);
}

void MainWindow::applyLiveDifference()
{
    m_differenceReference = m_tracesDock->differenceReference();
    m_differenceUnitWarned = false;
    for (const auto* id : {"phase2", "ambient", "noisefloor"}) {
        m_plot->setSeriesVisible(QString::fromLatin1(id), !m_differenceReference);
    }
    m_plot->removeSeries(QStringLiteral("trace:live-previous"));
    m_plot->removeSeries(QStringLiteral("trace:live"));
    if (m_differenceReference) {
        m_plot->setOverlaySeries({});
        PlotSeries zero;
        zero.id = QStringLiteral("difference:zero");
        zero.label = tr("0 dB: %1").arg(m_tracesDock->differenceName());
        zero.colour = QColor{0x8A, 0x8F, 0x98};
        zero.style = PlotStyle::Dashed;
        zero.points = {QPointF{static_cast<double>(m_differenceReference->axis.start.value()), 0.0},
                       QPointF{static_cast<double>(m_differenceReference->axis.stop.value()), 0.0}};
        m_plot->setSeries(zero);
        showLimitOverlays();
        m_differenceFitPending = true;
        log(tr("Live is shown as its difference to %1: above 0 dB louder, below quieter.")
                .arg(m_tracesDock->differenceName()));
    } else {
        m_plot->removeSeries(QStringLiteral("difference:zero"));
        m_plot->setOverlaySeries(m_tracesDock->overlaySeries());
        showLimitOverlays();
        log(tr("Live is shown as measured again."));
    }
    // Comparison changes only the display, never the accumulated measurement.
    if (m_liveTrace) {
        PlotSeries live;
        live.id = QStringLiteral("trace:live");
        live.label = m_differenceReference ? tr("Live − %1").arg(m_tracesDock->differenceName())
                                           : tr("Live");
        live.colour = traceColour();
        live.role = PlotRole::Trace;
        live.visible = m_liveTraceVisible;
        live.points = tracePoints(liveShown(*m_liveTrace));
        m_plot->setSeries(live);
        m_plot->setAmplitudeLabel(m_differenceReference ? QStringLiteral("dB")
                                                        : qs(amplitudeUnitKey(m_liveTrace->unit)));
    }
    showHeldTrace();
    m_differenceFitPending = !m_liveTrace && !m_maxHold;
    m_plot->autoScale();
}

void MainWindow::feedProbeTone(const Trace& trace)
{
#ifdef PEAKEMI_HAVE_AUDIO
    if (!m_probeTone->isPlaying()) {
        return;
    }
    const QRectF view = m_plot->view();
    std::optional<double> highest;
    for (int i = 0; i < trace.size(); ++i) {
        const auto frequency = static_cast<double>(trace.axis.frequencyAt(i).value());
        if (frequency >= view.left() && frequency <= view.right()) {
            const double level = trace.amplitudes[static_cast<std::size_t>(i)];
            highest = std::max(highest.value_or(level), level);
        }
    }
    if (highest) {
        m_probeTone->setLevel(*highest);
    }
#else
    Q_UNUSED(trace)
#endif
}

void MainWindow::onLiveSweepProgress(const TracePtr& partial)
{
    if (!m_live || !partial) {
        return;
    }
    m_liveTrace = partial;
    feedProbeTone(*partial);
    feedLiveView(*partial);
    PlotSeries live;
    live.id = QStringLiteral("trace:live");
    live.label =
        m_differenceReference ? tr("Live − %1").arg(m_tracesDock->differenceName()) : tr("Live");
    live.colour = traceColour();
    live.role = PlotRole::Trace;
    live.visible = m_liveTraceVisible;
    live.points = tracePoints(liveShown(*partial));
    m_plot->setSeries(live);
    m_plot->setAmplitudeLabel(m_differenceReference ? QStringLiteral("dB")
                                                    : qs(amplitudeUnitKey(partial->unit)));
}

void MainWindow::runWholePlan()
{
    if (!analyzerFreeFor(tr("Running the whole test plan"))) {
        return;
    }
    const auto* campaign = m_campaignDock->campaign();
    if (campaign == nullptr || campaign->tests.empty()) {
        QMessageBox::information(this,
                                 tr("Run the whole test plan"),
                                 tr("Open or start a campaign first: its tests are the plan."));
        return;
    }
    if (m_campaignDock->isLocked()) {
        QMessageBox::information(
            this,
            tr("Run the whole test plan"),
            tr("The campaign is locked, so its measurements stay as they are."));
        return;
    }
    // All of them, or only those without a measurement yet.
    int measured = 0;
    for (const auto& test : campaign->tests) {
        measured += test.session ? 1 : 0;
    }
    bool onlyNew = false;
    if (measured > 0) {
        QMessageBox ask{QMessageBox::Question,
                        tr("Run the whole test plan"),
                        tr("%n of the tests have a measurement already.", nullptr, measured),
                        QMessageBox::NoButton,
                        this};
        auto* remaining = ask.addButton(tr("Only the others"), QMessageBox::AcceptRole);
        auto* all = ask.addButton(tr("All again"), QMessageBox::DestructiveRole);
        ask.addButton(QMessageBox::Cancel);
        ask.setDefaultButton(remaining);
        ask.exec();
        if (ask.clickedButton() != remaining && ask.clickedButton() != all) {
            return;
        }
        onlyNew = ask.clickedButton() == remaining;
    }
    m_planQueue.clear();
    for (int row = 0; row < static_cast<int>(campaign->tests.size()); ++row) {
        if (!onlyNew || !campaign->tests[static_cast<std::size_t>(row)].session) {
            m_planQueue.push_back(row);
        }
    }
    if (m_planQueue.empty()) {
        QMessageBox::information(
            this, tr("Run the whole test plan"), tr("Every test has its measurement."));
        return;
    }
    m_planActive = true;
    m_planMeasured = 0;
    m_planSkipped = 0;
    m_planTotal = static_cast<int>(m_planQueue.size());
    log(tr("Test plan started: %n test(s).", nullptr, m_planTotal));
    runNextPlanTest();
}

void MainWindow::runNextPlanTest()
{
    if (!m_planActive) {
        return;
    }
    const auto* campaign = m_campaignDock->campaign();
    if (m_planQueue.empty() || campaign == nullptr) {
        m_planActive = false;
        const auto summary =
            tr("Test plan done: %1 measured, %2 skipped.").arg(m_planMeasured).arg(m_planSkipped);
        log(summary);
        QMessageBox::information(this, tr("Run the whole test plan"), summary);
        return;
    }
    const int row = m_planQueue.front();
    m_planQueue.erase(m_planQueue.begin());
    if (row >= static_cast<int>(campaign->tests.size())) {
        runNextPlanTest();
        return;
    }
    m_campaignDock->selectTest(row);
    const auto& test = campaign->tests[static_cast<std::size_t>(row)];

    // What to set up for it, as the plan describes the test.
    const int number = m_planTotal - static_cast<int>(m_planQueue.size());
    QStringList details;
    if (!test.port.empty()) {
        details << tr("Port: %1").arg(QString::fromStdString(test.port));
    }
    if (!test.procedure.empty()) {
        details << QString::fromStdString(test.procedure);
    }
    details << tr("Prepare the bench for it, then measure.");
    QMessageBox prompt{QMessageBox::Information,
                       tr("Test %1 of %2").arg(number).arg(m_planTotal),
                       tr("<b>%1</b>").arg(QString::fromStdString(test.name).toHtmlEscaped()),
                       QMessageBox::NoButton,
                       this};
    prompt.setObjectName(QStringLiteral("planPrompt"));
    prompt.setInformativeText(details.join(QStringLiteral("\n\n")));
    auto* measure = prompt.addButton(tr("Measure"), QMessageBox::AcceptRole);
    auto* skip = prompt.addButton(tr("Skip"), QMessageBox::RejectRole);
    auto* stop = prompt.addButton(tr("Stop the plan"), QMessageBox::DestructiveRole);
    prompt.setDefaultButton(measure);
    prompt.exec();
    if (prompt.clickedButton() == stop || prompt.clickedButton() == nullptr) {
        stopPlan(tr("stopped"));
        return;
    }
    if (prompt.clickedButton() == skip) {
        ++m_planSkipped;
        log(tr("Skipped '%1'.").arg(QString::fromStdString(test.name)));
        QTimer::singleShot(0, this, &MainWindow::runNextPlanTest);
        return;
    }
    Q_UNUSED(skip)
    runCampaignTest();
}

void MainWindow::stopPlan(const QString& why)
{
    if (!m_planActive) {
        return;
    }
    m_planActive = false;
    m_planQueue.clear();
    log(tr("Test plan %1: %2 of %3 measured.").arg(why).arg(m_planMeasured).arg(m_planTotal));
}

void MainWindow::captureAnalyzerScreen()
{
    if (!analyzerFreeFor(tr("The analyzer screenshot"))) {
        return;
    }
    log(tr("Asking the analyzer for its screen…"));
    m_controller->captureScreen();
}

void MainWindow::resetAnalyzer()
{
    if (!analyzerFreeFor(tr("Resetting the analyzer"))) {
        return;
    }
    QMessageBox ask{QMessageBox::Question,
                    tr("Reset the analyzer"),
                    tr("Put every setting of the analyzer back to its defaults?\n\n"
                       "This clears what was set on its front panel -- reference level, "
                       "attenuation, markers, an overload indication -- as switching it off "
                       "and on does, but quicker. The next scan sets what it needs."),
                    QMessageBox::Cancel,
                    this};
    ask.setObjectName(QStringLiteral("resetAnalyzerQuestion"));
    auto* confirm = ask.addButton(tr("Reset"), QMessageBox::AcceptRole);
    ask.setDefaultButton(confirm);
    ask.exec();
    if (ask.clickedButton() != confirm) {
        return;
    }
    log(tr("Resetting the analyzer…"));
    m_controller->presetAnalyzer();
}

void MainWindow::showAnalyzerScreen(const AnalyzerScreen& screen)
{
    QImage image;
    if (!image.loadFromData(reinterpret_cast<const uchar*>(screen.image.data()),
                            static_cast<int>(screen.image.size())))
    {
        log(tr("The analyzer's screen came back, but not as an image PeakEmi can show."));
        return;
    }
    // Not modal: it can stay open beside the spectrum.
    auto* dialog = new QDialog{this};
    dialog->setObjectName(QStringLiteral("analyzerScreenDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QString::fromStdString(screen.title));
    auto* layout = new QVBoxLayout{dialog};
    auto* view = new QLabel{dialog};
    view->setPixmap(QPixmap::fromImage(image));
    view->setAlignment(Qt::AlignCenter);
    layout->addWidget(view);
    auto* hint = new QLabel{tr("Kept with the session, and printed in its report."), dialog};
    layout->addWidget(hint);
    dialog->show();
}

void MainWindow::runBenchCheck()
{
    if (!analyzerFreeFor(tr("The bench check"))) {
        return;
    }
    if (!m_session.setup) {
        QMessageBox::information(this,
                                 tr("Bench check"),
                                 tr("Choose a set-up in the top bar first: the reference belongs "
                                    "to the bench it was measured on."));
        return;
    }
    const auto& setup = *m_session.setup;
    const auto reference = setup.checkReference;
    bool asReference = !reference;
    if (!reference) {
        if (QMessageBox::question(
                this,
                tr("Bench check"),
                tr("'%1' has no reference yet. Connect the reference source -- a comb generator "
                   "in place of the equipment under test -- and measure it now, with the bench "
                   "as it is known to be right, as the reference for later checks.")
                    .arg(QString::fromStdString(setup.name)),
                QMessageBox::Ok | QMessageBox::Cancel) != QMessageBox::Ok)
        {
            return;
        }
    } else {
        const auto when =
            QDateTime::fromSecsSinceEpoch(std::chrono::duration_cast<std::chrono::seconds>(
                                              reference->measuredAt.time_since_epoch())
                                              .count());
        QMessageBox ask{QMessageBox::Question,
                        tr("Bench check"),
                        tr("Connect the reference source, then measure it. Its lines are held "
                           "against the reference of %1, within ±%2 dB.")
                            .arg(QLocale{}.toString(when, QLocale::ShortFormat))
                            .arg(reference->toleranceDb, 0, 'f', 1),
                        QMessageBox::NoButton,
                        this};
        auto* check = ask.addButton(tr("Check"), QMessageBox::AcceptRole);
        auto* renew = ask.addButton(tr("New reference"), QMessageBox::ActionRole);
        ask.addButton(QMessageBox::Cancel);
        ask.setDefaultButton(check);
        ask.exec();
        if (ask.clickedButton() != check && ask.clickedButton() != renew) {
            return;
        }
        asReference = ask.clickedButton() == renew;
    }
    // The set-up's own settings, Phase 1 only, as the ambient scan.
    auto config = m_configDock->configuration();
    config.peaks.marginThresholdDb = -1000.0;
    m_runOverride = config;
    m_campaignRun = asReference ? CampaignRun::BenchReference : CampaignRun::BenchCheck;
    startRun();
}

void MainWindow::finishBenchCheck(const Trace& measured, bool asReference)
{
    if (!m_session.setup) {
        return;
    }
    auto setup = *m_session.setup;
    if (asReference) {
        setup.checkReference = BenchReference{
            .trace = measured,
            .measuredAt = std::chrono::system_clock::now(),
            .toleranceDb = setup.checkReference ? setup.checkReference->toleranceDb : 2.0};
        setup.modifiedAt = std::chrono::system_clock::now();
        storeSetup(setup);
        log(tr("'%1' keeps this measurement as its bench check reference.")
                .arg(QString::fromStdString(setup.name)));
        QMessageBox::information(this,
                                 tr("Bench check"),
                                 tr("Kept as the reference. Check the bench against it before "
                                    "measuring, with Run > Bench check."));
        return;
    }
    const auto reference = setup.checkReference;
    if (!reference) {
        return;
    }
    const auto result = checkBench(*reference, measured);
    m_session.benchCheck = result;
    m_dirty = true;
    updateWindowTitle();
    const auto* worst = result.worst();
    if (worst == nullptr) {
        log(tr("Bench check: no line of the reference was found in the measurement."));
        QMessageBox::warning(this,
                             tr("Bench check"),
                             tr("No line of the reference source was found. Is it connected and "
                                "switched on?"));
        return;
    }
    const auto summary = tr("%1 lines, at worst %2%3 dB at %4 MHz (tolerance ±%5 dB).")
                             .arg(result.lines.size())
                             .arg(worst->deviationDb() >= 0.0 ? QStringLiteral("+") : QString{})
                             .arg(worst->deviationDb(), 0, 'f', 1)
                             .arg(toMegahertz(worst->frequency), 0, 'f', 3)
                             .arg(result.toleranceDb, 0, 'f', 1);
    log((result.passed() ? tr("Bench check passed: %1") : tr("Bench check FAILED: %1"))
            .arg(summary));
    if (result.passed()) {
        QMessageBox::information(
            this, tr("Bench check"), tr("The bench reads as it did. %1").arg(summary));
    } else {
        QMessageBox::warning(this,
                             tr("Bench check"),
                             tr("The bench does not read as it did. %1\n\nCheck the cables, "
                                "attenuators and LISN, and the analyzer's settings, before "
                                "measuring.")
                                 .arg(summary));
    }
}

void MainWindow::runNoiseFloorCheck()
{
    if (!analyzerFreeFor(tr("The noise floor check"))) {
        return;
    }
    if (QMessageBox::question(
            this,
            tr("Noise floor check"),
            tr("Terminate the analyzer input with 50 Ω -- or leave the bench as it measures, "
               "with the equipment under test switched off and unpowered -- then start the "
               "scan. It is held against the chosen limit lines, with the set-up's "
               "corrections."),
            QMessageBox::Ok | QMessageBox::Cancel) != QMessageBox::Ok)
    {
        return;
    }
    // Phase 1 only, as the ambient scan.
    auto config = m_configDock->configuration();
    config.peaks.marginThresholdDb = -1000.0;
    m_runOverride = config;
    m_campaignRun = CampaignRun::NoiseFloor;
    startRun();
}

void MainWindow::reportNoiseFloor(bool tell)
{
    if (!m_session.noiseFloor) {
        return;
    }
    const auto check = checkNoiseFloor(*m_session.noiseFloor, m_session.config.limits);
    if (!check.valid) {
        log(tr("The noise floor is kept; no chosen limit covers it."));
        return;
    }
    const auto summary = tr("The noise floor is %1 dB under %2 at worst, at %3 MHz.")
                             .arg(check.worstMarginDb, 0, 'f', 1)
                             .arg(QString::fromStdString(check.limitName))
                             .arg(toMegahertz(check.worstFrequency), 0, 'f', 3);
    log(summary);
    if (!tell) {
        return;
    }
    if (check.sufficient()) {
        QMessageBox::information(this, tr("Noise floor check"), summary);
        return;
    }
    QStringList bands;
    for (const auto& band : check.tooClose) {
        bands << tr("%1 – %2 MHz")
                     .arg(toMegahertz(band.start), 0, 'g', 6)
                     .arg(toMegahertz(band.stop), 0, 'g', 6);
    }
    QMessageBox::warning(
        this,
        tr("Noise floor check"),
        tr("%1\n\nLess than %2 dB under the limit in:\n%3\n\nThere a reading near the limit "
           "may be as much noise as emission. Lower the attenuation, switch the preamplifier "
           "on, or narrow the bandwidth in those bands.")
            .arg(summary)
            .arg(RequiredNoiseMarginDb, 0, 'f', 0)
            .arg(bands.mid(0, 8).join(QLatin1Char('\n'))));
}

void MainWindow::setPosition(const QString& position)
{
    m_session.meta.position = position.toStdString();
    m_controller->setSessionMeta(m_session.meta);
    // The menu shows it, whichever way it was set.
    if (auto* menu = findChild<QMenu*>(QStringLiteral("menuPosition"))) {
        bool known = false;
        for (auto* action : menu->actions()) {
            if (action->data().isValid() && action->data().toString() == position) {
                action->setChecked(true);
                known = true;
            }
        }
        if (!known && !menu->actions().isEmpty()) {
            menu->actions().back()->setChecked(true);
        }
    }
    log(position.isEmpty() ? tr("The next run names no position.")
                           : tr("The next run is made at: %1.").arg(position));
}

void MainWindow::worstCaseOfSessions()
{
    const auto paths = QFileDialog::getOpenFileNames(
        this, tr("Worst case of sessions"), {}, tr("PeakEmi sessions (*.json);;All files (*)"));
    if (paths.isEmpty()) {
        return;
    }
    std::vector<std::vector<MeasurementPoint>> runs;
    std::vector<Trace> traces;
    QStringList names;
    // The session on screen counts too, when it has points.
    if (!m_session.results.empty()) {
        runs.push_back(m_session.results);
        if (!m_session.traces.empty()) {
            traces.push_back(m_session.traces.back());
        }
        names << (m_session.meta.position.empty()
                      ? tr("this session")
                      : QString::fromStdString(m_session.meta.position));
    }
    for (const auto& path : paths) {
        auto session = SessionSerializer::load(path);
        if (!session) {
            QMessageBox::warning(
                this,
                tr("Cannot open session"),
                tr("%1: %2").arg(QFileInfo{path}.fileName(),
                                 QString::fromStdString(session.error().message())));
            return;
        }
        // A point names where it was measured, or else its session.
        const auto position = session->meta.position.empty()
                                  ? QFileInfo{path}.completeBaseName().toStdString()
                                  : session->meta.position;
        for (auto& point : session->results) {
            if (point.position.empty()) {
                point.position = position;
            }
        }
        runs.push_back(std::move(session->results));
        if (!session->traces.empty()) {
            traces.push_back(session->traces.back());
        }
        names << QString::fromStdString(position);
    }
    if (runs.size() < 2) {
        QMessageBox::information(this,
                                 tr("Worst case of sessions"),
                                 tr("Choose at least two sessions with verified points, or one "
                                    "beside the session on screen."));
        return;
    }

    Session combined = Session::createNew(std::string{ProjectVersion});
    combined.meta = m_session.meta;
    combined.meta.runId = Session::createNew(std::string{ProjectVersion}).meta.runId;
    combined.meta.position =
        tr("Worst case of %1").arg(names.join(QStringLiteral(", "))).toStdString();
    combined.config = m_session.config;
    combined.setup = m_session.setup;
    combined.results = worstCaseOf(runs);
    // The traces' maximum, where they share their frequencies.
    if (!traces.empty()) {
        Trace maximum = traces.front();
        for (std::size_t i = 1; i < traces.size(); ++i) {
            if (auto both = combineTraces(maximum, traces[i], TraceOperation::Maximum)) {
                maximum = std::move(*both);
            }
        }
        maximum.label = tr("Worst case").toStdString();
        combined.traces = {maximum};
    }
    showSessionInWindow(std::move(combined), QString{});
    log(tr("Worst case of %1: %n point(s).", nullptr, static_cast<int>(m_session.results.size()))
            .arg(names.join(QStringLiteral(", "))));
}

void MainWindow::compareWithSession()
{
    const auto path = QFileDialog::getOpenFileName(this,
                                                   tr("Compare with an earlier session"),
                                                   {},
                                                   tr("PeakEmi sessions (*.json);;All files (*)"));
    if (path.isEmpty()) {
        return;
    }
    auto earlier = SessionSerializer::load(path);
    if (!earlier) {
        QMessageBox::warning(
            this, tr("Cannot open session"), QString::fromStdString(earlier.error().message()));
        return;
    }
    if (earlier->results.empty()) {
        QMessageBox::information(this,
                                 tr("Compare with an earlier session"),
                                 tr("That session has no verified points to compare with."));
        return;
    }
    // Named as the operator would: the file, and when it was measured.
    const auto when = QDateTime::fromSecsSinceEpoch(
        std::chrono::duration_cast<std::chrono::seconds>(earlier->meta.createdAt.time_since_epoch())
            .count());
    const auto name = tr("%1 (%2)").arg(QFileInfo{path}.completeBaseName(),
                                        QLocale{}.toString(when, QLocale::ShortFormat));
    m_session.before = Baseline{.name = name.toStdString(), .results = std::move(earlier->results)};
    m_dirty = true;
    updateWindowTitle();
    log(tr("Compared with %1.").arg(name));
    showComparison();
}

void MainWindow::showComparison()
{
    const auto before = m_session.before;
    if (!before) {
        return;
    }
    const auto compared = compareResults(before->results, m_session.results);
    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("comparisonDialog"));
    dialog.setWindowTitle(tr("Compared with %1").arg(QString::fromStdString(before->name)));
    dialog.resize(720, 460);
    auto* layout = new QVBoxLayout{&dialog};
    auto* table = new QTableWidget{static_cast<int>(compared.size()), 7, &dialog};
    table->setObjectName(QStringLiteral("comparisonTable"));
    table->setHorizontalHeaderLabels({tr("Frequency MHz"),
                                      tr("Detector"),
                                      tr("Before"),
                                      tr("After"),
                                      tr("Change dB"),
                                      tr("Margin after"),
                                      tr("Verdict after")});
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    int better = 0;
    int worse = 0;
    for (int row = 0; row < static_cast<int>(compared.size()); ++row) {
        const auto& entry = compared[static_cast<std::size_t>(row)];
        const auto change = entry.changeDb();
        const auto number = [](double value, int decimals) {
            return QString::number(value, 'f', decimals);
        };
        const QStringList cells{
            number(toMegahertz(entry.frequency), 4),
            qs(detectorKey(entry.detector)),
            entry.before ? number(entry.before->correctedAmplitude, 1) : QStringLiteral("—"),
            entry.after ? number(entry.after->correctedAmplitude, 1) : QStringLiteral("—"),
            change ? QStringLiteral("%1%2").arg(*change > 0.0 ? QStringLiteral("+") : QString{},
                                                number(*change, 1))
                   : (entry.after ? tr("new") : tr("gone")),
            entry.after ? number(entry.after->marginDb, 1) : QStringLiteral("—"),
            entry.after ? qs(verdictKey(entry.after->verdict)) : QStringLiteral("—")};
        for (int column = 0; column < cells.size(); ++column) {
            auto* item = new QTableWidgetItem{cells[column]};
            if (column == 4 && change) {
                item->setForeground(*change < -0.5  ? QColor{0x1E, 0x8E, 0x3E}
                                    : *change > 0.5 ? QColor{0xC0, 0x39, 0x2B}
                                                    : item->foreground().color());
            }
            table->setItem(row, column, item);
        }
        if (change && *change < -0.5) {
            ++better;
        } else if (change && *change > 0.5) {
            ++worse;
        }
    }
    auto* summary =
        new QLabel{tr("%1 peak(s) lower now, %2 higher; the comparison is printed in the report.")
                       .arg(better)
                       .arg(worse),
                   &dialog};
    layout->addWidget(table);
    layout->addWidget(summary);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, &dialog};
    auto* clear = buttons->addButton(tr("Stop comparing"), QDialogButtonBox::ResetRole);
    connect(clear, &QPushButton::clicked, &dialog, [this, &dialog] {
        m_session.before.reset();
        m_dirty = true;
        updateWindowTitle();
        dialog.reject();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void MainWindow::markAmbientPoints()
{
    if (m_session.ambient) {
        markAmbient(m_session.results, *m_session.ambient);
    } else {
        for (auto& point : m_session.results) {
            point.ambient = false;
        }
    }
    m_resultsDock->setPoints(m_session.results);
}

void MainWindow::chooseLimits(std::vector<LimitLine> limits)
{
    auto config = m_configDock->configuration();
    if (limits.empty() || m_live) {
        // None at all; or in Live, where the limit is only drawn over what is
        // swept: the span, the detectors and the view stay as they are.
        config.limits = std::move(limits);
        m_configDock->setConfiguration(config);
        m_session.config = m_configDock->configuration();
        if (!m_live) {
            m_controller->setConfiguration(m_session.config);
        }
        m_catcher.setLimits(m_session.config.limits, m_session.config.marginalThresholdDb);
        showLimitOverlays();
        updatePlotSettings();
        rejudgeMeasurement();
        refreshLimitChoice();
        log(m_session.config.limits.empty()
                ? tr("No limit line.")
                : tr("%1 drawn over the live sweep.")
                      .arg(QString::fromStdString(m_session.config.limits.front().name)));
        m_dirty = true;
        updateWindowTitle();
        return;
    }
    // A limit is drawn, and judges, only over its own band: a conducted
    // limit with a radiated span would show nothing and flag nothing. A
    // span outside the limits' band moves to it; one inside it is kept.
    // An average limit is judged on average readings, a quasi-peak one on
    // quasi-peak readings: Phase 2 measures with the limit's detector, and
    // with quasi-peak when one of several limits asks for it.
    const bool quasiPeak = std::ranges::any_of(
        limits, [](const LimitLine& limit) { return limit.detector == Detector::QuasiPeak; });
    if (quasiPeak) {
        config.verificationDetector = Detector::QuasiPeak;
    } else if (limits.front().detector == Detector::Average) {
        config.verificationDetector = Detector::Average;
    }
    auto band = limits.front().coverage();
    for (const auto& limit : limits) {
        band.start = std::min(band.start, limit.coverage().start);
        band.stop = std::max(band.stop, limit.coverage().stop);
    }
    const bool spanChanged = config.span.start < band.start || config.span.stop > band.stop;
    if (spanChanged) {
        config.span = band;
        log(tr("Span set to %1 – %2 MHz, the band of %3.")
                .arg(toMegahertz(band.start), 0, 'g', 6)
                .arg(toMegahertz(band.stop), 0, 'g', 6)
                .arg(limits.size() == 1 ? QString::fromStdString(limits.front().name)
                                        : tr("the limit lines")));
    }
    config.limits = std::move(limits);
    m_configDock->setConfiguration(config);
    m_session.config = m_configDock->configuration();
    m_controller->setConfiguration(m_session.config);
    showLimitOverlays();
    updatePlotSettings();
    rejudgeMeasurement();
    // Every time, not only when the band changes: a limit of another
    // level in the same band would otherwise be drawn off the display.
    fitView();
    m_dirty = true;
    updateWindowTitle();
}

bool MainWindow::rejudgeMeasurement()
{
    std::vector<std::string> names;
    names.reserve(m_session.config.limits.size());
    for (const auto& limit : m_session.config.limits) {
        names.push_back(limit.name);
    }
    // Only when the limits changed: a run in progress judges its own points.
    if (names == m_judgedLimits || runInProgress()) {
        return false;
    }
    m_judgedLimits = names;
    if (m_session.results.empty() && m_peaks.empty()) {
        return true;
    }
    const LimitEvaluator evaluator{m_session.config.limits, m_session.config.marginalThresholdDb};
    for (auto& point : m_session.results) {
        const auto judged = judgeWithUncertainty(evaluator,
                                                 point.frequency,
                                                 point.correctedAmplitude,
                                                 point.detector,
                                                 m_session.config.labUncertaintyDb,
                                                 &point.uncertaintyAllowanceDb);
        point.limitValue = judged.limit;
        point.marginDb = judged.marginDb;
        point.verdict = judged.verdict;
        point.limitName =
            judged.limitIndex >= 0
                ? m_session.config.limits[static_cast<std::size_t>(judged.limitIndex)].name
                : std::string{};
    }
    for (auto& peak : m_peaks) {
        const auto judged = evaluator.evaluate(peak.frequency, peak.amplitude);
        peak.limit = judged.limit;
        peak.marginDb = judged.marginDb;
        peak.verdict = judged.verdict;
    }
    m_resultsDock->setPoints(m_session.results);
    refreshMarkers();
    m_plot->setVerdict(
        plotVerdict(m_session.results, m_session.config.limits, !m_session.traces.empty()));
    if (!m_session.results.empty()) {
        log(tr("The measurement is judged again against %n limit line(s).",
               nullptr,
               static_cast<int>(names.size())));
    }
    return true;
}

void MainWindow::refreshMarkers()
{
    QVector<PlotMarker> markers;
    markers.reserve(static_cast<qsizetype>(m_peaks.size()));
    for (const auto& peak : m_peaks) {
        if (peak.verdict != Verdict::Fail && peak.verdict != Verdict::Marginal) {
            continue;
        }
        markers.append(PlotMarker{
            .label = QStringLiteral("%1").arg(toMegahertz(peak.frequency), 0, 'f', 2),
            .position = QPointF{static_cast<double>(peak.frequency.value()), peak.amplitude},
            .colour =
                peak.verdict == Verdict::Fail ? QColor{0xC0, 0x39, 0x2B} : QColor{0xF9, 0xAB, 0x00},
            .selected = peak.frequency == m_selectedFrequency,
            .role =
                peak.verdict == Verdict::Fail ? PlotRole::MarkerFail : PlotRole::MarkerMarginal});
    }
    m_plot->setMarkers(markers);
}

void MainWindow::onPointMeasured(const MeasurementPoint& point)
{
    if (m_comparisonVerificationState == QLatin1String("running"))
        ++m_comparisonVerificationCompleted;
    if (m_verifyOnly) {
        // A re-measurement takes the place of the point it re-measures.
        m_resultsDock->mergePoints({point}, m_verifyTolerance);
    } else {
        m_resultsDock->appendPoint(point);
    }

    // Verified points are drawn on top of the scan as discrete markers.
    PlotSeries verified;
    verified.id = QStringLiteral("phase2");
    verified.label = tr("Verified points");
    verified.colour = verifiedPointColour();
    verified.role = PlotRole::Verified;
    verified.style = PlotStyle::Points;
    const auto& points = m_resultsDock->points();
    for (const auto& stored : points) {
        verified.points.append(
            QPointF{static_cast<double>(stored.frequency.value()), stored.correctedAmplitude});
    }
    verified.pointRoles = verdictRoles(points);
    m_plot->setSeries(verified);
    // The verdict as it stands so far, updated with every verified point.
    m_plot->setVerdict(plotVerdict(points, m_session.config.limits, true));

    m_dirty = true;
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::onProgress(int completed, int total, qint64 estimatedRemainingMs)
{
    m_progress->setVisible(total > 0);
    m_progress->setRange(0, std::max(total, 1));
    m_progress->setValue(completed);
    if (estimatedRemainingMs > 0) {
        m_progress->setFormat(
            tr("%p%  ~%1 s left")
                .arg(static_cast<double>(estimatedRemainingMs) / 1000.0, 0, 'f', 0));
    } else {
        m_progress->setFormat(QStringLiteral("%p%"));
    }
}

void MainWindow::onRunFailed(const Error& error)
{
    if (m_autoConnecting && !m_connected) {
        tellConnectFailed(this, tr("Connection failed"), QString::fromStdString(error.message()));
        return;
    }
    if (m_comparisonVerificationState == QLatin1String("running"))
        m_comparisonVerificationError = QString::fromStdString(error.message());
    if (m_scriptCaptureActive) {
        m_scriptCaptureError = QString::fromStdString(error.message());
    }
    m_progress->setVisible(false);
    m_campaignRun = CampaignRun::None;
    m_verifyOnly = false;
    stopPlan(tr("stopped by a failed run"));
    if (std::exchange(m_live, false)) {
        m_liveZoomTimer->stop();
        m_liveZoomBanner->setVisible(false);
        // The limit list goes back to the set-up's kind.
        refreshLimitChoice();
#ifdef PEAKEMI_HAVE_AUDIO
        m_probeTone->stop();
#endif
        m_plot->removeSeries(QStringLiteral("trace:live-previous"));
        const QSignalBlocker blocker{m_liveAction};
        m_liveAction->setChecked(false);
    }
    const auto message = QString::fromStdString(error.message());
    log(tr("Run failed: %1").arg(message));
    if (!m_scriptCaptureActive && m_comparisonVerificationState != QLatin1String("running")) {
        QMessageBox::warning(this, tr("Run failed"), message);
    }
}

void MainWindow::onRunFinished(const Session& session)
{
    // A scan with results: they are what to look at next.
    if (!session.results.empty() && m_bottomStripAction->isChecked()) {
        m_resultsDock->raise();
    }
    if (m_comparisonVerificationState == QLatin1String("running")) {
        if (m_comparisonVerificationError.isEmpty() &&
            m_comparisonVerificationCompleted != m_comparisonVerificationTarget)
            m_comparisonVerificationError =
                tr("Peak verification stopped before every detector measurement completed.");
        m_comparisonVerificationState = m_comparisonVerificationError.isEmpty()
                                            ? QStringLiteral("complete")
                                            : QStringLiteral("error");
    }
    m_progress->setVisible(false);
    if (m_scriptCaptureActive && !m_scriptCaptureError.isEmpty() && !m_live) {
        m_scriptCaptureActive = false;
        m_followZoomAction->setChecked(m_scriptCaptureFollowZoom);
        updateActionStates();
        return;
    }
    if (std::exchange(m_live, false)) {
        m_liveZoomTimer->stop();
        m_liveZoomBanner->setVisible(false);
        // The limit list goes back to the set-up's kind.
        refreshLimitChoice();
#ifdef PEAKEMI_HAVE_AUDIO
        m_probeTone->stop();
#endif
        m_plot->removeSeries(QStringLiteral("trace:live-previous"));
        if (std::exchange(m_scriptCaptureActive, false)) {
            if (m_scriptCaptureError.isEmpty() && m_scriptCaptureCount != m_scriptCaptureTarget) {
                m_scriptCaptureError = tr("Capture stopped before all requested sweeps completed.");
            }
            if (m_scriptCaptureError.isEmpty()) {
                m_maxHold = m_scriptCaptureTrace;
                m_tracesDock->setMaxHoldTrace(m_maxHold);
                showHeldTrace();
            }
            m_followZoomAction->setChecked(m_scriptCaptureFollowZoom);
        }
        // Nothing of the session changes; the last sweep and the max-hold
        // stay on the display to be kept as references.
        const QSignalBlocker blocker{m_liveAction};
        m_liveAction->setChecked(false);
        if (m_maxHold) {
            m_tracesDock->setCurrentTrace(m_maxHold);
        }
        updateActionStates();
        return;
    }
    if (std::exchange(m_verifyOnly, false)) {
        // Only the re-measured points came back; the rest of the results stand.
        m_session.results = m_resultsDock->points();
        m_session.meta.modifiedAt = std::chrono::system_clock::now();
        m_plot->setVerdict(
            plotVerdict(m_session.results, m_session.config.limits, !m_session.traces.empty()));
        m_dirty = true;
        updateActionStates();
        updateWindowTitle();
        recordFixes();
        // With a campaign test selected the results on screen are that test's:
        // file them under it again, as a full run would be, so its verdict
        // and the campaign report follow the re-measured points.
        if (const auto* test = m_campaignDock->activeTest(); test != nullptr && test->session) {
            Session updated = *test->session;
            updated.results = m_session.results;
            updated.meta.modifiedAt = m_session.meta.modifiedAt;
            m_campaignDock->attachSession(updated);
        }
        return;
    }
    m_session.results = session.results;
    m_session.meta = session.meta;
    markAmbientPoints();
    m_judgedLimits.clear();
    m_judgedLimits.reserve(m_session.config.limits.size());
    for (const auto& limit : m_session.config.limits) {
        m_judgedLimits.push_back(limit.name);
    }
    m_plot->setVerdict(
        plotVerdict(session.results, m_session.config.limits, !m_session.traces.empty()));
    m_dirty = true;
    updateActionStates();
    updateWindowTitle();
    reportHarmonicFamilies();
    nameSessionPoints();
    recordFixes();

    // File what was measured under the campaign test it was measured for.
    const auto campaignRun = std::exchange(m_campaignRun, CampaignRun::None);
    if ((campaignRun == CampaignRun::BenchReference || campaignRun == CampaignRun::BenchCheck) &&
        !m_session.traces.empty())
    {
        finishBenchCheck(m_session.traces.back(), campaignRun == CampaignRun::BenchReference);
    } else if (campaignRun == CampaignRun::NoiseFloor && !m_session.traces.empty()) {
        m_session.noiseFloor = m_session.traces.back();
        PlotSeries floor;
        floor.id = QStringLiteral("noisefloor");
        floor.label = tr("Noise floor");
        floor.colour = QColor{0x5D, 0x6D, 0x7E};
        floor.points = tracePoints(*m_session.noiseFloor);
        m_plot->setSeries(floor);
        reportNoiseFloor(true);
    } else if (campaignRun == CampaignRun::Ambient && !m_session.traces.empty()) {
        if (m_campaignDock->activeTest() != nullptr) {
            m_campaignDock->attachAmbient(m_session.traces.back());
        }
        m_session.ambient = m_session.traces.back();
        m_plot->setSeries(ambientSeries(*m_session.ambient));
        log(tr("Ambient scan kept; the next run's points are compared with it."));
    } else if (campaignRun == CampaignRun::Test) {
        if (m_planActive) {
            ++m_planMeasured;
            QTimer::singleShot(0, this, &MainWindow::runNextPlanTest);
        }
        Session measured = m_session;
        const auto first = std::min(m_runFirstTrace, measured.traces.size());
        measured.traces.erase(measured.traces.begin(),
                              measured.traces.begin() + static_cast<std::ptrdiff_t>(first));
        m_campaignDock->attachSession(measured);
    }
}

void MainWindow::startRun()
{
    // Taken now, so a run refused below leaves nothing set for the next one.
    auto campaignRun = std::exchange(m_campaignRun, CampaignRun::None);
    m_session.config = m_runOverride.value_or(m_configDock->configuration());
    m_runOverride.reset();
    refreshLimitChoice();
    if (auto status = m_session.config.validate(); !status) {
        QMessageBox::warning(
            this, tr("Configuration incomplete"), QString::fromStdString(status.error().message()));
        return;
    }
    if (m_session.config.limits.empty() &&
        QMessageBox::question(this,
                              tr("No limit line selected"),
                              tr("Without a limit line no peak can be flagged and Phase 2 "
                                 "will not run. Continue anyway?")) != QMessageBox::Yes)
    {
        return;
    }

    if (m_session.meta.runId.empty()) {
        m_session.meta = Session::createNew(std::string{ProjectVersion}).meta;
    }
    m_session.config.autosave = true;
    m_session.config.autosavePath =
        autosavePathFor(QString::fromStdString(m_session.meta.runId)).toStdString();

    resetHeldTrace();
    m_resultsDock->clear();
    m_session.results.clear();
    m_session.warnings.clear();
    m_plot->setOverloadWarning(false);
    m_peaks.clear();
    m_selectedFrequency = Hertz{0};
    m_plot->setMarkers({});
    m_plot->removeSeries(QStringLiteral("phase2"));
    m_plot->setVerdict(PlotVerdict{});
    showLimitOverlays();

    // With a campaign test selected, a run is that test's measurement,
    // whichever button started it.
    const auto* test = m_campaignDock->activeTest();
    if (campaignRun == CampaignRun::None && test != nullptr && !m_campaignDock->isLocked()) {
        campaignRun = CampaignRun::Test;
    }
    // An ambient scan needs no test: on the bench it is the session's own.
    m_campaignRun = test != nullptr || campaignRun == CampaignRun::Ambient ||
                            campaignRun == CampaignRun::NoiseFloor ||
                            campaignRun == CampaignRun::BenchReference ||
                            campaignRun == CampaignRun::BenchCheck
                        ? campaignRun
                        : CampaignRun::None;
    m_runFirstTrace = m_session.traces.size();

    m_controller->setConfiguration(m_session.config);
    m_controller->setSessionMeta(m_session.meta);
    startController();
    switch (m_campaignRun) {
        case CampaignRun::Test:
            log(tr("Run started for test '%1'.").arg(QString::fromStdString(test->name)));
            break;
        case CampaignRun::Ambient:
            if (test != nullptr) {
                log(tr("Ambient scan started for test '%1'; switch the equipment under test off.")
                        .arg(QString::fromStdString(test->name)));
            } else {
                log(tr("Ambient scan started; the equipment under test is switched off."));
            }
            break;
        case CampaignRun::NoiseFloor:
            log(tr("Noise floor scan started."));
            break;
        case CampaignRun::BenchReference:
        case CampaignRun::BenchCheck:
            log(tr("Measuring the reference source."));
            break;
        case CampaignRun::None:
            log(tr("Run started."));
            break;
    }
}

void MainWindow::runCampaignTest()
{
    if (m_campaignDock->activeTest() == nullptr) {
        return;
    }
    m_campaignRun = CampaignRun::Test;
    startRun();
}

void MainWindow::runAmbientScan()
{
    if (!analyzerFreeFor(tr("The ambient scan"))) {
        return;
    }
    const auto* test = m_campaignDock->activeTest();
    const auto question = test != nullptr
                              ? tr("Switch the equipment under test off, then start the ambient "
                                   "scan for '%1'.")
                                    .arg(QString::fromStdString(test->name))
                              : tr("Switch the equipment under test off, then start the ambient "
                                   "scan. Verified points the ambient comes within 6 dB of are "
                                   "marked \"ambient\".");
    if (QMessageBox::question(
            this, tr("Ambient scan"), question, QMessageBox::Ok | QMessageBox::Cancel) !=
        QMessageBox::Ok)
    {
        return;
    }
    // The test's own settings, Phase 1 only: with no peak inside the margin
    // threshold, nothing is flagged and Phase 2 does not run.
    auto config = m_configDock->configuration();
    config.peaks.marginThresholdDb = -1000.0;
    m_runOverride = config;
    m_campaignRun = CampaignRun::Ambient;
    startRun();
}

void MainWindow::onTestSelected(const CampaignTest& test)
{
    if (runInProgress()) {
        return;
    }
    m_loadingTest = true;
    m_configDock->setConfiguration(test.config);
    m_loadingTest = false;
    m_session.config = m_configDock->configuration();
    m_controller->setConfiguration(m_session.config);
    refreshLimitChoice();

    m_peaks.clear();
    m_selectedFrequency = Hertz{0};
    m_plot->setMarkers({});
    showTest(*m_plot, test);
    // The test's ambient scan is the one its points are compared with.
    m_session.ambient = test.ambient;
    auto points = test.session ? test.session->results : std::vector<MeasurementPoint>{};
    if (test.ambient) {
        markAmbient(points, *test.ambient);
    }
    m_resultsDock->setPoints(points);
    m_judgedLimits.clear();
    m_judgedLimits.reserve(m_session.config.limits.size());
    for (const auto& limit : m_session.config.limits) {
        m_judgedLimits.push_back(limit.name);
    }
}

void MainWindow::exportCampaignReport()
{
    const auto* campaign = m_campaignDock->campaign();
    if (campaign == nullptr) {
        log(tr("No campaign is open."));
        return;
    }
    const auto path = QFileDialog::getSaveFileName(this,
                                                   tr("Generate campaign report"),
                                                   QStringLiteral("campaign-report.pdf"),
                                                   tr("PDF documents (*.pdf)"));
    if (path.isEmpty()) {
        return;
    }
    reporting::CampaignReportRenderer renderer;
    renderer.setSpectrumRenderer(&renderTestSpectrum);
    if (auto status = renderer.render(*campaign, m_reportTemplate, path); !status) {
        QMessageBox::warning(
            this, tr("Report failed"), QString::fromStdString(status.error().message()));
        return;
    }
    log(tr("Campaign report written to %1").arg(path));
}

void MainWindow::openSetupLibrary()
{
    showSetupLibrary(std::nullopt);
}

void MainWindow::showSetupLibrary(const std::optional<TestSetup>& unsaved)
{
    SetupLibraryDialog dialog{this};
    dialog.setReportTemplate(m_reportTemplate);
    const auto* test = m_campaignDock->activeTest();
    if (runInProgress()) {
        dialog.setApplyTarget(QString{});
    } else if (test != nullptr && !m_campaignDock->isLocked()) {
        dialog.setApplyTarget(tr("test '%1'").arg(QString::fromStdString(test->name)));
    } else {
        dialog.setApplyTarget(tr("run configuration"));
    }
    connect(&dialog, &SetupLibraryDialog::applyRequested, this, &MainWindow::applySetupFromLibrary);
    if (unsaved) {
        dialog.addUnsavedSetup(*unsaved);
    }
    dialog.exec();
}

void MainWindow::applySetupFromLibrary(const TestSetup& setup)
{
    if (m_campaignDock->activeTest() != nullptr && !m_campaignDock->isLocked()) {
        m_campaignDock->applySetup(setup);
        return;
    }
    applySetupToSession(setup);
}

void MainWindow::applySetupToSession(const TestSetup& chosen, bool connect)
{
    // A copy: the set-up is often one of m_benches, which refreshBenches()
    // below reloads, freeing what a reference would still point at.
    const TestSetup setup = chosen; // NOLINT(performance-unnecessary-copy-initialization)
    // No campaign test: the set-up's run settings and corrections go into the
    // run configuration, its name into the session's test set-up field, and a
    // copy of it into the session, which the report draws.
    m_configDock->setConfiguration(setup.runConfiguration(m_configDock->configuration()));
    m_session.config = m_configDock->configuration();
    m_controller->setConfiguration(m_session.config);
    m_session.meta.testSetup = setup.name;
    m_session.setup = setup;
    refreshAnalyzerPanel();
    m_dirty = true;
    QSettings{}.setValue(QStringLiteral("bench/setupId"), QString::fromStdString(setup.id));
    refreshBenches(QString::fromStdString(setup.id));
    showLimitOverlays();
    updatePlotSettings();
    refreshLimitChoice();
    refreshInstrumentButton();
    updateWindowTitle();
    log(tr("Set-up '%1': %2 run settings, %n correction(s).",
           nullptr,
           static_cast<int>(setup.corrections().size()))
            .arg(QString::fromStdString(setup.name),
                 setup.run ? tr("its own") : tr("the current")));
    if (connect) {
        connectToBench();
    }
}

void MainWindow::refreshBenches(const QString& selectId)
{
    const QSignalBlocker blocker{m_benchSetup};
    m_benches = SetupLibrary{setupLibraryDirectory()}.load().setups;
    m_benchSetup->clear();
    m_benchSetup->addItem(tr("No set-up"));
    int select = 0;
    for (std::size_t i = 0; i < m_benches.size(); ++i) {
        const auto& bench = m_benches[i];
        const auto method = setupMethodName(bench.method);
        m_benchSetup->addItem(QString::fromStdString(bench.name), QString::fromStdString(bench.id));
        m_benchSetup->setItemData(
            static_cast<int>(i) + 1,
            QString::fromUtf8(method.data(), static_cast<qsizetype>(method.size())),
            Qt::ToolTipRole);
        if (!selectId.isEmpty() && QString::fromStdString(bench.id) == selectId) {
            select = static_cast<int>(i) + 1;
        }
    }
    m_benchSetup->insertSeparator(m_benchSetup->count());
    m_benchSetup->addItem(tr("Manage set-ups…"), QStringLiteral(":manage"));
    m_benchSetup->setCurrentIndex(select);
}

void MainWindow::chooseBench(int index)
{
    const QString current =
        m_session.setup ? QString::fromStdString(m_session.setup->id) : QString{};
    if (m_benchSetup->itemData(index).toString() == QStringLiteral(":manage")) {
        openSetupLibrary();
        refreshBenches(current);
        return;
    }
    if (runInProgress()) {
        log(tr("The set-up cannot change while a run is in progress."));
        refreshBenches(current);
        return;
    }
    if (index <= 0) {
        // Measuring without a documented bench: the settings stay as they are.
        m_session.setup.reset();
        m_session.meta.testSetup.clear();
        QSettings{}.remove(QStringLiteral("bench/setupId"));
        refreshInstrumentButton();
        refreshLimitChoice();
        return;
    }
    applySetupToSession(m_benches[static_cast<std::size_t>(index - 1)]);
}

void MainWindow::refreshLimitChoice()
{
    const QSignalBlocker blocker{m_benchLimit};
    m_benchLimit->clear();
    // From the settings themselves: they are what the next run uses.
    const auto limits = m_configDock->configuration().limits;
    int select = -1;
    // Only the standards of the set-up's kind: a conducted set-up offers
    // conducted limits, a radiated one radiated limits.
    // In Live every standard, to hold any against what is seen; otherwise the
    // set-up's kind.
    const auto kind = m_session.setup && !m_live ? limitKindOf(m_session.setup->method)
                                                 : std::optional<EmissionKind>{};
    auto names = builtInLimitLineNames();
    if (kind) {
        std::erase_if(names, [&kind](const std::string& name) {
            const auto limit = builtInLimitLine(name);
            return limit && limit->kind != *kind;
        });
    }
    m_benchLimit->setToolTip(
        m_live  ? tr("Every standard while Live runs: drawn over the sweep, which stays as it is")
        : !kind ? tr("The limit lines this run is judged against")
        : *kind == EmissionKind::Conducted
            ? tr("Conducted limits only: the set-up measures on the cables")
            : tr("Radiated limits only: the set-up measures the field"));
    // None at all is always a choice.
    m_benchLimit->addItem(tr("No limit line"), QString::fromLatin1(NoLimitChoice));
    if (limits.empty()) {
        select = 0;
    }
    const auto inCatalogue = [&names](const QString& name) {
        return std::ranges::find(names, name.toStdString()) != names.end();
    };
    const auto chosen = [&limits](const QString& name) {
        return std::ranges::any_of(
            limits, [&name](const LimitLine& limit) { return limit.name == name.toStdString(); });
    };
    for (const auto& name : names) {
        const QString text = QString::fromStdString(name);
        m_benchLimit->addItem(text, text);
        if (limits.size() == 1 && limits.front().name == name) {
            select = m_benchLimit->count() - 1;
        }
        // After a quasi-peak limit with an average one, the two of them at once.
        const auto average = averageCounterpart(text);
        if (!average.isEmpty() && inCatalogue(average)) {
            QString both = text;
            both.chop(4);
            both += QStringLiteral("(QP + AV)");
            const QString pair = QLatin1String(PairChoice) + text;
            m_benchLimit->addItem(both, pair);
            m_benchLimit->setItemData(
                m_benchLimit->count() - 1,
                tr("Each peak is measured with both detectors and judged against both limits"),
                Qt::ToolTipRole);
            if (limits.size() == 2 && chosen(text) && chosen(average)) {
                select = m_benchLimit->count() - 1;
            }
        }
    }
    if (select < 0) {
        // Not one catalogue limit: say what it is, and leave changing it to
        // the run settings.
        QString text = limits.size() == 1
                           ? QString::fromStdString(limits.front().name)
                           : tr("%n limit lines", nullptr, static_cast<int>(limits.size()));
        // One of the other kind, left from before the set-up was chosen.
        const bool otherKind = kind && std::ranges::any_of(limits, [&kind](const LimitLine& limit) {
                                   return limit.kind != *kind;
                               });
        if (otherKind) {
            text = *kind == EmissionKind::Conducted ? tr("%1 – not conducted, choose one").arg(text)
                                                    : tr("%1 – not radiated, choose one").arg(text);
        }
        m_benchLimit->insertItem(0, text);
        select = 0;
    }
    m_benchLimit->setCurrentIndex(select);
}

void MainWindow::refreshInstrumentButton()
{
    if (m_connected) {
        m_instrumentButton->setText(QStringLiteral("● %1").arg(
            m_instrumentName.isEmpty() ? tr("Connected") : m_instrumentName));
        m_instrumentButton->setToolTip(tr("Connected. The menu disconnects or opens the list "
                                          "of instruments."));
        m_instrumentButton->setProperty("state", QStringLiteral("connected"));
    } else if (m_session.setup && m_session.setup->instrument) {
        m_instrumentButton->setText(
            tr("Connect %1")
                .arg(QString::fromStdString(m_session.setup->instrument->displayName())));
        m_instrumentButton->setToolTip(tr("Connect the set-up's analyzer"));
        m_instrumentButton->setProperty("state", QStringLiteral("ready"));
    } else {
        m_instrumentButton->setText(tr("Connect instrument…"));
        m_instrumentButton->setToolTip(tr("Find and connect an analyzer"));
        m_instrumentButton->setProperty("state", QStringLiteral("disconnected"));
    }
    repolish(m_instrumentButton);
}

void MainWindow::connectToBench()
{
    if (m_connected || runInProgress()) {
        if (m_connected && m_session.setup && m_session.setup->instrument &&
            m_connectedTo != m_session.setup->instrument && !runInProgress())
        {
            // Another analyzer than the set-up's: change over to it.
            m_controller->disconnectInstrument();
        } else {
            if (m_connected) {
                showAnalyzerSettings();
            }
            return;
        }
    }
    if (!m_session.setup || !m_session.setup->instrument) {
        m_instrumentDialog->show();
        m_instrumentDialog->raise();
        return;
    }
    log(tr("Connecting to %1…")
            .arg(QString::fromStdString(m_session.setup->instrument->displayName())));
    onConnectRequested(*m_session.setup->instrument,
                       QString::fromStdString(m_session.setup->driverId));
}

void MainWindow::storeSetup(const TestSetup& setup)
{
    if (auto status = SetupLibrary{setupLibraryDirectory()}.save(setup); !status) {
        QMessageBox::warning(
            this, tr("Save to set-up"), QString::fromStdString(status.error().message()));
        return;
    }
    m_session.setup = setup;
    refreshAnalyzerPanel();
    refreshBenches(QString::fromStdString(setup.id));
    refreshInstrumentButton();
}

void MainWindow::saveInstrumentToSetup()
{
    if (!m_session.setup) {
        QMessageBox::information(this,
                                 tr("Save to set-up"),
                                 tr("Choose a set-up in the top bar first: the connection is "
                                    "kept in it."));
        return;
    }
    if (!m_connected || !m_connectedTo) {
        QMessageBox::information(
            this, tr("Save to set-up"), tr("Connect the analyzer first, then save it."));
        return;
    }
    const TransportDescriptor connected = *m_connectedTo;
    auto setup = *m_session.setup;
    setup.instrument = connected;
    setup.driverId = m_connectedDriver.toStdString();
    setup.modifiedAt = std::chrono::system_clock::now();
    storeSetup(setup);
    log(tr("Set-up '%1' now connects %2.")
            .arg(QString::fromStdString(setup.name),
                 QString::fromStdString(connected.displayName())));
}

void MainWindow::saveRunSettingsToSetup()
{
    if (!m_session.setup) {
        QMessageBox::information(this,
                                 tr("Save to set-up"),
                                 tr("Choose a set-up in the top bar first: the run settings are "
                                    "kept in it."));
        return;
    }
    auto setup = *m_session.setup;
    RunConfiguration run = m_configDock->configuration();
    // What belongs to one run, or comes from the devices, is not kept.
    run.corrections.clear();
    run.autosavePath.clear();
    run.verifyOnly.clear();
    setup.run = run;
    setup.modifiedAt = std::chrono::system_clock::now();
    storeSetup(setup);
    log(tr("Set-up '%1' keeps these run settings.").arg(QString::fromStdString(setup.name)));
}

void MainWindow::runDutComparisonTemplate()
{
#ifdef Q_OS_WIN
    if (!analyzerFreeFor(tr("The DUT off/on comparison"))) {
        return;
    }
    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("dutComparisonTemplate"));
    dialog.setWindowTitle(tr("DUT off/on comparison"));
    auto* form = new QFormLayout{&dialog};
    auto* hint = new QLabel{
        tr("Record DUT-off max hold, prompt for DUT on, record the same number of sweeps, then "
           "return the comparison to Results, verify the peaks and save the complete session."),
        &dialog};
    hint->setWordWrap(true);
    form->addRow(hint);
    const auto config = m_configDock->configuration();
    auto* start = new QDoubleSpinBox{&dialog};
    auto* stop = new QDoubleSpinBox{&dialog};
    for (auto* frequency : {start, stop}) {
        frequency->setRange(0.000001, 100000.0);
        frequency->setDecimals(6);
        frequency->setSuffix(tr(" MHz"));
    }
    start->setValue(toMegahertz(config.span.start));
    stop->setValue(toMegahertz(config.span.stop));
    auto* sweeps = new QSpinBox{&dialog};
    sweeps->setRange(1, 10000);
    sweeps->setValue(5);
    auto* settle = new QSpinBox{&dialog};
    settle->setRange(0, 3600);
    settle->setValue(3);
    settle->setSuffix(tr(" s"));
    form->addRow(tr("Start"), start);
    form->addRow(tr("Stop"), stop);
    form->addRow(tr("Complete sweeps per state"), sweeps);
    form->addRow(tr("Settling time"), settle);
    auto* autoVerify = new QCheckBox{tr("Automatically measure peaks and save results"), &dialog};
    autoVerify->setObjectName(QStringLiteral("autoVerifyComparisonPeaks"));
    autoVerify->setChecked(true);
    form->addRow(autoVerify);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Run comparison"));
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (stop->value() <= start->value()) {
        QMessageBox::warning(this, tr("Invalid range"), tr("Stop must exceed start."));
        return;
    }
    const auto script = QDir{QCoreApplication::applicationDirPath()}.filePath(
        QStringLiteral("scripts/compare-dut.ps1"));
    if (!QFileInfo::exists(script)) {
        QMessageBox::warning(this,
                             tr("Template missing"),
                             tr("The packaged comparison script was not found. Rebuild PeakEmi."));
        return;
    }
    findChild<QAction*>(QStringLiteral("actionScripting"))->setChecked(true);
    if (!m_scriptServer->isListening())
        return;
    QProcess process;
    process.setProgram(QStringLiteral("powershell.exe"));
    process.setArguments({QStringLiteral("-NoProfile"),
                          QStringLiteral("-NoExit"),
                          QStringLiteral("-File"),
                          script,
                          QStringLiteral("-Sweeps"),
                          QString::number(sweeps->value()),
                          QStringLiteral("-StartMHz"),
                          QString::number(start->value(), 'f', 6),
                          QStringLiteral("-StopMHz"),
                          QString::number(stop->value(), 'f', 6),
                          QStringLiteral("-SettleSeconds"),
                          QString::number(settle->value()),
                          QStringLiteral("-Port"),
                          QString::number(m_scriptServer->port())});
    if (!autoVerify->isChecked()) {
        auto arguments = process.arguments();
        arguments.append(QStringLiteral("-SkipPeakVerification"));
        process.setArguments(arguments);
    }
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= CREATE_NEW_CONSOLE;
        args->startupInfo->dwFlags &= ~STARTF_USESTDHANDLES;
    });
    if (!process.startDetached())
        QMessageBox::warning(this, tr("Cannot launch template"), process.errorString());
#endif
}

Status MainWindow::loadDutComparison(const QString& directory)
{
    const auto read = [&directory](const QString& name) -> Result<QJsonObject> {
        QFile file{QDir{directory}.filePath(name)};
        if (!file.open(QIODevice::ReadOnly))
            return fail(ErrorCode::ParseFailure, file.errorString().toStdString());
        const auto document = QJsonDocument::fromJson(file.readAll());
        auto object = document.object();
        if (!document.isObject() ||
            object.value(QStringLiteral("state")).toString() != QLatin1String("complete") ||
            object.value(QStringLiteral("completed_sweeps")).toInt() < 1 ||
            object.value(QStringLiteral("completed_sweeps")) !=
                object.value(QStringLiteral("target_sweeps")))
        {
            return fail(ErrorCode::InvalidConfiguration,
                        "comparison file is not a completed capture");
        }
        // Older scripts kept acquisition provenance in the companion CSV.
        QFile csv{QDir{directory}.filePath(
            QString{name}.replace(QStringLiteral(".json"), QStringLiteral(".csv")))};
        if (csv.open(QIODevice::ReadOnly)) {
            while (!csv.atEnd()) {
                const auto line = QString::fromUtf8(csv.readLine()).trimmed();
                if (!line.startsWith(QLatin1Char('#')))
                    break;
                for (const auto* key : {"acquired_at", "detector"}) {
                    const auto nameKey = QString::fromLatin1(key);
                    const auto prefix = QStringLiteral("# %1:").arg(nameKey);
                    if (!object.contains(nameKey) && line.startsWith(prefix))
                        object.insert(nameKey, line.mid(prefix.size()).trimmed());
                }
            }
        }
        return object;
    };
    auto offJson = read(QStringLiteral("dut-off.json"));
    if (!offJson)
        return std::unexpected(offJson.error());
    auto onJson = read(QStringLiteral("dut-on.json"));
    if (!onJson)
        return std::unexpected(onJson.error());
    if (offJson->value(QStringLiteral("config")) != onJson->value(QStringLiteral("config")) ||
        offJson->value(QStringLiteral("unit")) != onJson->value(QStringLiteral("unit")) ||
        offJson->value(QStringLiteral("instrument")) !=
            onJson->value(QStringLiteral("instrument")) ||
        offJson->value(QStringLiteral("frequency_hz")) !=
            onJson->value(QStringLiteral("frequency_hz")) ||
        offJson->value(QStringLiteral("completed_sweeps")) !=
            onJson->value(QStringLiteral("completed_sweeps")))
    {
        return fail(ErrorCode::InvalidConfiguration,
                    "comparison settings, units, instrument, sweeps or frequency grids differ");
    }
    auto sessionObject = QJsonDocument::fromJson(
                             QByteArray::fromStdString(SessionSerializer::toJson(Session{}, false)))
                             .object();
    sessionObject.insert(QStringLiteral("config"), offJson->value(QStringLiteral("config")));
    const auto captured = SessionSerializer::fromJson(
        QJsonDocument{sessionObject}.toJson(QJsonDocument::Compact).toStdString());
    if (!captured)
        return std::unexpected(captured.error());
    const auto decode = [&captured](const QJsonObject& object) -> Result<Trace> {
        const auto unit =
            amplitudeUnitFromKey(object.value(QStringLiteral("unit")).toString().toStdString());
        if (!unit)
            return fail(ErrorCode::ParseFailure, "unknown comparison unit");
        Trace trace;
        trace.unit = *unit;
        trace.params = captured->config.phase1SweepParams(captured->config.span);
        trace.detector =
            detectorFromKey(object.value(QStringLiteral("detector")).toString().toStdString())
                .value_or(trace.params.detector);
        trace.corrected = object.value(QStringLiteral("corrected")).toBool(true);
        if (const auto time =
                fromIso8601(object.value(QStringLiteral("acquired_at")).toString().toStdString()))
            trace.acquiredAt = *time;
        trace.source =
            scpi::parseIdn(object.value(QStringLiteral("instrument")).toString().toStdString());
        const auto frequencies = object.value(QStringLiteral("frequency_hz")).toArray();
        const auto levels = object.value(QStringLiteral("levels")).toArray();
        if (frequencies.size() < 2 || frequencies.size() != levels.size())
            return fail(ErrorCode::ParseFailure, "invalid comparison arrays");
        for (qsizetype i = 0; i < frequencies.size(); ++i) {
            const double frequency = frequencies[i].toDouble(-1.0);
            const double level = levels[i].toDouble(std::numeric_limits<double>::quiet_NaN());
            if (!frequencies[i].isDouble() || !levels[i].isDouble() || !std::isfinite(frequency) ||
                !std::isfinite(level) || frequency <= 0.0 || frequency > 1e12 ||
                frequency != std::round(frequency) ||
                (!trace.axis.explicitPoints.empty() &&
                 frequency <= static_cast<double>(trace.axis.explicitPoints.back().value())))
            {
                return fail(ErrorCode::ParseFailure, "invalid or unordered comparison data");
            }
            trace.axis.explicitPoints.push_back(Hertz{std::llround(frequency)});
            trace.amplitudes.push_back(level);
        }
        trace.axis.start = trace.axis.explicitPoints.front();
        trace.axis.stop = trace.axis.explicitPoints.back();
        trace.axis.points = trace.size();
        return trace;
    };
    auto off = decode(*offJson);
    if (!off)
        return std::unexpected(off.error());
    auto on = decode(*onJson);
    if (!on)
        return std::unexpected(on.error());
    showDutComparison(*off, *on, true);
    log(tr("DUT comparison loaded from %1; select peaks in Results to verify them.")
            .arg(directory));
    return {};
}

void MainWindow::showDutComparison(Trace off, Trace on, bool store)
{
    off.label = "DUT off max hold";
    on.label = "DUT on max hold";
    const auto delta = combineTraces(on, off, TraceOperation::Difference);
    if (!delta || on.axis != off.axis)
        return;
    const auto config = m_configDock->configuration();
    std::vector<ResultsDock::ComparisonPoint> rows;
    const auto add = [&](int index, const QString& reason) {
        const auto frequency = on.axis.frequencyAt(index);
        if (std::any_of(rows.begin(), rows.end(), [&](const auto& row) {
                return std::abs((row.frequency - frequency).value()) <
                       std::max<std::int64_t>(1, config.peaks.minimumSpacing.value());
            }))
            return;
        const auto bin = static_cast<std::size_t>(index);
        rows.push_back({frequency,
                        off.amplitudes[bin],
                        on.amplitudes[bin],
                        delta->amplitudes[bin],
                        on.unit,
                        reason});
    };
    std::vector<LimitLine> limits;
    for (const auto& limit : config.limits)
        if (limit.unit == on.unit)
            limits.push_back(limit);
    auto peakSettings = config.peaks;
    peakSettings.requireLimit = true;
    for (const auto& peak : detectPeaks(on, LimitEvaluator{limits}, peakSettings))
        add(peak.index, tr("Near limit"));
    std::vector<int> order;
    for (int i = 0; i < delta->size(); ++i)
        if (delta->amplitudes[static_cast<std::size_t>(i)] > 0.0)
            order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return delta->amplitudes[static_cast<std::size_t>(a)] >
               delta->amplitudes[static_cast<std::size_t>(b)];
    });
    const int maximum = config.peaks.maximumCount > 0 ? config.peaks.maximumCount : on.size();
    for (const int index : order) {
        if (static_cast<int>(rows.size()) >= maximum)
            break;
        add(index, tr("Increase"));
    }
    m_resultsDock->setComparison(rows);
    m_resultsDock->show();
    m_resultsDock->raise();
    m_comparisonUnit = on.unit;
    m_comparisonVerificationState = QStringLiteral("idle");
    m_comparisonVerificationError.clear();
    m_comparisonVerificationCompleted = 0;
    m_comparisonVerificationTarget = 0;
    const auto baseline = m_tracesDock->upsertReference(off, tr("DUT comparison baseline"));
    m_tracesDock->upsertReference(on, tr("DUT comparison DUT-on max hold"));
    if (store) {
        for (const auto& trace : {off, on}) {
            const auto existing =
                std::find_if(m_session.traces.begin(),
                             m_session.traces.end(),
                             [&](const Trace& stored) { return stored.label == trace.label; });
            if (existing == m_session.traces.end())
                m_session.traces.push_back(trace);
            else
                *existing = trace;
        }
        m_dirty = true;
        updateWindowTitle();
    }
    m_liveTrace = makeTracePtr(on);
    m_maxHold = on;
    m_tracesDock->setCurrentTrace(on);
    m_tracesDock->setMaxHoldTrace(on);
    m_tracesDock->showDifferenceTo(baseline);
}

Status MainWindow::validateComparisonVerification(const std::vector<Hertz>& frequencies,
                                                  std::optional<AmplitudeUnit> expectedUnit) const
{
    if (!m_connected || runInProgress())
        return fail(ErrorCode::InvalidConfiguration,
                    "verification needs a connected, idle analyzer");
    if (m_campaignDock->activeTest() != nullptr && m_campaignDock->isLocked())
        return fail(ErrorCode::InvalidConfiguration, "the campaign is locked");
    auto config = m_configDock->configuration();
    config.verifyOnly = frequencies;
    if (auto valid = config.validate(); !valid)
        return valid;
    const auto unit = resultingUnit(m_controller->capabilities().nativeUnit, config.corrections);
    if ((expectedUnit && unit != *expectedUnit) ||
        std::any_of(config.limits.begin(), config.limits.end(), [unit](const LimitLine& limit) {
            return limit.unit != unit;
        }))
    {
        return fail(ErrorCode::InvalidConfiguration,
                    "comparison, corrected measurement and limit units must match; configure "
                    "compatible limits/corrections first");
    }
    for (const auto frequency : frequencies) {
        for (const auto detector : config.verificationDetectors()) {
            if (auto valid = m_controller->capabilities().validate(
                    config.phase2SweepParams(frequency, detector));
                !valid)
                return valid;
        }
    }
    return {};
}

Status MainWindow::startComparisonVerification(std::vector<Hertz> frequencies, bool replaceResults)
{
    if (!m_comparisonUnit)
        return fail(ErrorCode::InvalidConfiguration, "load a DUT comparison first");
    if (auto valid = validateComparisonVerification(frequencies, m_comparisonUnit); !valid)
        return valid;
    if (replaceResults) {
        m_resultsDock->setPoints({});
        m_session.results.clear();
        m_plot->removeSeries(QStringLiteral("phase2"));
        m_plot->setVerdict(PlotVerdict{});
        m_dirty = true;
        updateWindowTitle();
    }
    m_comparisonVerificationError.clear();
    m_comparisonVerificationCompleted = 0;
    m_comparisonVerificationDetectors.clear();
    for (const auto detector : m_configDock->configuration().verificationDetectors())
        m_comparisonVerificationDetectors.append(qs(detectorKey(detector)));
    m_comparisonVerificationTarget = static_cast<int>(frequencies.size()) *
                                     static_cast<int>(m_comparisonVerificationDetectors.size());
    if (frequencies.empty()) {
        m_comparisonVerificationState = QStringLiteral("skipped");
        log(tr("No comparison peaks selected for verification."));
        return {};
    }
    m_comparisonVerificationState = QStringLiteral("running");
    m_tracesDock->showDifferenceTo(-1);
    verifyFrequencies(std::move(frequencies));
    return {};
}

void MainWindow::measureComparisonPeaks(std::vector<Hertz> frequencies)
{
    if (auto started = startComparisonVerification(std::move(frequencies)); !started) {
        QMessageBox::warning(
            this, tr("Cannot verify peaks"), QString::fromStdString(started.error().message()));
    }
}

void MainWindow::verifyFrequencies(std::vector<Hertz> frequencies)
{
    if (frequencies.empty()) {
        return;
    }
    if (!m_connected || runInProgress()) {
        log(tr("Re-measuring needs a connected instrument and no run in progress."));
        return;
    }
    if (m_campaignDock->activeTest() != nullptr && m_campaignDock->isLocked()) {
        log(tr("The campaign is locked, so its measurements stay as they are."));
        return;
    }
    auto config = m_configDock->configuration();
    config.verifyOnly = std::move(frequencies);
    config.autosave = false;
    if (auto status = config.validate(); !status) {
        QMessageBox::warning(
            this, tr("Configuration incomplete"), QString::fromStdString(status.error().message()));
        return;
    }
    // A re-measured point replaces the stored one it lies within half a
    // verification span of; in zero span, within 10 kHz.
    m_verifyTolerance = std::max(config.verificationSpan / 2, kilohertz(10));
    m_verifyOnly = true;
    m_session.config = m_configDock->configuration();
    const auto count = static_cast<int>(config.verifyOnly.size());
    const auto detector = detectorKey(config.verificationDetector);
    m_controller->setConfiguration(config);
    m_controller->setSessionMeta(m_session.meta);
    startController();
    log(tr("Re-measuring %n peak(s) with the %1 detector.", nullptr, count)
            .arg(QString::fromUtf8(detector.data(), static_cast<qsizetype>(detector.size()))));
}

void MainWindow::togglePause()
{
    if (m_phase == MeasurementEngine::Phase::Paused) {
        m_controller->resume();
    } else {
        m_controller->pause();
    }
}

void MainWindow::abortRun()
{
    if (m_phase != MeasurementEngine::Phase::Phase1Sweep &&
        m_phase != MeasurementEngine::Phase::Phase2Dwell &&
        m_phase != MeasurementEngine::Phase::PeakAnalysis &&
        m_phase != MeasurementEngine::Phase::Paused)
    {
        return;
    }
    if (QMessageBox::question(this,
                              tr("Stop"),
                              tr("Stop the running measurement? Results collected so far are "
                                 "kept.")) != QMessageBox::Yes)
    {
        return;
    }
    // An aborted test ends a whole-plan run too, rather than going on.
    stopPlan(tr("stopped by aborting the run"));
    m_controller->abort();
    log(tr("Stop requested."));
}

void MainWindow::newSession()
{
    if (!confirmDiscardChanges()) {
        return;
    }
    // Which bench, asked first: cancelling it keeps the session there is.
    std::optional<TestSetup> setup;
    if (SessionSetupDialog::askOnNewSession()) {
        SessionSetupDialog chooser{this};
        if (chooser.hasSetups()) {
            if (chooser.exec() != QDialog::Accepted) {
                return;
            }
            setup = chooser.chosen();
        }
    }
    resetHeldTrace();
    m_session = Session::createNew(std::string{ProjectVersion});
    m_session.config = m_configDock->configuration();
    m_sessionPath.clear();
    // The references belong to the session they were saved with.
    m_tracesDock->setReferences({});
    refreshCatchStatus();
    m_resultsDock->clear();
    m_liveTrace.reset();
    m_plot->clearSeries();
    m_plot->setLabels({});
    m_plot->setReferenceLines({});
    m_plot->setVerdict(PlotVerdict{});
    m_tracesDock->setCurrentTrace(std::nullopt);
    showLimitOverlays();
    if (setup) {
        applySetupToSession(*setup);
    }
    updatePlotSettings();
    m_dirty = false;
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::openSession()
{
    if (!confirmDiscardChanges()) {
        return;
    }
    const auto path = QFileDialog::getOpenFileName(
        this, tr("Open session"), {}, tr("PeakEmi sessions (*.json);;All files (*)"));
    if (!path.isEmpty()) {
        openSessionFile(path);
    }
}

void MainWindow::openSessionFile(const QString& path)
{
    auto session = SessionSerializer::load(path);
    if (!session) {
        QMessageBox::warning(
            this, tr("Cannot open session"), QString::fromStdString(session.error().message()));
        return;
    }

    showSessionInWindow(std::move(*session), path);
    rememberRecent(path);
    log(tr("Opened %1").arg(path));
}

void MainWindow::showSessionInWindow(Session session, const QString& path)
{
    resetHeldTrace();
    m_session = std::move(session);
    m_sessionPath = path;
    m_dirty = path.isEmpty();
    m_tracesDock->setReferences(m_session.references);
    refreshCatchStatus();

    m_configDock->setConfiguration(m_session.config);
    m_settingsUndo.clear();
    m_settingsBaseline = m_configDock->configuration();
    m_lastSettingsChange.invalidate();
    if (m_undoSettingsAction != nullptr) {
        m_undoSettingsAction->setEnabled(false);
    }
    refreshAnalyzerPanel();
    m_resultsDock->setPoints(m_session.results);
    m_judgedLimits.clear();
    m_judgedLimits.reserve(m_session.config.limits.size());
    for (const auto& limit : m_session.config.limits) {
        m_judgedLimits.push_back(limit.name);
    }
    m_liveTrace.reset();
    m_plot->clearSeries();
    m_plot->setLabels(plotLabels(m_session.labels));
    m_plot->setReferenceLines(plotReferenceLines(m_session.referenceLines));
    {
        QVector<PainterPlotBackend::UserMarker> markers;
        m_markerNotes.clear();
        for (const auto& marker : m_session.markers) {
            markers.append(PainterPlotBackend::UserMarker{
                .number = marker.number,
                .frequency = static_cast<double>(marker.frequency.value()),
                .colour = QColor::fromString(QString::fromStdString(marker.colour)),
                .trace = QString::fromStdString(marker.trace)});
            if (!marker.note.empty()) {
                m_markerNotes[marker.number] = QString::fromStdString(marker.note);
            }
        }
        m_plot->setUserMarkers(markers);
        refreshMarkerTable();
    }
    if (m_session.ambient) {
        m_plot->setSeries(ambientSeries(*m_session.ambient));
    }
    if (m_session.noiseFloor) {
        PlotSeries floor;
        floor.id = QStringLiteral("noisefloor");
        floor.label = tr("Noise floor");
        floor.colour = QColor{0x5D, 0x6D, 0x7E};
        floor.points = tracePoints(*m_session.noiseFloor);
        m_plot->setSeries(floor);
    }
    m_plot->setVerdict(
        plotVerdict(m_session.results, m_session.config.limits, !m_session.traces.empty()));
    showLimitOverlays();
    if (!m_session.traces.empty()) {
        const auto& trace = m_session.traces.back();
        PlotSeries series;
        series.id = QStringLiteral("trace:live");
        series.label = QString::fromStdString(trace.label);
        series.colour = traceColour();
        series.role = PlotRole::Trace;
        series.points = tracePoints(trace);
        m_plot->setSeries(series);
        m_plot->setAmplitudeLabel(qs(amplitudeUnitKey(trace.unit)));
        m_plot->autoScale();
        m_tracesDock->setCurrentTrace(trace);
    } else {
        m_tracesDock->setCurrentTrace(std::nullopt);
    }
    updatePlotSettings();
    m_resultsDock->setComparison({});
    const Trace* off = nullptr;
    const Trace* on = nullptr;
    for (const auto& trace : m_session.traces) {
        if (trace.label == "DUT off max hold")
            off = &trace;
        if (trace.label == "DUT on max hold")
            on = &trace;
    }
    if (off && on)
        showDutComparison(*off, *on, false);
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::keepLiveTracesForSave()
{
    const auto shown = m_plot->seriesIds();
    std::vector<std::pair<Trace, QString>> live;
    if (m_maxHold && !m_maxHold->isEmpty() && shown.contains(QStringLiteral("trace:maxhold"))) {
        live.emplace_back(*m_maxHold, tr("Kept from Live when the session was saved"));
    }
    if (m_liveTrace && !m_liveTrace->isEmpty() && shown.contains(QStringLiteral("trace:live"))) {
        live.emplace_back(*m_liveTrace, tr("Live's last sweep, kept when the session was saved"));
    }
    const auto kept = m_tracesDock->references();
    const auto time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    for (auto& [trace, source] : live) {
        const bool already =
            std::any_of(kept.begin(), kept.end(), [&trace](const ReferenceTrace& reference) {
                return reference.trace.axis == trace.axis &&
                       reference.trace.amplitudes == trace.amplitudes;
            });
        if (already) {
            continue;
        }
        const auto name = trace.label.empty() ? tr("Live") : QString::fromStdString(trace.label);
        trace.label = tr("%1, %2").arg(name, time).toStdString();
        m_tracesDock->addReference(std::move(trace), source);
        log(tr("%1 kept as a reference, so the saved session has it.").arg(name));
    }
}

QString MainWindow::sessionsFolder()
{
    return QSettings{}
        .value(QStringLiteral("sessions/folder"),
               QString{QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) +
                       QStringLiteral("/PeakEmi")})
        .toString();
}

QString MainWindow::autoSessionPath() const
{
    // What was measured, and when: the name someone looks for later.
    auto base = QString::fromStdString(m_session.meta.eutName).trimmed();
    if (base.isEmpty()) {
        base = tr("session");
    }
    base.replace(QRegularExpression{QStringLiteral("[^\\w.-]+")}, QStringLiteral("-"));
    while (base.startsWith(QLatin1Char('-')) || base.endsWith(QLatin1Char('-'))) {
        base = base.startsWith(QLatin1Char('-')) ? base.mid(1) : base.chopped(1);
    }
    if (base.isEmpty()) {
        base = QStringLiteral("session");
    }
    const auto folder = sessionsFolder();
    QDir{}.mkpath(folder);
    const QString stem = folder + QLatin1Char('/') + base + QLatin1Char('_') +
                         QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HHmm"));
    QString path = stem + QStringLiteral(".json");
    for (int copy = 2; QFileInfo::exists(path); ++copy) {
        path = stem + QStringLiteral("-%1.json").arg(copy);
    }
    return path;
}

void MainWindow::chooseSessionsFolder()
{
    const auto folder =
        QFileDialog::getExistingDirectory(this, tr("Folder for new sessions"), sessionsFolder());
    if (folder.isEmpty()) {
        return;
    }
    QSettings{}.setValue(QStringLiteral("sessions/folder"), folder);
    log(tr("New sessions are saved in %1.").arg(QDir::toNativeSeparators(folder)));
}

bool MainWindow::saveSession()
{
    // A new session needs no dialog: named after its EUT and the time, in
    // the sessions folder. Save as gives it another name or place.
    const bool named = m_sessionPath.isEmpty();
    if (named) {
        m_sessionPath = autoSessionPath();
    }
    keepLiveTracesForSave();
    m_session.references = m_tracesDock->references();
    m_session.meta.modifiedAt = std::chrono::system_clock::now();
    syncMarkersToSession();
    if (auto status = SessionSerializer::save(m_session, m_sessionPath); !status) {
        QMessageBox::warning(
            this, tr("Cannot save session"), QString::fromStdString(status.error().message()));
        return false;
    }
    m_dirty = false;
    updateWindowTitle();
    rememberRecent(m_sessionPath);
    discardRecovery();
    if (named) {
        log(tr("Saved as %1. File ▸ Save as… gives it another name or folder.")
                .arg(QDir::toNativeSeparators(m_sessionPath)));
    }
    // The folder is one the run history reads from now on.
    RunHistoryDialog::rememberFolder(QFileInfo{m_sessionPath}.absolutePath());
    log(tr("Session saved to %1").arg(m_sessionPath));
    return true;
}

bool MainWindow::saveSessionAs()
{
    const auto path = QFileDialog::getSaveFileName(
        this, tr("Save session"), QStringLiteral("session.json"), tr("PeakEmi sessions (*.json)"));
    if (path.isEmpty()) {
        return false;
    }
    m_sessionPath = path;
    return saveSession();
}

void MainWindow::editSessionMetadata()
{
    QDialog dialog{this};
    dialog.setWindowTitle(tr("EUT and operator details"));
    auto* form = new QFormLayout{&dialog};

    auto* eutName = new QLineEdit{QString::fromStdString(m_session.meta.eutName), &dialog};
    auto* eutSerial = new QLineEdit{QString::fromStdString(m_session.meta.eutSerial), &dialog};
    auto* mode = new QLineEdit{QString::fromStdString(m_session.meta.eutOperatingMode), &dialog};
    auto* setup = new QLineEdit{QString::fromStdString(m_session.meta.testSetup), &dialog};
    auto* operatorName =
        new QLineEdit{QString::fromStdString(m_session.meta.operatorName), &dialog};
    auto* company = new QLineEdit{QString::fromStdString(m_session.meta.company), &dialog};
    auto* notes = new QPlainTextEdit{QString::fromStdString(m_session.meta.notes), &dialog};

    form->addRow(tr("Equipment under test"), eutName);
    form->addRow(tr("Serial number"), eutSerial);
    form->addRow(tr("Operating mode"), mode);
    form->addRow(tr("Test setup"), setup);
    form->addRow(tr("Operator"), operatorName);
    form->addRow(tr("Company"), company);
    form->addRow(tr("Notes"), notes);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_session.meta.eutName = eutName->text().toStdString();
    m_session.meta.eutSerial = eutSerial->text().toStdString();
    m_session.meta.eutOperatingMode = mode->text().toStdString();
    m_session.meta.testSetup = setup->text().toStdString();
    m_session.meta.operatorName = operatorName->text().toStdString();
    m_session.meta.company = company->text().toStdString();
    m_session.meta.notes = notes->toPlainText().toStdString();
    m_controller->setSessionMeta(m_session.meta);
    m_dirty = true;
    updateWindowTitle();
}

void MainWindow::exportResultsCsv()
{
    const auto path = QFileDialog::getSaveFileName(
        this, tr("Export results"), QStringLiteral("results.csv"), tr("CSV files (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    m_session.results = m_resultsDock->points();
    if (auto status = reporting::csv::writeResults(m_session, path); !status) {
        QMessageBox::warning(
            this, tr("Export failed"), QString::fromStdString(status.error().message()));
        return;
    }
    log(tr("Results exported to %1").arg(path));
}

void MainWindow::exportResultsJson()
{
    const auto path = QFileDialog::getSaveFileName(
        this, tr("Export results"), QStringLiteral("results.json"), tr("JSON files (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    m_session.results = m_resultsDock->points();
    if (auto status = reporting::json_export::writeResults(m_session, path); !status) {
        QMessageBox::warning(
            this, tr("Export failed"), QString::fromStdString(status.error().message()));
        return;
    }
    log(tr("Results exported to %1").arg(path));
}

void MainWindow::editReportTemplate()
{
    ReportTemplateDialog dialog{m_reportTemplate, this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_reportTemplate = dialog.reportTemplate();
    if (dialog.saveAsDefault()) {
        if (auto status = reporting::report_template::saveDefault(m_reportTemplate); !status) {
            QMessageBox::warning(this,
                                 tr("Cannot save the template"),
                                 QString::fromStdString(status.error().message()));
            return;
        }
        log(tr("Report template saved as the default."));
    }
}

void MainWindow::exportTraceCsv()
{
    if (m_session.traces.empty()) {
        return;
    }
    const auto path = QFileDialog::getSaveFileName(
        this, tr("Export trace"), QStringLiteral("trace.csv"), tr("CSV files (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    if (auto status = reporting::csv::writeTrace(m_session, m_session.traces.back(), path); !status)
    {
        QMessageBox::warning(
            this, tr("Export failed"), QString::fromStdString(status.error().message()));
        return;
    }
    log(tr("Trace exported to %1").arg(path));
}

void MainWindow::exportPlotImage()
{
    const auto path = QFileDialog::getSaveFileName(this,
                                                   tr("Export plot"),
                                                   QStringLiteral("spectrum.png"),
                                                   tr("PNG image (*.png);;SVG drawing (*.svg)"));
    if (path.isEmpty()) {
        return;
    }

    const QSize size{1920, 1080};
    const bool ok = path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)
                        ? m_plot->exportSvg(path, size)
                        : m_plot->renderToImage(size).save(path);
    if (!ok) {
        QMessageBox::warning(this, tr("Export failed"), tr("Could not write %1").arg(path));
        return;
    }
    log(tr("Plot exported to %1").arg(path));
}

void MainWindow::exportPdfReport()
{
    const auto path = QFileDialog::getSaveFileName(
        this, tr("Generate report"), QStringLiteral("report.pdf"), tr("PDF documents (*.pdf)"));
    if (path.isEmpty()) {
        return;
    }

    if (auto status = writeReport(path); !status) {
        QMessageBox::warning(
            this, tr("Report failed"), QString::fromStdString(status.error().message()));
        return;
    }
    log(tr("Report written to %1").arg(path));
}

Status MainWindow::writeReport(const QString& path)
{
    m_session.results = m_resultsDock->points();

    // The session's own company name wins over the stored template, so a report
    // never claims the wrong organisation just because a default was left over.
    ReportTemplate reportTemplate = m_reportTemplate;
    if (!m_session.meta.company.empty()) {
        reportTemplate.companyName = m_session.meta.company;
    }

    reporting::PdfReportRenderer renderer;
    syncMarkersToSession();
    renderer.setPlotImage(m_plot->renderToImage(QSize{1600, 900}));
    return renderer.render(m_session, reportTemplate, path);
}

QString MainWindow::handleScriptCommand(const QString& command)
{
    const auto space = command.indexOf(QLatin1Char(' '));
    const auto head = (space < 0 ? command : command.left(space)).toUpper();
    const auto argument = space < 0 ? QString{} : command.mid(space + 1).trimmed();
    const auto error = [](const QString& why) { return QStringLiteral("ERR %1").arg(why); };
    const auto status = [&error](const Status& done) {
        return done ? QStringLiteral("OK") : error(QString::fromStdString(done.error().message()));
    };
    const bool running = runInProgress();

    if (head == QLatin1String("*IDN?")) {
        return QStringLiteral("PeakEmi,%1").arg(qs(ProjectVersion));
    }
    if (head == QLatin1String("CONNECTED?")) {
        return m_connected ? QStringLiteral("1") : QStringLiteral("0");
    }
    if (head == QLatin1String("STATE?")) {
        return m_phase == MeasurementEngine::Phase::Paused ? QStringLiteral("PAUSED")
               : running                                   ? QStringLiteral("RUNNING")
                                                           : QStringLiteral("IDLE");
    }
    if (head == QLatin1String("COMPARISON")) {
        if (argument == QLatin1String("VERIFY?")) {
            const auto state = m_comparisonVerificationState == QLatin1String("complete") && running
                                   ? QStringLiteral("running")
                                   : m_comparisonVerificationState;
            const QJsonObject reply{
                {QStringLiteral("state"), state},
                {QStringLiteral("completed_points"), m_comparisonVerificationCompleted},
                {QStringLiteral("target_points"), m_comparisonVerificationTarget},
                {QStringLiteral("detectors"),
                 QJsonArray::fromStringList(m_comparisonVerificationDetectors)},
                {QStringLiteral("error"), m_comparisonVerificationError}};
            return QString::fromUtf8(QJsonDocument{reply}.toJson(QJsonDocument::Compact));
        }
        if (argument == QLatin1String("CHECK")) {
            std::vector<Hertz> frequencies;
            for (const auto& sweep : m_configDock->configuration().phase1Plan())
                frequencies.push_back(sweep.params.span.centre());
            return status(validateComparisonVerification(frequencies, std::nullopt));
        }
        if (argument == QLatin1String("VERIFY"))
            return status(
                startComparisonVerification(m_resultsDock->comparisonFrequencies(), true));
        if (running)
            return error(tr("Stop the current run before loading a comparison."));
        if (!argument.startsWith(QLatin1String("LOAD ")))
            return error(tr("COMPARISON LOAD <directory>, CHECK, VERIFY or VERIFY?"));
        return status(loadDutComparison(argument.mid(5).trimmed()));
    }
    if (head == QLatin1String("CAPTURE?")) {
        const bool complete = m_scriptCaptureTarget > 0 && !m_scriptCaptureActive && !running &&
                              m_scriptCaptureError.isEmpty() &&
                              m_scriptCaptureCount == m_scriptCaptureTarget;
        const QString state = !m_scriptCaptureError.isEmpty() ? QStringLiteral("error")
                              : complete                      ? QStringLiteral("complete")
                              : m_scriptCaptureActive         ? QStringLiteral("capturing")
                                                              : QStringLiteral("idle");
        QJsonObject reply{{QStringLiteral("state"), state},
                          {QStringLiteral("completed_sweeps"), m_scriptCaptureCount},
                          {QStringLiteral("target_sweeps"), m_scriptCaptureTarget},
                          {QStringLiteral("error"), m_scriptCaptureError}};
        if (complete && m_scriptCaptureTrace) {
            const auto& trace = *m_scriptCaptureTrace;
            QJsonArray frequencies;
            QJsonArray levels;
            for (int i = 0; i < trace.size(); ++i) {
                frequencies.append(static_cast<double>(trace.axis.frequencyAt(i).value()));
                levels.append(trace.amplitudes[static_cast<std::size_t>(i)]);
            }
            Session captured;
            captured.config = m_scriptCaptureConfig;
            const auto config =
                QJsonDocument::fromJson(
                    QByteArray::fromStdString(SessionSerializer::toJson(captured, false)))
                    .object()
                    .value(QStringLiteral("config"));
            reply.insert(QStringLiteral("config"), config);
            reply.insert(QStringLiteral("frequency_hz"), frequencies);
            reply.insert(QStringLiteral("levels"), levels);
            reply.insert(QStringLiteral("unit"), qs(amplitudeUnitKey(trace.unit)));
            reply.insert(QStringLiteral("instrument"), QString::fromStdString(trace.source.raw));
            reply.insert(QStringLiteral("detector"), qs(detectorKey(trace.detector)));
            reply.insert(QStringLiteral("corrected"), trace.corrected);
            reply.insert(QStringLiteral("acquired_at"),
                         QString::fromStdString(toIso8601(trace.acquiredAt)));
        }
        return QString::fromUtf8(QJsonDocument{reply}.toJson(QJsonDocument::Compact));
    }
    if (head == QLatin1String("CAPTURE")) {
        const bool complete = m_scriptCaptureTarget > 0 && !m_scriptCaptureActive && !running &&
                              m_scriptCaptureError.isEmpty() &&
                              m_scriptCaptureCount == m_scriptCaptureTarget && m_scriptCaptureTrace;
        if (argument.startsWith(QLatin1String("KEEP ")) ||
            argument.startsWith(QLatin1String("CSV ")))
        {
            if (!complete || argument.mid(argument.startsWith(QLatin1String("KEEP ")) ? 5 : 4)
                                 .trimmed()
                                 .isEmpty())
            {
                return error(tr("finish CAPTURE before KEEP <label> or CSV <path>"));
            }
            auto trace = *m_scriptCaptureTrace;
            if (argument.startsWith(QLatin1String("KEEP "))) {
                trace.label = argument.mid(5).trimmed().toStdString();
                m_tracesDock->addReference(std::move(trace), tr("Scripted max-hold capture"));
                return QStringLiteral("OK");
            }
            Session captured = m_session;
            captured.config = m_scriptCaptureConfig;
            return status(reporting::csv::writeTrace(captured, trace, argument.mid(4).trimmed()));
        }
        bool countOk = false;
        const int sweeps = argument.toInt(&countOk);
        if (!countOk || sweeps < 1 || sweeps > 10000 || running || !m_connected) {
            return error(tr("CAPTURE <1..10000 complete sweeps>, connected and idle"));
        }
        const auto config = m_configDock->configuration();
        if (auto valid = config.validate(); !valid) {
            return status(valid);
        }
        m_scriptCaptureTarget = sweeps;
        m_scriptCaptureCount = 0;
        m_scriptCaptureTrace.reset();
        m_scriptCaptureError.clear();
        m_scriptCaptureConfig = config;
        m_scriptCaptureFollowZoom = m_followZoomAction->isChecked();
        m_followZoomAction->setChecked(false);
        m_maxHoldAction->setChecked(true);
        m_scriptCaptureActive = true;
        m_liveAction->setChecked(true);
        return QStringLiteral("OK");
    }
    if (head == QLatin1String("RUN")) {
        if (!m_connected) {
            return error(tr("no analyzer is connected"));
        }
        if (running) {
            return error(tr("a run is in progress"));
        }
        const auto config = m_configDock->configuration();
        if (config.limits.empty()) {
            return error(tr("choose a limit first, with LIMIT"));
        }
        if (auto valid = config.validate(); !valid) {
            return status(valid);
        }
        startRun();
        return QStringLiteral("OK");
    }
    if (head == QLatin1String("ABORT")) {
        stopPlan(tr("stopped by a script"));
        m_controller->abort();
        return QStringLiteral("OK");
    }
    if (head == QLatin1String("SPAN?")) {
        const auto span = m_configDock->configuration().span;
        return QStringLiteral("%1,%2").arg(span.start.value()).arg(span.stop.value());
    }
    if (head == QLatin1String("SPAN")) {
        const auto parts = argument.split(QLatin1Char(','));
        bool startOk = false;
        bool stopOk = false;
        const auto start = parts.value(0).trimmed().toLongLong(&startOk);
        const auto stop = parts.value(1).trimmed().toLongLong(&stopOk);
        if (parts.size() != 2 || !startOk || !stopOk || stop <= start || running) {
            return error(tr("SPAN <start Hz>,<stop Hz>, with no run in progress"));
        }
        auto config = m_configDock->configuration();
        config.span = FrequencyRange{Hertz{start}, Hertz{stop}};
        m_configDock->setConfiguration(config);
        m_session.config = m_configDock->configuration();
        m_controller->setConfiguration(m_session.config);
        fitView();
        return QStringLiteral("OK");
    }
    if (head == QLatin1String("LIMITS?")) {
        QStringList names;
        for (const auto& name : builtInLimitLineNames()) {
            names << qs(name);
        }
        return names.join(QLatin1Char(';'));
    }
    if (head == QLatin1String("LIMIT?")) {
        QStringList names;
        for (const auto& limit : m_configDock->configuration().limits) {
            names << qs(limit.name);
        }
        return names.join(QLatin1Char(';'));
    }
    if (head == QLatin1String("LIMIT")) {
        // One name, or several separated by ';': a quasi-peak and an average.
        std::vector<LimitLine> limits;
        for (const auto& name : argument.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const auto limit = builtInLimitLine(name.trimmed().toStdString());
            if (!limit) {
                return error(tr("no built-in limit line is called '%1'").arg(name.trimmed()));
            }
            limits.push_back(*limit);
        }
        if (limits.empty() || running) {
            return error(tr("LIMIT <name>[;<name>], with no run in progress"));
        }
        chooseLimits(std::move(limits));
        return QStringLiteral("OK");
    }
    if (head == QLatin1String("POSITION")) {
        setPosition(argument);
        return QStringLiteral("OK");
    }
    const auto results = m_resultsDock->points();
    if (head == QLatin1String("VERDICT?")) {
        if (results.empty()) {
            return QStringLiteral("NONE");
        }
        Session judged = m_session;
        judged.results = results;
        return qs(verdictKey(judged.overallVerdict())).toUpper();
    }
    if (head == QLatin1String("WORST?")) {
        const MeasurementPoint* worst = nullptr;
        for (const auto& point : results) {
            if (std::isfinite(point.marginDb) &&
                (worst == nullptr || point.marginDb < worst->marginDb))
            {
                worst = &point;
            }
        }
        return worst == nullptr ? QStringLiteral("NONE")
                                : QStringLiteral("%1,%2")
                                      .arg(worst->marginDb, 0, 'f', 2)
                                      .arg(worst->frequency.value());
    }
    if (head == QLatin1String("RESULTS?")) {
        QJsonArray points;
        for (const auto& point : results) {
            points.append(QJsonObject{
                {QStringLiteral("frequency_hz"), static_cast<double>(point.frequency.value())},
                {QStringLiteral("level"), point.correctedAmplitude},
                {QStringLiteral("unit"), qs(amplitudeUnitKey(point.unit))},
                {QStringLiteral("limit"), point.limitValue},
                {QStringLiteral("margin_db"), point.marginDb},
                {QStringLiteral("detector"), qs(detectorKey(point.detector))},
                {QStringLiteral("verdict"), qs(verdictKey(point.verdict))},
                {QStringLiteral("ambient"), point.ambient},
                {QStringLiteral("position"), qs(point.position)}});
        }
        return QString::fromUtf8(QJsonDocument{points}.toJson(QJsonDocument::Compact));
    }
    if (head == QLatin1String("SAVE")) {
        if (argument.isEmpty() || running) {
            return error(tr("SAVE <path>, with no run in progress"));
        }
        m_sessionPath = argument;
        return saveSession() ? QStringLiteral("OK") : error(tr("the session could not be saved"));
    }
    if (head == QLatin1String("REPORT")) {
        if (argument.isEmpty() || running) {
            return error(tr("REPORT <path.pdf>, with no run in progress"));
        }
        return status(writeReport(argument));
    }
    if (head == QLatin1String("EXCEL")) {
        if (argument.isEmpty()) {
            return error(tr("EXCEL <path.xlsx>"));
        }
        m_session.results = results;
        return status(reporting::xlsx::write(m_session, argument));
    }
    return error(tr("unknown command '%1'").arg(head));
}

bool MainWindow::confirmDiscardChanges()
{
    if (!m_dirty) {
        return true;
    }
    const auto answer =
        QMessageBox::question(this,
                              tr("Unsaved measurements"),
                              tr("The current session has unsaved changes. Save it first?"),
                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel) {
        return false;
    }
    if (answer == QMessageBox::Save) {
        return saveSession();
    }
    return true;
}

void MainWindow::showPluginManager()
{
    PluginManagerDialog dialog{m_plugins, this};
    dialog.exec();

    // The dock lists the drivers the registry knows, which the dialog may have
    // just changed.
    m_instrumentDock->refreshDrivers();
}

void MainWindow::showAboutDialog()
{
    AboutDialog dialog{this};
    dialog.exec();
}

void MainWindow::showAnalyzerSettings()
{
    m_settingsTabs->setCurrentWidget(m_analyzerSettings);
    m_settingsDialog->show();
    m_settingsDialog->raise();
    m_settingsDialog->activateWindow();
}

void MainWindow::refreshAnalyzerPanel()
{
    m_analyzerPanel->setConfiguration(m_configDock->configuration());
}

void MainWindow::applyAnalyzerPanel()
{
    const auto before = m_configDock->configuration();
    const auto config = m_analyzerPanel->applyTo(before);
    if (auto status = config.validate(); !status) {
        log(tr("Not taken: %1").arg(QString::fromStdString(status.error().message())));
        refreshAnalyzerPanel();
        return;
    }
    m_configDock->setConfiguration(config);
    // Set by hand, so said as the run settings say a change of their own.
    emit m_configDock->configurationChanged();
    if (!m_live) {
        return;
    }
    m_controller->setLiveSettings(liveSettings(config));
    if (config.span != before.span) {
        // A new span is a new whole span to follow the zoom within.
        m_liveFullSpan = config.span;
        m_liveSpan = config.span;
        m_liveZoomedByUser = false;
        m_plot->setFrequencyRange(config.span);
        showLiveSpan(false);
    }
    log(tr("Live: the analyzer takes the new settings from the next sweep."));
}

bool MainWindow::analyzerFreeFor(const QString& what)
{
    if (!m_connected) {
        QMessageBox box{QMessageBox::Information,
                        what,
                        tr("%1 needs the analyzer, and none is connected.\n\nConnect it with the "
                           "instrument button in the top bar.")
                            .arg(what),
                        QMessageBox::Cancel,
                        this};
        box.setObjectName(QStringLiteral("analyzerNotFree"));
        auto* connectButton = box.addButton(tr("Connect"), QMessageBox::AcceptRole);
        box.setDefaultButton(connectButton);
        box.exec();
        if (box.clickedButton() == connectButton) {
            connectToBench();
        }
        return false;
    }
    if (m_live) {
        QMessageBox box{QMessageBox::Question,
                        what,
                        tr("Live is running, and %1 needs the analyzer to itself.")
                            .arg(what.at(0).toLower() + what.mid(1)),
                        QMessageBox::Cancel,
                        this};
        box.setObjectName(QStringLiteral("analyzerNotFree"));
        auto* stopButton = box.addButton(tr("Stop Live and go on"), QMessageBox::AcceptRole);
        box.setDefaultButton(stopButton);
        box.exec();
        if (box.clickedButton() != stopButton) {
            return false;
        }
        m_liveAction->setChecked(false);
        // Live stops at the end of the sweep it is in.
        constexpr qint64 LongestWaitMs = 60000;
        constexpr int StepMs = 50;
        QElapsedTimer waited;
        waited.start();
        QApplication::setOverrideCursor(Qt::WaitCursor);
        statusBar()->showMessage(tr("Stopping Live…"));
        while (runInProgress() && waited.elapsed() < LongestWaitMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, StepMs);
        }
        QApplication::restoreOverrideCursor();
        statusBar()->clearMessage();
        if (runInProgress()) {
            QMessageBox::warning(this, what, tr("Live did not stop in time. Try again."));
            return false;
        }
        return true;
    }
    if (runInProgress()) {
        QMessageBox box{QMessageBox::Information,
                        what,
                        tr("A run is in progress. %1 can start when it is done, or after Stop "
                           "(Esc).")
                            .arg(what),
                        QMessageBox::Ok,
                        this};
        box.setObjectName(QStringLiteral("analyzerNotFree"));
        box.exec();
        return false;
    }
    return true;
}

bool MainWindow::runInProgress() const
{
    return m_runPending || m_controller->isRunning();
}

void MainWindow::startController()
{
    m_runPending = true;
    m_controller->start();
    updateActionStates();
}

void MainWindow::requestEstimate()
{
    if (runInProgress()) {
        return; // asked again when the settings next change
    }
    auto config = m_configDock->configuration();
    if (!config.validate()) {
        m_estimateLabel->clear();
        return;
    }
    m_controller->estimate(config);
}

void MainWindow::showEstimate(
    qint64 scanMs, qint64 verifyMs, int segments, int peaks, int detectors, bool fromAnalyzer)
{
    const auto duration = [](qint64 milliseconds) {
        const qint64 seconds = (milliseconds + 500) / 1000;
        if (seconds < 60) {
            return tr("%1 s").arg(seconds);
        }
        if (seconds < 3600) {
            return seconds % 60 == 0 || seconds >= 600
                       ? tr("%1 min").arg((seconds + 30) / 60)
                       : tr("%1 min %2 s").arg(seconds / 60).arg(seconds % 60);
        }
        return tr("%1 h %2 min").arg(seconds / 3600).arg((seconds % 3600 + 30) / 60);
    };
    m_estimateLabel->setText(fromAnalyzer ? tr("≈ %1").arg(duration(scanMs + verifyMs))
                                          : tr("≈ %1, roughly").arg(duration(scanMs + verifyMs)));
    m_estimateLabel->setToolTip(
        tr("Scan: %n segment(s), %1\nVerifying: up to %2 peaks × %3 detector(s), %4\n%5",
           nullptr,
           segments)
            .arg(duration(scanMs))
            .arg(peaks)
            .arg(detectors)
            .arg(duration(verifyMs))
            .arg(fromAnalyzer ? tr("Sweep times from the analyzer.")
                              : tr("Sweep times from a rule of thumb: connect the analyzer for "
                                   "its own.")));
}

void MainWindow::feedCatcher(const Trace& sweep)
{
    if (!m_catchAction->isChecked()) {
        return;
    }
    auto caught = m_catcher.feed(sweep, std::chrono::system_clock::now());
    if (!caught) {
        return;
    }
    // The most recent ones: a catch an hour all night is still a short list.
    constexpr std::size_t MaximumCatches = 200;
    if (m_session.catches.size() >= MaximumCatches) {
        m_session.catches.erase(m_session.catches.begin());
    }
    const auto frequency = QLocale{}.toString(toMegahertz(caught->frequency), 'f', 3);
    log(caught->reason == CatchReason::OverLimit
            ? tr("Caught: %1 MHz went %2 dB over the limit, %3 dB above its usual level.")
                  .arg(frequency)
                  .arg(QLocale{}.toString(-caught->marginDb.value_or(0.0), 'f', 1))
                  .arg(QLocale{}.toString(caught->riseDb, 'f', 1))
            : tr("Caught: %1 MHz rose %2 dB above its usual level.")
                  .arg(frequency)
                  .arg(QLocale{}.toString(caught->riseDb, 'f', 1)));
    m_session.catches.push_back(std::move(*caught));
    m_dirty = true;
    QApplication::beep();
    refreshCatchStatus();
}

void MainWindow::refreshCatchStatus()
{
    m_catchStatus->setText(tr("%n caught", nullptr, static_cast<int>(m_session.catches.size())));
    m_catchStatus->setToolTip(tr("Sweeps that caught an emission coming and going: click to "
                                 "list them"));
    m_catchStatus->setVisible(!m_session.catches.empty());
}

void MainWindow::showCatches()
{
    if (m_session.catches.empty()) {
        QMessageBox::information(
            this,
            tr("Caught emissions"),
            tr("Nothing caught yet. Switch on Run ▸ Catch intermittent emissions and start Live: "
               "after a few sweeps to learn the usual level, every sweep in which something "
               "comes and goes is kept here."));
        return;
    }
    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("catchesDialog"));
    dialog.setWindowTitle(tr("Caught emissions"));
    dialog.resize(760, 360);
    auto* layout = new QVBoxLayout{&dialog};
    auto* table = new QTableWidget{static_cast<int>(m_session.catches.size()), 6, &dialog};
    table->setObjectName(QStringLiteral("catchesTable"));
    table->setHorizontalHeaderLabels({tr("Time"),
                                      tr("What"),
                                      tr("Frequency [MHz]"),
                                      tr("Level"),
                                      tr("Margin [dB]"),
                                      tr("Above usual [dB]")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    for (std::size_t i = 0; i < m_session.catches.size(); ++i) {
        const auto& caught = m_session.catches[i];
        const auto row = static_cast<int>(i);
        const auto when = QDateTime::fromSecsSinceEpoch(
            std::chrono::duration_cast<std::chrono::seconds>(caught.at.time_since_epoch()).count());
        table->setItem(row, 0, new QTableWidgetItem{QLocale{}.toString(when, QLocale::LongFormat)});
        table->setItem(row,
                       1,
                       new QTableWidgetItem{caught.reason == CatchReason::OverLimit
                                                ? tr("Over the limit")
                                                : tr("Above the usual")});
        table->setItem(
            row,
            2,
            new QTableWidgetItem{QLocale{}.toString(toMegahertz(caught.frequency), 'f', 3)});
        table->setItem(row, 3, new QTableWidgetItem{QLocale{}.toString(caught.level, 'f', 1)});
        table->setItem(row,
                       4,
                       new QTableWidgetItem{caught.marginDb
                                                ? QLocale{}.toString(*caught.marginDb, 'f', 1)
                                                : QStringLiteral("—")});
        table->setItem(row, 5, new QTableWidgetItem{QLocale{}.toString(caught.riseDb, 'f', 1)});
    }
    table->resizeColumnsToContents();
    layout->addWidget(table, 1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, &dialog};
    auto* show = buttons->addButton(tr("Keep as a reference"), QDialogButtonBox::ActionRole);
    show->setObjectName(QStringLiteral("catchAsReference"));
    show->setToolTip(tr("The caught sweep on the graph, beside the live one"));
    auto* clear = buttons->addButton(tr("Clear all"), QDialogButtonBox::DestructiveRole);
    connect(show, &QPushButton::clicked, &dialog, [this, table] {
        const int row = table->currentRow();
        if (row < 0 || row >= static_cast<int>(m_session.catches.size())) {
            return;
        }
        const auto& caught = m_session.catches[static_cast<std::size_t>(row)];
        m_tracesDock->addReference(
            caught.sweep,
            tr("Caught at %1 MHz").arg(QLocale{}.toString(toMegahertz(caught.frequency), 'f', 3)));
    });
    connect(clear, &QPushButton::clicked, &dialog, [this, &dialog] {
        m_session.catches.clear();
        m_dirty = true;
        refreshCatchStatus();
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void MainWindow::takeSnapshot()
{
    const Trace* shown = nullptr;
    if (m_live && m_liveTrace) {
        shown = m_liveTrace.get();
    } else if (!m_session.traces.empty()) {
        shown = &m_session.traces.back();
    }
    if (shown == nullptr) {
        log(tr("Nothing on the graph to keep yet: start Live (F7) first."));
        return;
    }
    // Taken before asking: Live goes on while the comment is typed.
    LiveSnapshot snapshot;
    snapshot.takenAt =
        std::chrono::time_point_cast<TimePoint::duration>(std::chrono::system_clock::now());
    snapshot.sweep = *shown;
    syncMarkersToSession();
    snapshot.markers = m_session.markers;
    QByteArray png;
    QBuffer buffer{&png};
    if (buffer.open(QIODevice::WriteOnly) &&
        m_plot->renderToImage(QSize{1600, 900}).save(&buffer, "PNG"))
    {
        snapshot.image.resize(static_cast<std::size_t>(png.size()));
        std::memcpy(snapshot.image.data(), png.constData(), snapshot.image.size());
    }

    QInputDialog dialog{this};
    dialog.setObjectName(QStringLiteral("snapshotDialog"));
    dialog.setWindowTitle(tr("Snapshot %1").arg(m_session.snapshots.size() + 1));
    dialog.setLabelText(tr("What is going on? -- the cable moved, a ferrite on, the fan off"));
    dialog.setInputMode(QInputDialog::TextInput);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    snapshot.comment = dialog.textValue().trimmed().toStdString();
    m_session.snapshots.push_back(std::move(snapshot));
    m_dirty = true;
    updateWindowTitle();
    log(tr("Observation %1 kept: %2")
            .arg(m_session.snapshots.size())
            .arg(dialog.textValue().trimmed().isEmpty() ? tr("(no comment)")
                                                        : dialog.textValue().trimmed()));
}

void MainWindow::showSnapshots()
{
    if (m_session.snapshots.empty()) {
        QMessageBox::information(
            this,
            tr("Live observations"),
            tr("None kept yet. In Live, press F9 to keep what the graph shows with a word on what "
               "was going on; the report shows each one with its graph and markers."));
        return;
    }
    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("snapshotsDialog"));
    dialog.setWindowTitle(tr("Live observations"));
    dialog.resize(700, 340);
    auto* layout = new QVBoxLayout{&dialog};
    auto* table = new QTableWidget{0, 3, &dialog};
    table->setObjectName(QStringLiteral("snapshotsTable"));
    table->setHorizontalHeaderLabels({tr("Time"), tr("Comment"), tr("Markers")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    const auto fill = [this, table] {
        const QSignalBlocker blocker{table};
        table->setRowCount(static_cast<int>(m_session.snapshots.size()));
        for (std::size_t i = 0; i < m_session.snapshots.size(); ++i) {
            const auto& snapshot = m_session.snapshots[i];
            const auto row = static_cast<int>(i);
            const auto when =
                QDateTime::fromSecsSinceEpoch(std::chrono::duration_cast<std::chrono::seconds>(
                                                  snapshot.takenAt.time_since_epoch())
                                                  .count());
            auto* time = new QTableWidgetItem{QLocale{}.toString(when, QLocale::ShortFormat)};
            time->setFlags(time->flags() & ~Qt::ItemIsEditable);
            table->setItem(row, 0, time);
            table->setItem(row, 1, new QTableWidgetItem{QString::fromStdString(snapshot.comment)});
            QStringList markers;
            for (const auto& marker : snapshot.markers) {
                markers << QStringLiteral("M%1 %2 MHz")
                               .arg(marker.number)
                               .arg(QLocale{}.toString(toMegahertz(marker.frequency), 'f', 3));
            }
            auto* list = new QTableWidgetItem{markers.join(QStringLiteral(", "))};
            list->setFlags(list->flags() & ~Qt::ItemIsEditable);
            table->setItem(row, 2, list);
        }
    };
    fill();
    // The comment is typed over in the table.
    connect(table, &QTableWidget::itemChanged, &dialog, [this](QTableWidgetItem* item) {
        const auto row = static_cast<std::size_t>(item->row());
        if (item->column() != 1 || row >= m_session.snapshots.size()) {
            return;
        }
        m_session.snapshots[row].comment = item->text().trimmed().toStdString();
        m_dirty = true;
        updateWindowTitle();
    });
    layout->addWidget(table, 1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, &dialog};
    auto* reference = buttons->addButton(tr("Keep as a reference"), QDialogButtonBox::ActionRole);
    reference->setObjectName(QStringLiteral("snapshotAsReference"));
    reference->setToolTip(tr("The sweep of that moment on the graph, beside the live one"));
    auto* remove = buttons->addButton(tr("Remove"), QDialogButtonBox::DestructiveRole);
    remove->setObjectName(QStringLiteral("snapshotRemove"));
    connect(reference, &QPushButton::clicked, &dialog, [this, table] {
        const int row = table->currentRow();
        if (row < 0 || row >= static_cast<int>(m_session.snapshots.size())) {
            return;
        }
        const auto& snapshot = m_session.snapshots[static_cast<std::size_t>(row)];
        m_tracesDock->addReference(snapshot.sweep,
                                   snapshot.comment.empty()
                                       ? tr("Observation %1").arg(row + 1)
                                       : QString::fromStdString(snapshot.comment));
    });
    connect(remove, &QPushButton::clicked, &dialog, [this, table, fill] {
        const int row = table->currentRow();
        if (row < 0 || row >= static_cast<int>(m_session.snapshots.size())) {
            return;
        }
        m_session.snapshots.erase(m_session.snapshots.begin() + row);
        m_dirty = true;
        updateWindowTitle();
        fill();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

QString MainWindow::knownEmissionsPath()
{
    return QDir{setupLibraryDirectory()}.filePath(QStringLiteral("known-emissions.json"));
}

void MainWindow::nameSessionPoints()
{
    if (auto loaded = loadKnownEmissions(knownEmissionsPath())) {
        m_knownEmissions = std::move(*loaded);
    }
    if (m_session.results.empty()) {
        return;
    }
    const auto& config = m_session.config;
    const auto step = config.phase1Points > 1
                          ? Hertz{config.span.width().value() / (config.phase1Points - 1)}
                          : Hertz{0};
    const Hertz tolerance = std::max(Hertz{step.value() * 3 / 2}, config.phase1Rbw);
    const auto before = m_session.results;
    const int named = nameKnownEmissions(m_session.results, m_knownEmissions, tolerance);
    if (m_session.results != before) {
        m_resultsDock->setPoints(m_session.results);
        m_dirty = true;
    }
    if (named > 0) {
        log(tr("%n point(s) are known emissions; the results say which.", nullptr, named));
    }
}

void MainWindow::nameEmission(Hertz frequency)
{
    // A family the clock finder sees this point in is offered as harmonics.
    std::optional<Hertz> fundamental;
    for (const auto& family : harmonicFamilies()) {
        for (const auto& member : family.members) {
            if (member.peak.frequency == frequency) {
                fundamental = family.fundamental;
            }
        }
    }

    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("nameEmissionDialog"));
    dialog.setWindowTitle(tr("Name this emission"));
    auto* form = new QFormLayout{&dialog};
    auto* name = new QLineEdit{&dialog};
    name->setObjectName(QStringLiteral("emissionName"));
    name->setPlaceholderText(tr("USB 480 MHz, DC-DC converter, CPU clock…"));
    auto* single = new QRadioButton{
        tr("This emission, at %1 MHz").arg(QLocale{}.toString(toMegahertz(frequency), 'f', 4)),
        &dialog};
    auto* family = new QRadioButton{&dialog};
    family->setObjectName(QStringLiteral("emissionHarmonics"));
    auto* fundamentalMhz = new QDoubleSpinBox{&dialog};
    fundamentalMhz->setObjectName(QStringLiteral("emissionFundamental"));
    fundamentalMhz->setDecimals(4);
    fundamentalMhz->setRange(0.001, 100000.0);
    fundamentalMhz->setSuffix(QStringLiteral(" MHz"));
    fundamentalMhz->setValue(toMegahertz(fundamental.value_or(frequency)));
    family->setText(fundamental ? tr("Harmonics of a fundamental -- the clock finder sees it as "
                                     "one of a family")
                                : tr("Harmonics of a fundamental"));
    (fundamental ? family : single)->setChecked(true);
    auto* note = new QLineEdit{&dialog};
    note->setPlaceholderText(tr("Where it comes from, what it is"));
    form->addRow(tr("Name"), name);
    form->addRow(single);
    form->addRow(family);
    form->addRow(tr("Fundamental"), fundamentalMhz);
    form->addRow(tr("Note"), note);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (name->text().trimmed().isEmpty()) {
            name->setFocus();
            return;
        }
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    KnownEmission emission;
    emission.name = name->text().trimmed().toStdString();
    emission.note = note->text().trimmed().toStdString();
    emission.harmonics = family->isChecked();
    emission.frequency = emission.harmonics ? megahertz(fundamentalMhz->value()) : frequency;
    if (auto loaded = loadKnownEmissions(knownEmissionsPath())) {
        m_knownEmissions = std::move(*loaded);
    }
    m_knownEmissions.push_back(emission);
    if (auto saved = saveKnownEmissions(knownEmissionsPath(), m_knownEmissions); !saved) {
        QMessageBox::warning(
            this, tr("Name this emission"), QString::fromStdString(saved.error().message()));
        return;
    }
    log(tr("Known from now on: %1.").arg(name->text().trimmed()));
    nameSessionPoints();
}

void MainWindow::showKnownEmissions()
{
    if (auto loaded = loadKnownEmissions(knownEmissionsPath())) {
        m_knownEmissions = std::move(*loaded);
    }
    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("knownEmissionsDialog"));
    dialog.setWindowTitle(tr("Known emissions"));
    dialog.resize(760, 380);
    auto* layout = new QVBoxLayout{&dialog};
    auto* intro = new QLabel{tr("Named once, recognised in every run from then on. Kept in %1, "
                                "beside the set-ups, so a shared set-up folder shares these too.")
                                 .arg(QDir::toNativeSeparators(knownEmissionsPath())),
                             &dialog};
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto* table = new QTableWidget{static_cast<int>(m_knownEmissions.size()), 5, &dialog};
    table->setObjectName(QStringLiteral("knownEmissionsTable"));
    table->setHorizontalHeaderLabels(
        {tr("Name"), tr("Frequency [MHz]"), tr("Harmonics"), tr("Tolerance [kHz]"), tr("Note")});
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    const auto fill = [table](int row, const KnownEmission& emission) {
        table->setItem(row, 0, new QTableWidgetItem{QString::fromStdString(emission.name)});
        table->setItem(
            row, 1, new QTableWidgetItem{QString::number(toMegahertz(emission.frequency), 'f', 6)});
        auto* harmonics = new QTableWidgetItem;
        harmonics->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        harmonics->setCheckState(emission.harmonics ? Qt::Checked : Qt::Unchecked);
        table->setItem(row, 2, harmonics);
        table->setItem(
            row,
            3,
            new QTableWidgetItem{
                emission.tolerance > Hertz{0}
                    ? QString::number(static_cast<double>(emission.tolerance.value()) / 1000.0)
                    : QString{}});
        table->setItem(row, 4, new QTableWidgetItem{QString::fromStdString(emission.note)});
    };
    for (std::size_t i = 0; i < m_knownEmissions.size(); ++i) {
        fill(static_cast<int>(i), m_knownEmissions[i]);
    }
    table->resizeColumnsToContents();
    layout->addWidget(table, 1);

    auto* buttons =
        new QDialogButtonBox{QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog};
    auto* remove = buttons->addButton(tr("Remove"), QDialogButtonBox::ActionRole);
    connect(remove, &QPushButton::clicked, &dialog, [table] {
        if (table->currentRow() >= 0) {
            table->removeRow(table->currentRow());
        }
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    std::vector<KnownEmission> edited;
    for (int row = 0; row < table->rowCount(); ++row) {
        const auto text = [table, row](int column) {
            const auto* item = table->item(row, column);
            return item != nullptr ? item->text().trimmed() : QString{};
        };
        bool ok = false;
        const double megahertzAt = QLocale::c().toDouble(text(1), &ok);
        if (text(0).isEmpty() || !ok || megahertzAt <= 0.0) {
            continue; // a row left half filled in is dropped
        }
        const double kilohertzWide = QLocale::c().toDouble(text(3), &ok);
        const auto* harmonics = table->item(row, 2);
        edited.push_back(KnownEmission{.name = text(0).toStdString(),
                                       .frequency = megahertz(megahertzAt),
                                       .harmonics = harmonics != nullptr &&
                                                    harmonics->checkState() == Qt::Checked,
                                       .tolerance = ok ? kilohertz(kilohertzWide) : Hertz{0},
                                       .note = text(4).toStdString()});
    }
    if (auto saved = saveKnownEmissions(knownEmissionsPath(), edited); !saved) {
        QMessageBox::warning(
            this, tr("Known emissions"), QString::fromStdString(saved.error().message()));
        return;
    }
    m_knownEmissions = std::move(edited);
    nameSessionPoints();
}

void MainWindow::showFixJournal()
{
    FixJournalDialog dialog{m_session.fixes, outcomeOf(m_session.results), this};
    dialog.exec();
    if (dialog.fixes() != m_session.fixes) {
        m_session.fixes = dialog.fixes();
        m_dirty = true;
        updateWindowTitle();
    }
}

void MainWindow::recordFixes()
{
    std::vector<std::string> waiting;
    for (const auto& fix : m_session.fixes) {
        if (fix.awaitingRun()) {
            waiting.push_back(fix.what);
        }
    }
    if (recordFixOutcome(m_session.fixes, m_session.results) == 0) {
        return;
    }
    m_dirty = true;
    const auto& last = m_session.fixes.back();
    const auto gain = last.gainDb();
    QStringList names;
    for (const auto& name : waiting) {
        names.append(QString::fromStdString(name));
    }
    log(gain ? tr("Fix journal: %1 gained %2 dB on the worst margin.")
                   .arg(names.join(QStringLiteral(" + ")))
                   .arg(QLocale{}.toString(*gain, 'f', 1))
             : tr("Fix journal: %1 measured.").arg(names.join(QStringLiteral(" + "))));
}

std::vector<HarmonicFamily> MainWindow::harmonicFamilies() const
{
    // The verified points with their verdicts, and the flagged peaks no point
    // was verified at: within a scan step of each other they are one emission.
    const auto& config = m_session.config;
    const auto step = config.phase1Points > 1
                          ? Hertz{config.span.width().value() / (config.phase1Points - 1)}
                          : Hertz{0};
    const Hertz tolerance = std::max(Hertz{step.value() * 3 / 2}, config.phase1Rbw);
    std::vector<EmissionPeak> peaks;
    peaks.reserve(m_session.results.size() + m_peaks.size());
    const auto known = [&](Hertz frequency) {
        return std::any_of(peaks.begin(), peaks.end(), [&](const EmissionPeak& peak) {
            return std::abs(peak.frequency.value() - frequency.value()) <= tolerance.value();
        });
    };
    for (const auto& point : m_session.results) {
        if (!known(point.frequency)) {
            peaks.push_back(EmissionPeak{.frequency = point.frequency, .verdict = point.verdict});
        }
    }
    for (const auto& peak : m_peaks) {
        if (!known(peak.frequency)) {
            peaks.push_back(EmissionPeak{.frequency = peak.frequency, .verdict = peak.verdict});
        }
    }
    return findHarmonicFamilies(std::move(peaks), HarmonicSearch{.tolerance = tolerance});
}

void MainWindow::reportHarmonicFamilies()
{
    const auto families = harmonicFamilies();
    if (families.empty() || families.front().failingOrMarginal() < 2) {
        return;
    }
    const auto& family = families.front();
    log(tr("%1 of the peaks, %2 of them failing or marginal, are harmonics of %3 MHz: a clock, "
           "switcher or data line there is the first suspect (Tools ▸ Find the culprit clock).")
            .arg(family.members.size())
            .arg(family.failingOrMarginal())
            .arg(QLocale{}.toString(toMegahertz(family.fundamental), 'f', 3)));
}

void MainWindow::showHarmonicFamilies()
{
    if (m_session.results.empty() && m_peaks.empty()) {
        QMessageBox::information(this,
                                 tr("Find the culprit clock"),
                                 tr("Run a scan first: the families are looked for among its "
                                    "peaks and verified points."));
        return;
    }
    const auto families = harmonicFamilies();
    if (families.empty()) {
        QMessageBox::information(
            this,
            tr("Find the culprit clock"),
            tr("None of the peaks make a family: no three or more are harmonics of one "
               "fundamental. They may each have a source of their own, or be the products of "
               "two clocks mixing, which this does not look for."));
        return;
    }

    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("harmonicFamiliesDialog"));
    dialog.setWindowTitle(tr("Find the culprit clock"));
    dialog.resize(640, 320);
    auto* layout = new QVBoxLayout{&dialog};
    auto* intro = new QLabel{tr("Peaks that are harmonics of one fundamental, the most convincing "
                                "first. The fundamental is the frequency to look for on the "
                                "board: a crystal, a clock line, a switching converter."),
                             &dialog};
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* table = new QTableWidget{static_cast<int>(families.size()), 4, &dialog};
    table->setObjectName(QStringLiteral("harmonicFamiliesTable"));
    table->setHorizontalHeaderLabels(
        {tr("Fundamental"), tr("Peaks"), tr("Failing or marginal"), tr("Harmonics")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    for (std::size_t row = 0; row < families.size(); ++row) {
        const auto& family = families[row];
        QStringList numbers;
        for (const auto& member : family.members) {
            numbers.append(QString::number(member.harmonic));
        }
        const auto r = static_cast<int>(row);
        table->setItem(r,
                       0,
                       new QTableWidgetItem{tr("%1 MHz").arg(
                           QLocale{}.toString(toMegahertz(family.fundamental), 'f', 3))});
        table->setItem(
            r,
            1,
            new QTableWidgetItem{
                tr("%1 of %2 harmonics").arg(family.members.size()).arg(family.expected)});
        table->setItem(r, 2, new QTableWidgetItem{QString::number(family.failingOrMarginal())});
        table->setItem(r, 3, new QTableWidgetItem{numbers.join(QStringLiteral(", "))});
    }
    table->resizeColumnsToContents();
    table->selectRow(0);
    layout->addWidget(table, 1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, &dialog};
    auto* mark = buttons->addButton(tr("Mark on the graph"), QDialogButtonBox::ActionRole);
    mark->setObjectName(QStringLiteral("markFamily"));
    auto* clear = buttons->addButton(tr("Clear the marks"), QDialogButtonBox::ResetRole);
    const auto markSelected = [this, table, families] {
        const int row = table->currentRow();
        if (row < 0 || row >= static_cast<int>(families.size())) {
            return;
        }
        const auto fundamental = families[static_cast<std::size_t>(row)].fundamental;
        m_plot->setHarmonics(static_cast<double>(fundamental.value()));
        log(tr("Harmonics of %1 MHz marked on the graph.")
                .arg(QLocale{}.toString(toMegahertz(fundamental), 'f', 3)));
    };
    connect(mark, &QPushButton::clicked, &dialog, markSelected);
    connect(table, &QTableWidget::cellDoubleClicked, &dialog, markSelected);
    connect(clear, &QPushButton::clicked, &dialog, [this] { m_plot->setHarmonics(std::nullopt); });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void MainWindow::checkForUpdatesAtStartup()
{
    if (!m_autoUpdateAction->isChecked()) {
        return;
    }
    // Every start: one small request, and a newer version is seen the first
    // time PeakEmi is opened after it is out.
    if (const auto url = qEnvironmentVariable("PEAKEMI_UPDATE_URL"); !url.isEmpty()) {
        log(tr("Updates are looked for at %1 (PEAKEMI_UPDATE_URL), not on GitHub.").arg(url));
    }
    // Once the window is up and settled; the bench is more urgent than this.
    QTimer::singleShot(5000, this, [this] { checkForUpdates(true); });
}

void MainWindow::checkForUpdates(bool quietly)
{
    m_quietUpdateCheck = quietly;
    m_updates->check();
}

void MainWindow::offerUpdate(const ReleaseInfo& release)
{
    UpdateDialog dialog{m_updates, release, this};
    if (dialog.exec() != QDialog::Accepted || dialog.installerPath().isEmpty()) {
        return;
    }
    installUpdate(dialog.installerPath());
}

void MainWindow::installUpdate(const QString& installerPath)
{
    if (runInProgress()) {
        QMessageBox::information(this,
                                 tr("Update PeakEmi"),
                                 tr("A measurement is running. Stop it, then check for updates "
                                    "again."));
        return;
    }
    // A copy unpacked from the zip is not the one the installer updates.
    const QDir here{QCoreApplication::applicationDirPath()};
    if (!here.exists(QStringLiteral("unins000.exe"))) {
        const auto answer = QMessageBox::question(
            this,
            tr("Update PeakEmi"),
            tr("This PeakEmi was not put here by the installer: it was unpacked from the zip, "
               "or built. The installer puts the new version in your own programs folder, "
               "with a Start-menu entry, and starts it; this copy in %1 stays as it is and "
               "can be deleted.\n\nInstall?")
                .arg(QDir::toNativeSeparators(here.absolutePath())));
        if (answer != QMessageBox::Yes) {
            return;
        }
    }
    if (!confirmDiscardChanges() || !m_campaignDock->confirmDiscard()) {
        return;
    }
    // Silent: the installer shows its progress, closes this PeakEmi if it is
    // still open, and starts the new one (/update=1, packaging/windows/peakemi.iss).
    const QStringList arguments{QStringLiteral("/SILENT"),
                                QStringLiteral("/SUPPRESSMSGBOXES"),
                                QStringLiteral("/NORESTART"),
                                QStringLiteral("/CLOSEAPPLICATIONS"),
                                QStringLiteral("/update=1")};
    if (!QProcess::startDetached(installerPath, arguments)) {
        QMessageBox::warning(this,
                             tr("Update PeakEmi"),
                             tr("The installer could not be started. It is in %1; run it "
                                "from there.")
                                 .arg(QDir::toNativeSeparators(installerPath)));
        return;
    }
    log(tr("Installing the update; PeakEmi starts again when it is done."));
    m_closingForUpdate = true;
    close();
    QCoreApplication::quit();
}

namespace {
/// The local files among what is being dragged with @p suffix, e.g. "json".
enum class DroppedJson : std::uint8_t
{
    Session,
    Setup,
    Limit
};

/// What a dropped JSON file is, by what it says it is: set-ups and sessions
/// name their schema, a limit line is a list of points.
[[nodiscard]] DroppedJson droppedJsonKind(const QString& path)
{
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly)) {
        return DroppedJson::Session;
    }
    const auto object = QJsonDocument::fromJson(file.readAll()).object();
    const auto schema = object.value(QStringLiteral("schema")).toString();
    if (schema == QLatin1String("peakemi.setup")) {
        return DroppedJson::Setup;
    }
    if (schema.isEmpty() && object.value(QStringLiteral("points")).isArray()) {
        return DroppedJson::Limit;
    }
    return DroppedJson::Session;
}

/// A limit line CSV says so in its header comments (its name or standard)
/// or its interpolation column; a trace CSV names its trace instead.
[[nodiscard]] bool isLimitCsv(const QString& path)
{
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    // A trace export carries its unit too, but names its trace.
    for (int line = 0; line < 40 && !file.atEnd(); ++line) {
        const auto text = QString::fromUtf8(file.readLine()).trimmed().toLower();
        if (text.startsWith(QLatin1String("# trace:")) ||
            text.startsWith(QLatin1String("# peakemi measurement export")))
        {
            return false;
        }
        if (text.startsWith(QLatin1String("# name:")) ||
            text.startsWith(QLatin1String("# standard:")) ||
            text.contains(QLatin1String("interpolation")))
        {
            return true;
        }
    }
    return false;
}

QStringList droppedFiles(const QMimeData* mime, QLatin1String suffix)
{
    QStringList paths;
    if (mime == nullptr || !mime->hasUrls()) {
        return paths;
    }
    for (const auto& url : mime->urls()) {
        if (url.isLocalFile() &&
            QFileInfo{url.toLocalFile()}.suffix().compare(suffix, Qt::CaseInsensitive) == 0)
        {
            paths << url.toLocalFile();
        }
    }
    return paths;
}
} // namespace

void MainWindow::openDroppedLimit(const QString& path)
{
    auto limit = limit_io::load(path);
    if (!limit) {
        QMessageBox::warning(
            this,
            tr("Limit line"),
            tr("%1 could not be read as a limit line:\n%2")
                .arg(QFileInfo{path}.fileName(), QString::fromStdString(limit.error().message())));
        return;
    }
    if (limit->name.empty()) {
        limit->name = QFileInfo{path}.completeBaseName().toStdString();
    }
    const auto name = QString::fromStdString(limit->name);
    m_configDock->addLimitLine(std::move(*limit));
    log(tr("Limit line '%1' added and ticked.").arg(name));
}

void MainWindow::openDroppedSetup(const QString& path)
{
    auto setup = TestSetupSerializer::load(path);
    if (!setup) {
        QMessageBox::warning(
            this,
            tr("Test set-up"),
            tr("%1 could not be read as a test set-up:\n%2")
                .arg(QFileInfo{path}.fileName(), QString::fromStdString(setup.error().message())));
        return;
    }
    // Kept in the library, so the top bar offers it from now on.
    if (auto stored = SetupLibrary{setupLibraryDirectory()}.save(*setup); !stored) {
        QMessageBox::warning(
            this, tr("Test set-up"), QString::fromStdString(stored.error().message()));
        return;
    }
    applySetupToSession(*setup, false);
    log(tr("Set-up '%1' added to the library and chosen.")
            .arg(QString::fromStdString(setup->name)));
}

void MainWindow::rememberRecent(const QString& path)
{
    if (path.isEmpty()) {
        return;
    }
    constexpr qsizetype MaximumRecent = 8;
    const auto absolute = QFileInfo{path}.absoluteFilePath();
    QSettings settings;
    auto recent = settings.value(QStringLiteral("recent/sessions")).toStringList();
    recent.removeAll(absolute);
    recent.prepend(absolute);
    while (recent.size() > MaximumRecent) {
        recent.removeLast();
    }
    settings.setValue(QStringLiteral("recent/sessions"), recent);
}

void MainWindow::fillRecentMenu()
{
    m_recentMenu->clear();
    const auto recent = QSettings{}.value(QStringLiteral("recent/sessions")).toStringList();
    if (recent.isEmpty()) {
        m_recentMenu->addAction(tr("No sessions yet"))->setEnabled(false);
        return;
    }
    int number = 0;
    for (const auto& path : recent) {
        const QFileInfo info{path};
        auto* action = m_recentMenu->addAction(
            tr("&%1  %2").arg(++number).arg(info.fileName()), this, [this, path] {
                if (!QFileInfo::exists(path)) {
                    QMessageBox::information(
                        this,
                        tr("Open recent"),
                        tr("%1 is no longer there: it was moved or deleted. It is taken off "
                           "the list.")
                            .arg(path));
                    QSettings settings;
                    auto list = settings.value(QStringLiteral("recent/sessions")).toStringList();
                    list.removeAll(path);
                    settings.setValue(QStringLiteral("recent/sessions"), list);
                    return;
                }
                if (runInProgress()) {
                    log(tr("Stop the run before opening another session."));
                    return;
                }
                if (confirmDiscardChanges()) {
                    openSessionFile(path);
                }
            });
        action->setStatusTip(QDir::toNativeSeparators(path));
        action->setToolTip(QDir::toNativeSeparators(path));
    }
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(
        tr("Clear the list"), this, [] { QSettings{}.remove(QStringLiteral("recent/sessions")); });
}

QString MainWindow::recoveryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
           QStringLiteral("/autosave/recovery.peakemi.json");
}

void MainWindow::writeRecovery()
{
    syncMarkersToSession();
    const bool liveWork = m_maxHold && !m_maxHold->isEmpty();
    if (!m_dirty && !liveWork) {
        discardRecovery();
        return;
    }
    Session kept = m_session;
    kept.references = m_tracesDock->references();
    if (liveWork) {
        ReferenceTrace hold;
        hold.trace = *m_maxHold;
        hold.trace.label = tr("Max hold, kept after a crash").toStdString();
        hold.source = tr("Live, not saved").toStdString();
        kept.references.push_back(std::move(hold));
    }
    kept.meta.modifiedAt = std::chrono::system_clock::now();
    const auto path = recoveryPath();
    QDir{}.mkpath(QFileInfo{path}.absolutePath());
    if (auto status = SessionSerializer::save(kept, path); !status) {
        qCWarning(lcCore) << "unsaved work could not be kept aside:"
                          << QString::fromStdString(status.error().message());
        return;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("recovery/path"), m_sessionPath);
    settings.setValue(QStringLiteral("recovery/savedAt"), QDateTime::currentDateTime());
}

void MainWindow::discardRecovery()
{
    QFile::remove(recoveryPath());
    QSettings{}.remove(QStringLiteral("recovery"));
}

void MainWindow::offerRecoveryAtStartup()
{
    const auto path = recoveryPath();
    if (!QFileInfo::exists(path)) {
        return;
    }
    const QSettings settings;
    const auto original = settings.value(QStringLiteral("recovery/path")).toString();
    const auto savedAt = settings.value(QStringLiteral("recovery/savedAt")).toDateTime();
    const auto when = savedAt.isValid() ? QLocale{}.toString(savedAt, QLocale::ShortFormat)
                                        : QFileInfo{path}.lastModified().toString();
    QMessageBox ask{QMessageBox::Question,
                    tr("Restore unsaved work"),
                    tr("PeakEmi did not close normally last time. The work that was not saved "
                       "was kept at %1%2.\n\nRestore it?")
                        .arg(when,
                             original.isEmpty()
                                 ? QString{}
                                 : tr(", from %1").arg(QFileInfo{original}.fileName())),
                    QMessageBox::NoButton,
                    this};
    ask.setObjectName(QStringLiteral("recoveryQuestion"));
    auto* restore = ask.addButton(tr("Restore"), QMessageBox::AcceptRole);
    auto* discard = ask.addButton(tr("Discard"), QMessageBox::DestructiveRole);
    ask.setDefaultButton(restore);
    ask.exec();
    if (ask.clickedButton() == discard) {
        discardRecovery();
        log(tr("The unsaved work from %1 was discarded.").arg(when));
        return;
    }
    if (ask.clickedButton() != restore) {
        return;
    }
    auto session = SessionSerializer::load(path);
    if (!session) {
        QMessageBox::warning(
            this, tr("Restore unsaved work"), QString::fromStdString(session.error().message()));
        return;
    }
    showSessionInWindow(std::move(*session), {});
    // Saved where it came from, once it is saved.
    m_sessionPath = original;
    m_dirty = true;
    updateWindowTitle();
    log(tr("Restored the unsaved work from %1. Save it to keep it.").arg(when));
}

void MainWindow::rememberConnection()
{
    if (!m_connectedTo) {
        return;
    }
    const auto& link = *m_connectedTo;
    const auto kind = transportKindKey(link.kind);
    QSettings settings;
    settings.beginGroup(QStringLiteral("connection/last"));
    settings.setValue(QStringLiteral("kind"),
                      QString::fromUtf8(kind.data(), static_cast<qsizetype>(kind.size())));
    settings.setValue(QStringLiteral("address"), QString::fromStdString(link.address));
    settings.setValue(QStringLiteral("port"), link.port);
    settings.setValue(QStringLiteral("baudRate"), link.baudRate);
    settings.setValue(QStringLiteral("terminator"), QString::fromStdString(link.terminator));
    settings.setValue(QStringLiteral("timeoutMs"),
                      static_cast<qint64>(link.defaultTimeout.count()));
    settings.setValue(QStringLiteral("driver"), m_connectedDriver);
}

void MainWindow::reconnectLastAnalyzer()
{
    if (!m_reconnectAtStartAction->isChecked() || m_connected || runInProgress()) {
        return;
    }
    // A chosen set-up with an analyzer of its own connects that one.
    if (m_session.setup && m_session.setup->instrument) {
        m_autoConnecting = true;
        connectToBench();
        return;
    }
    QSettings settings;
    settings.beginGroup(QStringLiteral("connection/last"));
    const auto kind =
        transportKindFromKey(settings.value(QStringLiteral("kind")).toString().toStdString());
    const auto address = settings.value(QStringLiteral("address")).toString();
    if (!kind || address.isEmpty()) {
        return;
    }
    const TransportDescriptor link{
        .kind = *kind,
        .address = address.toStdString(),
        .port = settings.value(QStringLiteral("port"), 5025).toInt(),
        .baudRate = settings.value(QStringLiteral("baudRate"), 115200).toInt(),
        .terminator = settings.value(QStringLiteral("terminator"), QStringLiteral("\n"))
                          .toString()
                          .toStdString(),
        .defaultTimeout = std::chrono::milliseconds{
            settings.value(QStringLiteral("timeoutMs"), 5000).toLongLong()}};
    const auto driver = settings.value(QStringLiteral("driver")).toString();
    log(tr("Connecting to %1, the analyzer used last time…")
            .arg(QString::fromStdString(link.displayName())));
    m_autoConnecting = true;
    onConnectRequested(link, driver);
}

RunConfiguration MainWindow::liveSettings(RunConfiguration config) const
{
    config.livePreview = m_fastPreviewAction->isChecked();
    return config;
}

void MainWindow::relieveOverload(bool byAttenuation)
{
    auto config = m_configDock->configuration();
    QString said;
    if (byAttenuation) {
        constexpr double MaximumAttenuationDb = 70.0;
        const double now = config.automaticAttenuation ? std::max(config.attenuation.value(), 10.0)
                                                       : config.attenuation.value();
        config.automaticAttenuation = false;
        config.attenuation = Decibel{std::min(now + 10.0, MaximumAttenuationDb)};
        said = tr("Input attenuation now %1 dB, set by hand.")
                   .arg(config.attenuation.value(), 0, 'f', 0);
    } else {
        config.refLevel = Decibel{config.refLevel.value() + 10.0};
        said = tr("Reference level now %1.").arg(config.refLevel.value(), 0, 'f', 1);
    }
    if (auto status = config.validate(); !status) {
        log(tr("Not taken: %1").arg(QString::fromStdString(status.error().message())));
        return;
    }
    m_configDock->setConfiguration(config);
    emit m_configDock->configurationChanged();
    refreshAnalyzerPanel();
    m_overloadBanner->setVisible(false);
    m_plot->setOverloadWarning(false);
    if (m_live) {
        m_controller->setLiveSettings(liveSettings(config));
        said += QLatin1Char(' ') + tr("Live uses it from the next sweep.");
    } else {
        said += QLatin1Char(' ') + tr("The next run uses it.");
    }
    log(said);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (!droppedFiles(event->mimeData(), QLatin1String("json")).isEmpty() ||
        !droppedFiles(event->mimeData(), QLatin1String("csv")).isEmpty())
    {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event)
{
    QStringList sessions;
    QStringList setups;
    QStringList limits;
    for (const auto& path : droppedFiles(event->mimeData(), QLatin1String("json"))) {
        switch (droppedJsonKind(path)) {
            case DroppedJson::Setup:
                setups << path;
                break;
            case DroppedJson::Limit:
                limits << path;
                break;
            case DroppedJson::Session:
                sessions << path;
                break;
        }
    }
    QStringList traces;
    for (const auto& path : droppedFiles(event->mimeData(), QLatin1String("csv"))) {
        (isLimitCsv(path) ? limits : traces) << path;
    }
    if (sessions.isEmpty() && traces.isEmpty() && setups.isEmpty() && limits.isEmpty()) {
        return;
    }
    event->acceptProposedAction();
    if (!setups.isEmpty() && runInProgress()) {
        statusBar()->showMessage(tr("Stop the run before choosing another set-up."), 5000);
        return;
    }
    // Ask after the drop has finished, so the file manager is not left
    // waiting on a question about unsaved changes.
    QTimer::singleShot(0, this, [this, sessions, traces, setups, limits] {
        for (const auto& path : setups) {
            openDroppedSetup(path);
        }
        for (const auto& path : limits) {
            openDroppedLimit(path);
        }
        if (!sessions.isEmpty()) {
            switch (askAboutDroppedSessions(sessions)) {
                case DroppedSessions::Cancel:
                    return;
                case DroppedSessions::Add:
                    addSessionsToView(sessions);
                    break;
                case DroppedSessions::Open:
                    if (!confirmDiscardChanges()) {
                        return;
                    }
                    openSessionFile(sessions.first());
                    // Only one session is open at a time: the others are
                    // drawn over it to compare.
                    addSessionsToView(sessions.mid(1));
                    break;
            }
        }
        // A trace CSV is not a session: it is drawn as a reference, over
        // the session just opened if there was one.
        if (!traces.isEmpty()) {
            m_tracesDock->loadReferenceFiles(traces);
        }
    });
}

MainWindow::DroppedSessions MainWindow::askAboutDroppedSessions(const QStringList& sessions)
{
    // While measuring, the session on screen stays: the dropped ones are
    // drawn over it.
    if (runInProgress()) {
        return DroppedSessions::Add;
    }
    // Nothing on screen to keep: open it.
    const bool somethingShown =
        !m_session.isEmpty() || !m_tracesDock->references().empty() || m_dirty;
    if (!somethingShown) {
        return DroppedSessions::Open;
    }
    QMessageBox box{this};
    box.setObjectName(QStringLiteral("droppedSessionsQuestion"));
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Dropped sessions"));
    box.setText(sessions.size() == 1
                    ? tr("Open %1, or add it to what is on screen?")
                          .arg(QFileInfo{sessions.first()}.fileName())
                    : tr("Open %1, or add the %n dropped sessions to what is on screen?",
                         nullptr,
                         static_cast<int>(sessions.size()))
                          .arg(QFileInfo{sessions.first()}.fileName()));
    box.setInformativeText(
        tr("<b>Add to this view</b> keeps the session on screen and draws each dropped one's "
           "measurement and reference traces over it, as references to compare.<br>"
           "<b>Open</b> puts the dropped session in place of this one -- asking first about "
           "unsaved changes%1.")
            .arg(sessions.size() > 1 ? tr("; the other dropped sessions are added to it")
                                     : QString{}));
    auto* add = box.addButton(tr("Add to this view"), QMessageBox::AcceptRole);
    add->setObjectName(QStringLiteral("droppedSessionsAdd"));
    auto* open = box.addButton(tr("Open"), QMessageBox::DestructiveRole);
    open->setObjectName(QStringLiteral("droppedSessionsOpen"));
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(add);
    box.exec();
    if (box.clickedButton() == add) {
        return DroppedSessions::Add;
    }
    if (box.clickedButton() == open) {
        return DroppedSessions::Open;
    }
    return DroppedSessions::Cancel;
}

void MainWindow::addSessionsToView(const QStringList& paths)
{
    QStringList problems;
    int added = 0;
    for (const auto& path : paths) {
        auto session = SessionSerializer::load(path);
        if (!session) {
            problems << QStringLiteral("%1: %2").arg(
                QFileInfo{path}.fileName(), QString::fromStdString(session.error().message()));
            continue;
        }
        // The measurement is named after its file; its references keep their
        // names, with the file they came with.
        const auto name = QFileInfo{path}.completeBaseName();
        if (!session->traces.empty()) {
            auto measurement = session->traces.back();
            measurement.label = name.toStdString();
            m_tracesDock->addReference(std::move(measurement), path);
            ++added;
        }
        for (auto& reference : session->references) {
            auto trace = std::move(reference.trace);
            trace.label =
                tr("%1 (%2)").arg(QString::fromStdString(trace.label), name).toStdString();
            m_tracesDock->addReference(std::move(trace), path);
            ++added;
        }
    }
    if (!problems.isEmpty()) {
        QMessageBox::warning(this, tr("Dropped sessions"), problems.join(QLatin1Char('\n')));
    }
    if (added > 0) {
        log(tr("Added %n trace(s) from the dropped session(s) as references.", nullptr, added));
        m_tracesDock->raise();
    } else if (problems.isEmpty() && !paths.isEmpty()) {
        log(tr("The dropped session(s) hold no trace to add."));
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (m_closingForUpdate) {
        // Saved or discarded already, before the installer was started.
        saveLayout();
        discardRecovery();
        event->accept();
        return;
    }
    if (runInProgress()) {
        if (QMessageBox::question(
                this,
                tr("Run in progress"),
                tr("A measurement run is still in progress. Abort it and quit?")) !=
            QMessageBox::Yes)
        {
            event->ignore();
            return;
        }
        m_controller->abort();
    }
    if (!confirmDiscardChanges() || !m_campaignDock->confirmDiscard()) {
        event->ignore();
        return;
    }
    saveLayout();
    discardRecovery();
    event->accept();
}

} // namespace peakemi::ui
