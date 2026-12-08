#pragma once

#include <peakemi/core/HarmonicFamilies.h>
#include <peakemi/core/IReportRenderer.h>
#include <peakemi/core/KnownEmissions.h>
#include <peakemi/core/MeasurementEngine.h>
#include <peakemi/core/PeakDetector.h>
#include <peakemi/core/Session.h>
#include <peakemi/python/PluginRegistry.h>
#include <peakemi/ui/UpdateChecker.h>

#include <QElapsedTimer>
#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QStringList>

#include <cstddef>
#include <cstdint>
#include <optional>

class QAction;
class QMenu;
class QPushButton;
class QComboBox;
class QTabWidget;
class QDialog;
class QFrame;
class QLabel;
class QProgressBar;
class QTimer;
class QToolButton;

#include <peakemi/core/TestSetup.h>

namespace peakemi::ui {
class AnalyzerPanel;
class LiveViewServer;
class ProbeTone;
} // namespace peakemi::ui

namespace peakemi::ui {

class ScriptServer;
class WaterfallView;

class CampaignDock;
class InstrumentDock;
class LogDock;
class MarkersDock;
class PainterPlotBackend;
class ResultsDock;
class RunConfigDock;
class RunController;
class TracesDock;

/// Application main window: the Widgets shell of ADR-1.
///
/// It wires the docks to the run controller and owns the current session. It
/// contains no measurement logic — everything it does is translate a user
/// action into a controller command and a controller signal into a view update.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] const Session& session() const { return m_session; }

    /// Loads a session file at start-up, e.g. from the command line.
    void openSessionFile(const QString& path);

    /// At start-up: a quiet look for a newer PeakEmi, at every start unless
    /// switched off in the Help menu. A newer one shows a button in the
    /// status bar; nothing is downloaded until it is asked for.
    void checkForUpdatesAtStartup();
    /// At start-up: connect the analyzer PeakEmi was last connected to,
    /// unless switched off in the Tools menu. A failure is said in the log
    /// and the status bar, not in a dialog.
    void reconnectLastAnalyzer();
    /// At start-up: when PeakEmi did not close normally and left unsaved
    /// work behind, offer to restore it.
    void offerRecoveryAtStartup();
    /// Where unsaved work is kept while PeakEmi runs, for after a crash.
    [[nodiscard]] static QString recoveryPath();
    /// Help > Check for updates: says what it found, and offers a newer one.
    void checkForUpdates(bool quietly = false);

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    /// A session file dropped on the window opens, as File > Open would; a
    /// trace CSV is drawn as a reference.
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void newSession();
    void openSession();
    bool saveSession();
    bool saveSessionAs();
    void editSessionMetadata();

    void exportResultsCsv();
    void exportResultsJson();
    void editReportTemplate();
    void showPluginManager();
    void exportTraceCsv();
    void exportPlotImage();
    void exportPdfReport();
    /// Dwell on @p frequencies with the verification detector, without a scan,
    /// and put the results in place of the ones they re-measure.
    void verifyFrequencies(std::vector<peakemi::Hertz> frequencies);

    void onConnectRequested(const peakemi::TransportDescriptor& descriptor,
                            const QString& driverId);
    void onConnectionChanged(bool connected);
    void onPhaseChanged(peakemi::MeasurementEngine::Phase phase);
    void onTraceAcquired(const peakemi::TracePtr& trace);
    void onPeaksFlagged(std::vector<peakemi::PeakCandidate> peaks);
    void onPointMeasured(const peakemi::MeasurementPoint& point);
    void onProgress(int completed, int total, qint64 estimatedRemainingMs);
    void onRunFailed(const peakemi::Error& error);
    void onRunFinished(const peakemi::Session& session);

    void startRun();
    void togglePause();
    void abortRun();

    void showAboutDialog();

    void onTestSelected(const peakemi::CampaignTest& test);
    void runCampaignTest();
    void runAmbientScan();
    void exportCampaignReport();
    void openSetupLibrary();

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void createDocks();
    void createStatusBar();
    void restoreLayout();
    void saveLayout();

    void updateActionStates();
    void updateWindowTitle();
    void refreshThemeIcons();
    /// Ctrl+K: choose any command by typing, and run it.
    void findCommand();
    /// Why @p action cannot run now, for the command search.
    [[nodiscard]] QString unavailableReason(const QAction* action) const;
    /// The trace mode button says which of the holds is on.
    void showTraceMode();
    void setInstrumentStatus(const QString& text, bool connected);
    void updatePlotSettings();
    void showLimitOverlays();
    void refreshMarkers();
    /// Judge the measurement on screen again against the limits chosen now:
    /// its verified points, its flagged peaks and the verdict on the plot.
    /// Returns whether the limits had changed since the last judgement.
    /// Judge the run against @p limits from now on: their band, detector and
    /// lines on the plot.
    void chooseLimits(std::vector<LimitLine> limits);
    /// Compare the verified points with the session's ambient scan, if any.
    void markAmbientPoints();
    /// Live sweeping, started and stopped by the Live action.
    void toggleLive(bool on);
    /// Clear the held acquisition without changing any kept reference.
    void resetHeldTrace();
    void captureScriptSweep(const Trace& trace);
    /// Live's last sweep and its max hold, while on the graph and not yet
    /// kept, added to the references so a save has everything shown.
    void keepLiveTracesForSave();
    void runDutComparisonTemplate();
    [[nodiscard]] Status loadDutComparison(const QString& directory);
    void showDutComparison(Trace off, Trace on, bool store);
    void measureComparisonPeaks(std::vector<Hertz> frequencies);
    [[nodiscard]] Status startComparisonVerification(std::vector<Hertz> frequencies,
                                                     bool replaceResults = false);
    [[nodiscard]] Status
    validateComparisonVerification(const std::vector<Hertz>& frequencies,
                                   std::optional<AmplitudeUnit> expectedUnit) const;
    /// Redraw held data in the same absolute or difference units as Live.
    void showHeldTrace();
    /// Live follows the zoom: the span on screen, once the zooming has paused,
    /// becomes the span the analyzer sweeps; zoomed out, the whole span again.
    void followZoomInLive();
    void sweepWholeSpanInLive();
    /// The banner over the plot that says which span Live sweeps, if not all.
    void showLiveSpan(bool retuning);
    void onLiveSpanApplied(double startHz, double stopHz, int segments);
    void onLiveSweepProgress(const TracePtr& partial);
    /// The probe tone, if on: the highest level of @p trace in the view.
    void feedProbeTone(const Trace& trace);
    /// What Live draws: the sweep, or its difference to the chosen reference.
    [[nodiscard]] Trace liveShown(const Trace& sweep);
    /// Into or out of showing Live against a reference: the zero line, the
    /// limits and references hidden or back, the amplitude axis.
    void applyLiveDifference();
    /// Tools > Live view on a tablet: the web page on the lab network.
    void toggleLiveView(bool on);
    /// The trace on screen, to the live view if it is on.
    void feedLiveView(const Trace& trace);
    void startProbeTone();
    void runNoiseFloorCheck();
    /// One line from a script: its answer, "OK", or "ERR" and why.
    [[nodiscard]] QString handleScriptCommand(const QString& command);
    /// The report of the session on screen, written to @p path.
    [[nodiscard]] Status writeReport(const QString& path);
    /// The reference source measured and held against the set-up's reference.
    void runBenchCheck();
    void finishBenchCheck(const Trace& measured, bool asReference);
    /// The analyzer's own screen, kept with the session and shown.
    void captureAnalyzerScreen();
    void resetAnalyzer();
    void showAnalyzerScreen(const AnalyzerScreen& screen);
    /// Every test of the campaign in turn, each prepared with a prompt.
    void runWholePlan();
    /// The next test of the plan, or the end of it.
    void runNextPlanTest();
    void stopPlan(const QString& why);
    /// Compare this run with an earlier session's, peak by peak.
    void compareWithSession();
    void showComparison();
    /// The worst case of several sessions, per frequency, as the session shown.
    void worstCaseOfSessions();
    void setPosition(const QString& position);
    /// A session as the one shown: its settings, results, traces and overlays.
    void showSessionInWindow(Session session, const QString& path);
    /// The noise floor against the limits: a line in the log, and a word
    /// when it comes too close.
    void reportNoiseFloor(bool tell);
    bool rejudgeMeasurement();
    /// The chosen span across, the limit lines and the measurement in it up
    /// and down: what a change of limits should show.
    void fitView();
    /// The set-up library, with @p unsaved added for editing when given.
    void showSetupLibrary(const std::optional<TestSetup>& unsaved);
    /// To the selected campaign test, or else to the run configuration.
    void applySetupFromLibrary(const TestSetup& setup);
    /// The bench a plain session is measured on: its run settings and
    /// corrections into the run configuration, a copy into the session, and
    /// with @p connect, its analyzer connected.
    void applySetupToSession(const TestSetup& chosen, bool connect = true);
    /// The set-ups the top bar offers, re-read from the library.
    void refreshBenches(const QString& selectId);
    void chooseBench(int index);
    void refreshLimitChoice();
    void refreshInstrumentButton();
    void connectToBench();
    /// The connection just made, kept for reconnecting at the next start.
    void rememberConnection();
    /// A connect that failed: a dialog, or a line in the log for the one
    /// made at start-up.
    void tellConnectFailed(QWidget* parent, const QString& title, const QString& text);
    /// The overload banner's buttons: 10 dB more reference level, or 10 dB
    /// more input attenuation, from the next sweep.
    void relieveOverload(bool byAttenuation);
    /// @p config as Live sweeps it: with the fast preview when it is on.
    [[nodiscard]] RunConfiguration liveSettings(RunConfiguration config) const;
    /// Unsaved work written aside every minute; removed once saved or closed.
    void writeRecovery();
    void discardRecovery();
    /// The status bar's analyzer badge: what is connected, what it does, and
    /// what a click on it does.
    void refreshBenchBadge();
    void clickBenchBadge();
    /// Over an empty graph: what to do next, with the button for it.
    void refreshEmptyHint();
    /// The markers: kept in the session with what they read, shown in the
    /// Markers tab, and moved by the peak keys.
    void syncMarkersToSession();
    void refreshMarkerTable();
    /// The analyzer's peak keys on the selected marker: 0 peak search, 1 the
    /// next lower peak, 2 the next peak left, 3 the next peak right.
    void markerPeakKey(int step);
    void addMarkerAtNextPeak();
    void markHighestPeaks();
    /// How far @p level at @p frequency is under the strictest limit there.
    [[nodiscard]] std::optional<double> marginAt(Hertz frequency, double level) const;
    /// Run settings changes, one step back at a time (Ctrl+Z).
    void recordSettingsChange();
    void undoSettingsChange();
    /// File > Open recent.
    void rememberRecent(const QString& path);
    /// Where Save puts a session that has no file yet, and the name it gets.
    [[nodiscard]] static QString sessionsFolder();
    [[nodiscard]] QString autoSessionPath() const;
    void chooseSessionsFolder();
    void fillRecentMenu();
    /// A limit line or a set-up dropped on the window.
    void openDroppedLimit(const QString& path);
    void openDroppedSetup(const QString& path);
    /// The connected analyzer, or the run settings, kept in the selected set-up.
    void saveInstrumentToSetup();
    void saveRunSettingsToSetup();
    void storeSetup(const TestSetup& setup);
    void log(const QString& message);
    [[nodiscard]] bool confirmDiscardChanges();
    /// The harmonic families among the session's peaks and verified points.
    [[nodiscard]] std::vector<HarmonicFamily> harmonicFamilies() const;
    /// Tools > Find the culprit clock: the families, one to mark on the graph.
    void showHarmonicFamilies();
    /// After a run: a line in the log when most of what fails is one family.
    void reportHarmonicFamilies();
    /// The front panel's settings into the run, and in Live into the analyzer.
    void applyAnalyzerPanel();
    /// The front panel shows the run's settings as they are now.
    void refreshAnalyzerPanel();
    /// The Settings window on its Analyzer tab.
    void showAnalyzerSettings();
    /// A run is going, or the last one's end has not reached the window yet.
    /// Until it has, a new run must not start: the old run's finished signal,
    /// still on its way, would be taken for the new one's.
    [[nodiscard]] bool runInProgress() const;
    /// Whether the analyzer is free for @p what ("The ambient scan"). When it
    /// is not, says why and offers the way out: connect it, or stop Live and
    /// go on, which this waits for.
    bool analyzerFreeFor(const QString& what);
    /// Start the run set up in the controller, and count it as going from now.
    void startController();
    /// A Live sweep to the intermittent catcher, if it is on.
    void feedCatcher(const Trace& sweep);
    /// Run > Caught emissions: the list, each sweep to show on the graph.
    void showCatches();
    /// Keeps what Live shows now -- the sweep, the markers, the graph -- with
    /// a comment, for the report's Live observations (F9).
    void takeSnapshot();
    void showSnapshots();
    /// What to do with session files dropped on the window: open the first
    /// in place of this one, or draw them over it as references.
    enum class DroppedSessions : std::uint8_t
    {
        Open,
        Add,
        Cancel,
    };
    [[nodiscard]] DroppedSessions askAboutDroppedSessions(const QStringList& sessions);
    void addSessionsToView(const QStringList& paths);
    void refreshCatchStatus();
    /// The estimate of the next run, asked again shortly after the settings
    /// or the analyzer change.
    void requestEstimate();
    void showEstimate(
        qint64 scanMs, qint64 verifyMs, int segments, int peaks, int detectors, bool fromAnalyzer);
    /// The known emissions: where the library file is, and naming the session's
    /// points from it.
    [[nodiscard]] static QString knownEmissionsPath();
    void nameSessionPoints();
    /// Results > Name: a known emission made of the point at @p frequency.
    void nameEmission(Hertz frequency);
    /// Tools > Known emissions: the library, to change or remove entries.
    void showKnownEmissions();
    /// Run > Fix journal.
    void showFixJournal();
    /// After a run: the fixes waiting for one get its outcome, and the log says
    /// what they gained.
    void recordFixes();
    /// What is new, and on Windows the installer fetched, checked and run.
    void offerUpdate(const ReleaseInfo& release);
    /// Save or discard the session, start the installer and close PeakEmi;
    /// the installer starts it again when it is done.
    void installUpdate(const QString& installerPath);
    [[nodiscard]] QString autosavePathFor(const QString& runId) const;

    QComboBox* m_benchSetup{nullptr};
    QComboBox* m_benchLimit{nullptr};
    QToolButton* m_instrumentButton{nullptr};
    /// Max hold, min hold, average or each sweep: one button for the three.
    QToolButton* m_traceModeButton{nullptr};
    QMenu* m_traceModeMenu{nullptr};
    QDialog* m_instrumentDialog{nullptr};
    QDialog* m_settingsDialog{nullptr};
    QAction* m_settingsAction{nullptr};
    QAction* m_bottomStripAction{nullptr};
    std::vector<TestSetup> m_benches;
    std::optional<TransportDescriptor> m_connectedTo;
    QString m_connectedDriver;
    QString m_instrumentName;
    RunController* m_controller{nullptr};
    PainterPlotBackend* m_plot{nullptr};

    InstrumentDock* m_instrumentDock{nullptr};
    RunConfigDock* m_configDock{nullptr};
    ResultsDock* m_resultsDock{nullptr};
    LogDock* m_logDock{nullptr};

    QAction* m_newAction{nullptr};
    QAction* m_openAction{nullptr};
    QAction* m_saveAction{nullptr};
    QAction* m_saveAsAction{nullptr};
    QAction* m_metadataAction{nullptr};
    QAction* m_exportResultsAction{nullptr};
    QAction* m_exportTraceAction{nullptr};
    QAction* m_exportPlotAction{nullptr};
    QAction* m_exportResultsJsonAction{nullptr};
    QAction* m_reportTemplateAction{nullptr};
    QAction* m_reportAction{nullptr};
    QAction* m_quitAction{nullptr};
    QAction* m_startAction{nullptr};
    QAction* m_pauseAction{nullptr};
    QAction* m_abortAction{nullptr};
    QAction* m_disconnectAction{nullptr};
    QAction* m_logFrequencyAction{nullptr};
    QAction* m_autoScaleAction{nullptr};
    QAction* m_pluginManagerAction{nullptr};
    /// Ctrl+K: every command, found by typing.
    QAction* m_findCommandAction{nullptr};
    QAction* m_aboutAction{nullptr};
    UpdateChecker* m_updates{nullptr};
    QAction* m_checkUpdatesAction{nullptr};
    QAction* m_autoUpdateAction{nullptr};
    QToolButton* m_updateButton{nullptr};
    std::optional<ReleaseInfo> m_availableUpdate;
    bool m_quietUpdateCheck{false};
    /// The installer is running: closing asks nothing more.
    bool m_closingForUpdate{false};
    QAction* m_aboutQtAction{nullptr};
    QAction* m_setupsAction{nullptr};
    QAction* m_instrumentsAction{nullptr};
    QAction* m_analyzerSettingsAction{nullptr};

    QToolButton* m_instrumentStatus{nullptr};
    /// The connect in progress is the one made at start-up: it fails quietly.
    bool m_autoConnecting{false};
    QFrame* m_overloadBanner{nullptr};
    QLabel* m_overloadText{nullptr};
    QTimer* m_recoveryTimer{nullptr};
    QMenu* m_recentMenu{nullptr};
    MarkersDock* m_markersDock{nullptr};
    /// The marker the peak keys move: the one selected or placed last.
    int m_activeMarker{1};
    QMap<int, QString> m_markerNotes;
    QFrame* m_emptyHint{nullptr};
    QLabel* m_emptyHintText{nullptr};
    QPushButton* m_emptyHintButton{nullptr};
    QAction* m_undoSettingsAction{nullptr};
    std::vector<RunConfiguration> m_settingsUndo;
    RunConfiguration m_settingsBaseline;
    QElapsedTimer m_lastSettingsChange;
    bool m_undoingSettings{false};
    QAction* m_reconnectAtStartAction{nullptr};
    QLabel* m_cursorStatus{nullptr};
    QLabel* m_phaseStatus{nullptr};
    QProgressBar* m_progress{nullptr};

    CampaignDock* m_campaignDock{nullptr};
    /// What the run in progress was started for, when it is a campaign's.
    enum class CampaignRun : std::uint8_t
    {
        None,
        Test,
        Ambient,
        NoiseFloor,
        BenchReference,
        BenchCheck
    };
    CampaignRun m_campaignRun{CampaignRun::None};
    /// The tests (rows) of a whole-plan run still to come, and how it went.
    std::vector<int> m_planQueue;
    bool m_planActive{false};
    int m_planMeasured{0};
    int m_planSkipped{0};
    int m_planTotal{0};
    QAction* m_liveAction{nullptr};
    QAction* m_snapshotAction{nullptr};
    ScriptServer* m_scriptServer{nullptr};
    QDockWidget* m_waterfallDock{nullptr};
    WaterfallView* m_waterfall{nullptr};
    QAction* m_maxHoldAction{nullptr};
    QAction* m_minHoldAction{nullptr};
    QAction* m_averageAction{nullptr};
    /// Sweeps in the running average so far.
    int m_averaged{0};
    /// A live run in progress, its sweeps so far, and the max-hold of them.
    bool m_live{false};
    int m_liveSweeps{0};
    std::optional<Trace> m_maxHold;
    TracePtr m_liveTrace;
    bool m_liveTraceVisible{true};
    std::optional<AmplitudeUnit> m_comparisonUnit;
    QString m_comparisonVerificationState{QStringLiteral("idle")};
    QString m_comparisonVerificationError;
    QStringList m_comparisonVerificationDetectors;
    int m_comparisonVerificationTarget{0};
    int m_comparisonVerificationCompleted{0};
    bool m_scriptCaptureActive{false};
    bool m_scriptCaptureFollowZoom{false};
    int m_scriptCaptureTarget{0};
    int m_scriptCaptureCount{0};
    std::optional<Trace> m_scriptCaptureTrace;
    RunConfiguration m_scriptCaptureConfig;
    QString m_scriptCaptureError;
    /// The reference Live is shown against, and fitting the view to the first
    /// difference drawn.
    std::optional<Trace> m_differenceReference;
    bool m_differenceFitPending{false};
    bool m_differenceUnitWarned{false};
    QAction* m_followZoomAction{nullptr};
    QAction* m_fastPreviewAction{nullptr};
    QAction* m_probeToneAction{nullptr};
    AnalyzerPanel* m_analyzerPanel{nullptr};
    QWidget* m_analyzerSettings{nullptr};
    QTabWidget* m_settingsTabs{nullptr};
    std::vector<KnownEmission> m_knownEmissions;
    bool m_runPending{false};
    QAction* m_catchAction{nullptr};
    QToolButton* m_catchStatus{nullptr};
    QLabel* m_estimateLabel{nullptr};
    QTimer* m_estimateTimer{nullptr};
    IntermittentCatcher m_catcher;
    LiveViewServer* m_liveView{nullptr};
    QAction* m_liveViewAction{nullptr};
    QLabel* m_liveViewStatus{nullptr};
    /// Null in a build without Qt Multimedia.
    ProbeTone* m_probeTone{nullptr};
    QFrame* m_liveZoomBanner{nullptr};
    QLabel* m_liveZoomText{nullptr};
    QTimer* m_liveZoomTimer{nullptr};
    /// The span Live was started with, and the one asked of the analyzer now.
    FrequencyRange m_liveFullSpan{};
    FrequencyRange m_liveSpan{};
    int m_liveSegments{0};
    /// The user zoomed or panned during this Live: its first sweep keeps the view.
    bool m_liveZoomedByUser{false};
    /// Used instead of the run configuration dock for the next run: the
    /// ambient scan measures the test's configuration without Phase 2.
    std::optional<RunConfiguration> m_runOverride;
    /// The first of m_session.traces that belongs to the run in progress.
    std::size_t m_runFirstTrace{0};
    /// Set while a campaign test's configuration is loaded into the dock, so
    /// loading it is not taken for an edit of it.
    bool m_loadingTest{false};

    std::vector<PeakCandidate> m_peaks;
    Hertz m_selectedFrequency{0};
    python::PluginRegistry m_plugins;
    ReportTemplate m_reportTemplate;
    Session m_session;
    QString m_sessionPath;
    bool m_dirty{false};
    TracesDock* m_tracesDock{nullptr};
    qsizetype m_overlayCount{0};
    /// The limit lines on the plot, so lines of limits no longer chosen go.
    QStringList m_limitSeriesIds;
    /// The limits the measurement on screen was last judged against.
    std::vector<std::string> m_judgedLimits;
    /// The run in progress re-measures chosen peaks rather than scanning.
    bool m_verifyOnly{false};
    Hertz m_verifyTolerance{0};
    bool m_connected{false};
    MeasurementEngine::Phase m_phase{MeasurementEngine::Phase::Idle};
};

} // namespace peakemi::ui
