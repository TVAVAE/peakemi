// Workflows that cross features: what one feature does to what another keeps.

#include "TestSupport.h"

#include <peakemi/core/Campaign.h>
#include <peakemi/core/LimitCatalogue.h>
#include <peakemi/core/MeasurementEngine.h>
#include <peakemi/core/SessionSerializer.h>
#include <peakemi/core/SetupLibrary.h>
#include <peakemi/drivers/SimulatedDriver.h>
#include <peakemi/reporting/CsvExporter.h>
#include <peakemi/reporting/NearFieldRender.h>
#include <peakemi/ui/AnalyzerPanel.h>
#include <peakemi/ui/CalculatorDialog.h>
#include <peakemi/ui/CampaignDock.h>
#include <peakemi/ui/FixJournalDialog.h>
#include <peakemi/ui/InstrumentDock.h>
#include <peakemi/ui/LiveViewServer.h>
#include <peakemi/ui/LogDock.h>
#include <peakemi/ui/MainWindow.h>
#include <peakemi/ui/MarkersDock.h>
#include <peakemi/ui/NearFieldDialog.h>
#include <peakemi/ui/PainterPlotBackend.h>
#include <peakemi/ui/ResultsDock.h>
#include <peakemi/ui/RunConfigDock.h>
#include <peakemi/ui/RunController.h>
#include <peakemi/ui/RunHistoryDialog.h>
#include <peakemi/ui/ScriptServer.h>
#include <peakemi/ui/SessionPlot.h>
#include <peakemi/ui/SetupLibraryDialog.h>
#include <peakemi/ui/Theme.h>
#include <peakemi/ui/TracesDock.h>
#include <peakemi/ui/UpdateChecker.h>
#include <peakemi/ui/WaterfallView.h>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHostAddress>
#include <QImage>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QWheelEvent>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <utility>

using namespace peakemi;

namespace {

/// Serves fixed files over HTTP on 127.0.0.1, one request a connection: enough
/// to stand in for GitHub's release list and downloads.
class FileServer : public QTcpServer
{
public:
    FileServer()
    {
        listen(QHostAddress::LocalHost, 0);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (auto* socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    m_requests[socket].append(socket->readAll());
                    const auto& request = m_requests[socket];
                    if (!request.contains("\r\n\r\n")) {
                        return;
                    }
                    const auto path = request.split(' ').value(1);
                    const auto body = m_files.value(QString::fromUtf8(path));
                    const QByteArray status =
                        m_files.contains(QString::fromUtf8(path)) ? "200 OK" : "404 Not Found";
                    socket->write("HTTP/1.1 " + status +
                                  "\r\nContent-Length: " + QByteArray::number(body.size()) +
                                  "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                    m_requests.remove(socket);
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    void setFile(const QString& path, const QByteArray& body) { m_files.insert(path, body); }

    [[nodiscard]] QString url(const QString& path) const
    {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path);
    }

private:
    QHash<QString, QByteArray> m_files;
    QHash<QTcpSocket*, QByteArray> m_requests;
};

/// Spin the event loop until @p ready holds or @p timeoutMs passes. Not
/// QTRY_VERIFY_WITH_TIMEOUT: its expansion narrows a chrono duration to int,
/// which GCC's -Wconversion rejects.
template<typename Predicate>
[[nodiscard]] bool waitUntil(Predicate ready, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!ready()) {
        if (timer.elapsed() > timeoutMs) {
            return false;
        }
        QTest::qWait(20);
    }
    return true;
}

} // namespace

class WorkflowTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void remeasuredPeaksAreFiledUnderTheirCampaignTest();
    void choosingASetupPreparesTheWholeMeasurement();
    void everyLimitInTheBarIsDrawnOverItsBand();
    void switchingLimitsAfterARunKeepsTheVerdictTrue();
    void quasiPeakAndAverageAreMeasuredInOneRun();
    void sweepSegmentsAreEditedInTheRunSettings();
    void harmonicsAreDrawnAndTheCalculatorOpens();
    void labelsAreDraggedOnTheGraph();
    void anAmbientScanMarksThePointsItExplains();
    void liveModeSweepsWithMaxHoldAndANoiseFloorIsChecked();
    void referencesAreRenamedAndSavedWithTheSession();
    void droppedFilesOpenAsASessionOrAReference();
    void liveFollowsTheZoom();
    void theCulpritClockIsNamed();
    void theFixJournalFollowsTheRuns();
    void aSteadySpectrumIsNotCaught();
    void theRunTimeIsShownBeforeStarting();
    void aNamedEmissionIsKnownFromThenOn();
    void referenceLinesAreKeptWithTheSession();
    void theFrontPanelSetsTheAnalyzer();
    void theLiveViewServesTheSpectrumReadOnly();
    void updateVersionsAndChecksumsAreRead();
    void anUpdateIsDownloadedAndCheckedBeforeUse();
    void theWaterfallStacksSweeps();
    void markerKeysStepFromPeakToPeak();
    void markersArePlacedFromTheTabAndSavedWithTheSession();
    void markersGoOnReferencesWhenThereIsNoMeasurement();
    void aSnapshotKeepsTheGraphWithAComment();
    void theAppearanceIsChosenInTheViewMenu();
    void theWholeTestPlanRunsTestByTest();
    void theAnalyzerScreenIsKeptWithTheSession();
    void theAnalyzerIsResetFromTheBenchMenu();
    void theLastAnalyzerIsConnectedAgainAtStart();
    void aStartUpConnectThatFailsIsOnlyLogged();
    void theOverloadBannerFixesTheSettingsInOneClick();
    void unsavedWorkIsOfferedBackAfterACrash();
    void recentSessionsAndDroppedLimitsAndSetUps();
    void theEmptyGraphSaysWhatToDoNext();
    void settingsChangesAreUndoneOneStepAtATime();
    void aNewSessionIsSavedWithoutAsking();
    void theRunHistoryShowsTheMarginOverTime();
    void aNearFieldMapIsBuiltSpotBySpot();
    void aZoomedTraceStaysOneLine();
    void aDeepZoomDrawsQuickly();
    void liveSurvivesZoomingAndButtons();
    void liveIsShownAgainstAReference();
    void maxHoldReferencesSurviveResetAndDeviceOnSweeps();
    void aScriptRunsAMeasurement();
};

void WorkflowTest::initTestCase()
{
    // Autosaves and settings go to a throwaway location, not the user's.
    QStandardPaths::setTestModeEnabled(true);
    // Without an organization, settings on Windows are not kept at all.
    QCoreApplication::setOrganizationName(QStringLiteral("PeakEmiTests"));
    QCoreApplication::setApplicationName(QStringLiteral("WorkflowTest"));
    QSettings{}.clear();
    registerMetaTypes();
    drivers::registerBuiltInDrivers();
}

void WorkflowTest::remeasuredPeaksAreFiledUnderTheirCampaignTest()
{
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* results = window.findChild<ui::ResultsDock*>();
    auto* campaigns = window.findChild<ui::CampaignDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(instruments != nullptr && config != nullptr && results != nullptr &&
            campaigns != nullptr && start != nullptr);

    // A radiated run against the simulated bench, which fails class B.
    RunConfiguration run;
    run.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    run.phase1Points = 2001;
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    run.verificationDetector = Detector::QuasiPeak;
    run.dwellTime = std::chrono::milliseconds{20};
    run.verificationSpan = Hertz{0};
    config->setConfiguration(run);

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    start->trigger();
    QVERIFY(waitUntil([&] { return start->isEnabled() && !results->points().empty(); }, 60000));

    // File that run under the horizontal radiated test and select it: the
    // results table now shows the test's points.
    auto campaign = campaignFromTemplate("cispr32-b", "workflow");
    QVERIFY(campaign.has_value());
    campaign->tests[2].session = window.session();
    campaigns->setCampaign(std::move(*campaign));
    campaigns->selectTest(2);
    QVERIFY(campaigns->activeTest() != nullptr);
    const auto filed = campaigns->activeTest()->session->results;
    QVERIFY(!filed.empty());
    QCOMPARE(results->points().size(), filed.size());

    // Re-measure the first peak: the test keeps as many points, one of them new.
    const auto& target = filed.front();
    emit results->remeasureRequested({target.frequency});
    const auto refiled = [&] {
        const auto* test = campaigns->activeTest();
        if (test == nullptr || !test->session || test->session->results.size() != filed.size()) {
            return false;
        }
        return std::ranges::any_of(test->session->results, [&](const MeasurementPoint& point) {
            const auto apart = point.frequency > target.frequency
                                   ? point.frequency - target.frequency
                                   : target.frequency - point.frequency;
            return apart <= kilohertz(10) && point.measuredAt > target.measuredAt;
        });
    };
    QVERIFY(waitUntil([&] { return refiled(); }, 30000));
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    QCOMPARE(results->points().size(), filed.size());
}

void WorkflowTest::choosingASetupPreparesTheWholeMeasurement()
{
    // A library with one bench that knows its analyzer and its settings.
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    QSettings{}.setValue(QStringLiteral("setups/directory"), folder.path());
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    auto bench = TestSetup::createFor("Conducted bench", SetupMethod::LisnAc);
    bench.devices.front().correction =
        flatCorrection("LISN", CorrectionKind::LisnFactor, 0.4); // the LISN
    bench.instrument = TransportDescriptor{.kind = TransportKind::Simulated,
                                           .address = "simulated",
                                           .port = 0,
                                           .baudRate = 0,
                                           .terminator = "\n",
                                           .defaultTimeout = std::chrono::milliseconds{1000}};
    RunConfiguration run;
    run.span = FrequencyRange{kilohertz(150), megahertz(30)};
    run.limits = {*builtInLimitLine("CISPR 32 Class B conducted (QP)")};
    run.verificationDetector = Detector::QuasiPeak;
    run.verificationSpan = Hertz{0};
    bench.run = run;
    QVERIFY(SetupLibrary{folder.path()}.save(bench).has_value());
    const auto contents = SetupLibrary{folder.path()}.load();
    QVERIFY2(contents.problems.empty(),
             contents.problems.empty() ? "" : contents.problems.front().c_str());
    QCOMPARE(contents.setups.size(), std::size_t{1});

    QCOMPARE(ui::setupLibraryDirectory(), folder.path());
    ui::MainWindow window;
    auto* benches = window.findChild<QComboBox*>(QStringLiteral("benchSetup"));
    auto* limit = window.findChild<QComboBox*>(QStringLiteral("benchLimit"));
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(benches != nullptr && limit != nullptr && config != nullptr && start != nullptr);
    QCOMPARE(benches->itemText(1), QStringLiteral("Conducted bench"));
    QVERIFY(!start->isEnabled());

    benches->setCurrentIndex(1);
    emit benches->activated(1);

    // Its settings, its corrections, its limit in the bar, its analyzer connected.
    QCOMPARE(config->configuration().span, run.span);
    QCOMPARE(config->configuration().corrections.size(), std::size_t{1}); // the LISN
    QCOMPARE(limit->currentText(), QStringLiteral("CISPR 32 Class B conducted (QP)"));
    QVERIFY(window.session().setup.has_value());
    QCOMPARE(window.session().setup->id, bench.id);
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));

    // A conducted bench offers conducted limits only.
    QVERIFY(limit->count() > 1);
    for (int i = 0; i < limit->count(); ++i) {
        const auto name = limit->itemText(i);
        if (const auto line = builtInLimitLine(name.toStdString())) {
            QVERIFY2(line->kind == EmissionKind::Conducted, qPrintable(name));
        }
    }
    QCOMPARE(limit->findText(QStringLiteral("CISPR 32 Class B radiated 10 m (QP)")), -1);

    // Picking a limit in the bar changes the run's limit.
    const QString other = QStringLiteral("CISPR 32 Class A conducted (QP)");
    const int index = limit->findText(other);
    QVERIFY2(index >= 0, "a second conducted limit");
    limit->setCurrentIndex(index);
    emit limit->activated(index);
    QCOMPARE(config->configuration().limits.size(), std::size_t{1});
    QCOMPARE(config->configuration().limits.front().name, other.toStdString());

    // And on the plot only its line: the one chosen before is gone.
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    QVERIFY(plot != nullptr);
    QStringList limits;
    for (const auto& id : plot->seriesIds()) {
        if (id.startsWith(QStringLiteral("limit:"))) {
            limits << id;
        }
    }
    QCOMPARE(limits, QStringList{QStringLiteral("limit:") + other});

    // None at all is a choice.
    const int none = limit->findText(QStringLiteral("No limit line"));
    QCOMPARE(none, 0);
    limit->setCurrentIndex(none);
    emit limit->activated(none);
    QVERIFY(config->configuration().limits.empty());

    // In Live every standard is offered, and one chosen is drawn over the
    // sweep without moving it.
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    QVERIFY(live != nullptr && live->isEnabled());
    live->setChecked(true);
    QVERIFY(
        waitUntil([&] { return plot->seriesIds().contains(QStringLiteral("trace:live")); }, 30000));
    const auto spanBefore = config->configuration().span;
    const int radiatedInLive =
        limit->findText(QStringLiteral("CISPR 32 Class B radiated 10 m (QP)"));
    QVERIFY(radiatedInLive >= 0);
    limit->setCurrentIndex(radiatedInLive);
    emit limit->activated(radiatedInLive);
    QCOMPARE(config->configuration().limits.size(), std::size_t{1});
    QCOMPARE(config->configuration().span, spanBefore);
    QVERIFY(
        plot->seriesIds().contains(QStringLiteral("limit:CISPR 32 Class B radiated 10 m (QP)")));

    // Out of Live, the list is the set-up's kind again, and says the radiated
    // one is not.
    live->setChecked(false);
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 30000));
    QCOMPARE(limit->findText(QStringLiteral("CISPR 32 Class B radiated 10 m (QP)")), -1);
    QVERIFY(limit->currentText().contains(QStringLiteral("not conducted")));

    // Without a set-up, every limit is offered again.
    benches->setCurrentIndex(0);
    emit benches->activated(0);
    QVERIFY(limit->findText(QStringLiteral("CISPR 32 Class B radiated 10 m (QP)")) >= 0);
}

void WorkflowTest::everyLimitInTheBarIsDrawnOverItsBand()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* limit = window.findChild<QComboBox*>(QStringLiteral("benchLimit"));
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    QVERIFY(limit != nullptr && config != nullptr && plot != nullptr);

    // Conducted and radiated in turn: each choice must move a span that lies
    // outside its band into it, or its line has nothing to draw.
    for (const auto& name : builtInLimitLineNames()) {
        const int index = limit->findText(QString::fromStdString(name));
        QVERIFY2(index >= 0, name.c_str());
        limit->setCurrentIndex(index);
        emit limit->activated(index);

        const auto chosen = config->configuration();
        QCOMPARE(chosen.limits.size(), std::size_t{1});
        const auto band = chosen.limits.front().coverage();
        QVERIFY2(chosen.span.start >= band.start && chosen.span.stop <= band.stop, name.c_str());
        QVERIFY2(!ui::limitSeries(chosen.limits.front(), chosen.span, 0.0).points.isEmpty(),
                 name.c_str());
        QVERIFY(plot->seriesIds().contains(
            QStringLiteral("limit:%1").arg(QString::fromStdString(name))));
        // The whole line in view, top to bottom, whatever was chosen before:
        // a limit of another level in the same band is not drawn off the display.
        const auto line = ui::limitSeries(chosen.limits.front(), chosen.span, 0.0);
        const auto [lowest, highest] =
            std::minmax_element(line.points.begin(),
                                line.points.end(),
                                [](const QPointF& a, const QPointF& b) { return a.y() < b.y(); });
        QVERIFY2(plot->view().top() <= lowest->y() && plot->view().bottom() >= highest->y(),
                 name.c_str());
    }
}

void WorkflowTest::switchingLimitsAfterARunKeepsTheVerdictTrue()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* limit = window.findChild<QComboBox*>(QStringLiteral("benchLimit"));
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* results = window.findChild<ui::ResultsDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(instruments != nullptr && limit != nullptr && config != nullptr && results != nullptr &&
            plot != nullptr && start != nullptr);
    const auto pick = [limit](const char* name) {
        const int index = limit->findText(QString::fromUtf8(name));
        QVERIFY2(index >= 0, name);
        limit->setCurrentIndex(index);
        emit limit->activated(index);
    };

    // A radiated run against the simulated bench.
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    pick("CISPR 32 Class B radiated 10 m (QP)");
    auto run = config->configuration();
    run.dwellTime = std::chrono::milliseconds{20};
    config->setConfiguration(run);
    start->trigger();
    QVERIFY(waitUntil([&] { return !start->isEnabled(); }, 5000));
    QVERIFY(waitUntil([&] { return start->isEnabled() && !results->points().empty(); }, 60000));
    const auto measured = results->points().size();

    // A conducted limit: the radiated points are not under it, so none is
    // judged, and the view is the conducted band only.
    pick("CISPR 32 Class B conducted (QP)");
    QCOMPARE(results->points().size(), measured);
    for (const auto& point : results->points()) {
        QCOMPARE(point.verdict, Verdict::Unknown);
    }
    QVERIFY(plot->view().right() <= 30.0e6 + 1.0);

    // An average limit is verified with the average detector.
    pick("CISPR 32 Class B conducted (AV)");
    QCOMPARE(config->configuration().verificationDetector, Detector::Average);

    // Back to radiated, another class: every point judged against that limit.
    pick("CISPR 32 Class A radiated 10 m (QP)");
    QCOMPARE(config->configuration().verificationDetector, Detector::QuasiPeak);
    QVERIFY(plot->view().left() >= 30.0e6 - 1.0);
    for (const auto& point : results->points()) {
        QCOMPARE(point.limitName, std::string{"CISPR 32 Class A radiated 10 m (QP)"});
        QVERIFY(point.verdict != Verdict::Unknown);
        QVERIFY(std::abs(point.marginDb - (point.limitValue - point.correctedAmplitude)) < 1e-9);
    }
}

void WorkflowTest::quasiPeakAndAverageAreMeasuredInOneRun()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* limit = window.findChild<QComboBox*>(QStringLiteral("benchLimit"));
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* results = window.findChild<ui::ResultsDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(instruments != nullptr && limit != nullptr && config != nullptr && results != nullptr &&
            start != nullptr);

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));

    const int pair = limit->findText(QStringLiteral("CISPR 32 Class B conducted (QP + AV)"));
    QVERIFY(pair >= 0);
    limit->setCurrentIndex(pair);
    emit limit->activated(pair);
    QCOMPARE(config->configuration().limits.size(), std::size_t{2});
    QCOMPARE(limit->currentText(), QStringLiteral("CISPR 32 Class B conducted (QP + AV)"));

    auto run = config->configuration();
    run.dwellTime = std::chrono::milliseconds{20};
    config->setConfiguration(run);
    start->trigger();
    QVERIFY(waitUntil([&] { return !start->isEnabled(); }, 5000));
    QVERIFY(waitUntil([&] { return start->isEnabled() && !results->points().empty(); }, 60000));

    // Every peak twice, each reading judged against its own detector's limit.
    int quasiPeak = 0;
    int average = 0;
    for (const auto& point : results->points()) {
        if (point.detector == Detector::QuasiPeak) {
            ++quasiPeak;
            QCOMPARE(point.limitName, std::string{"CISPR 32 Class B conducted (QP)"});
        } else if (point.detector == Detector::Average) {
            ++average;
            QCOMPARE(point.limitName, std::string{"CISPR 32 Class B conducted (AV)"});
        }
    }
    QVERIFY(quasiPeak > 0);
    QCOMPARE(average, quasiPeak);
}

void WorkflowTest::sweepSegmentsAreEditedInTheRunSettings()
{
    ui::RunConfigDock dock;
    auto* table = dock.findChild<QTableWidget*>(QStringLiteral("sweepSegments"));
    QVERIFY(table != nullptr);

    RunConfiguration config;
    config.span = FrequencyRange{kilohertz(150), megahertz(30)};
    config.sweepSegments = {SweepSegment{.range = FrequencyRange{kilohertz(150), megahertz(5)},
                                         .rbw = kilohertz(9),
                                         .attenuationDb = 10.0,
                                         .detector = Detector::Average},
                            SweepSegment{.range = FrequencyRange{megahertz(5), megahertz(30)},
                                         .preamp = true,
                                         .commandBefore = "OUT1",
                                         .commandAfter = "OUT0"}};
    config.commandDevice = TransportDescriptor{.kind = TransportKind::Serial,
                                               .address = "COM3",
                                               .port = 5025,
                                               .baudRate = 19200,
                                               .terminator = "\r",
                                               .defaultTimeout = config.commandTimeout};
    config.labUncertaintyDb = 4.2;
    dock.setConfiguration(config);
    QCOMPARE(dock.configuration().commandDevice, config.commandDevice);
    QCOMPARE(dock.configuration().labUncertaintyDb, std::optional<double>{4.2});
    QCOMPARE(table->rowCount(), 2);
    QCOMPARE(dock.configuration().sweepSegments, config.sweepSegments);

    // A bandwidth typed into the second band, the attenuation of the first
    // cleared back to the run's own.
    table->item(1, 2)->setText(QStringLiteral("120"));
    table->item(0, 4)->setText(QString{});
    const auto edited = dock.configuration().sweepSegments;
    QCOMPARE(edited.at(1).rbw, kilohertz(120));
    QVERIFY(!edited.at(0).attenuationDb.has_value());
    QCOMPARE(edited.at(0).detector, Detector::Average);
    QVERIFY(edited.at(1).preamp);
    QCOMPARE(edited.at(1).commandBefore, std::string{"OUT1"});

    // A command typed into the first band; then back to the instrument's own
    // connection.
    table->item(0, 7)->setText(QStringLiteral("RELAY:CLOSE 3"));
    QCOMPARE(dock.configuration().sweepSegments.at(0).commandBefore, std::string{"RELAY:CLOSE 3"});
    auto* device = dock.findChild<QComboBox*>(QStringLiteral("commandDevice"));
    QVERIFY(device != nullptr);
    device->setCurrentIndex(0);
    QVERIFY(!dock.configuration().commandDevice.has_value());
}

void WorkflowTest::harmonicsAreDrawnAndTheCalculatorOpens()
{
    ui::PainterPlotBackend plot;
    plot.resize(800, 500);
    ui::PlotSeries trace;
    trace.id = QStringLiteral("trace:live");
    trace.role = ui::PlotRole::Trace;
    for (int i = 0; i <= 1000; ++i) {
        trace.points.append(QPointF{30e6 + i * 0.97e6, 20.0});
    }
    plot.setSeries(trace);
    plot.setFrequencyRange(FrequencyRange{megahertz(30), gigahertz(1.0)});

    // 2f to 10f of 100 MHz fall in the span, each read off the trace.
    plot.setHarmonics(100e6);
    const auto harmonics = plot.harmonics();
    QCOMPARE(harmonics.size(), 9);
    QCOMPARE(harmonics.front().number, 2);
    QCOMPARE(harmonics.back().frequency, 1000e6);
    QVERIFY(std::isfinite(harmonics.front().level));
    QVERIFY(!plot.renderToImage(QSize{800, 500}).isNull());
    plot.setHarmonics(std::nullopt);
    QVERIFY(plot.harmonics().isEmpty());
    // The radio bands over the same span draw too.
    plot.setRadioBandsVisible(true);
    QVERIFY(plot.radioBandsVisible());
    QVERIFY(!plot.renderToImage(QSize{800, 500}).isNull());
    plot.setRadioBandsVisible(false);

    ui::MainWindow window;
    auto* calculator = window.findChild<QAction*>(QStringLiteral("actionCalculator"));
    QVERIFY(calculator != nullptr);
    calculator->trigger();
    auto* dialog = window.findChild<ui::CalculatorDialog*>();
    QVERIFY(dialog != nullptr && dialog->isVisible());
    auto* levels = dialog->findChild<QTableWidget*>(QStringLiteral("calculatorLevels"));
    QVERIFY(levels != nullptr);
    // 0 dBµV is 1 µV: the last row.
    QVERIFY(levels->item(levels->rowCount() - 1, 0)->text().startsWith(QStringLiteral("1 ")));
    calculator->trigger();
    QCOMPARE(window.findChildren<ui::CalculatorDialog*>().size(), 1);
}

void WorkflowTest::labelsAreDraggedOnTheGraph()
{
    ui::PainterPlotBackend plot;
    plot.resize(800, 500);
    plot.setLogarithmicFrequency(false);
    plot.setFrequencyRange(FrequencyRange{megahertz(30), gigahertz(1.0)});
    plot.setAmplitudeRange(0.0, 80.0);
    plot.setLabels(
        {ui::PlotLabel{.position = QPointF{500e6, 40.0}, .text = QStringLiteral("Fan on")}});
    QVERIFY(!plot.renderToImage(QSize{800, 500}).isNull());

    QVector<ui::PlotLabel> changed;
    connect(&plot, &ui::PainterPlotBackend::labelsChanged, &plot, [&changed](const auto& labels) {
        changed = labels;
    });
    // The label is pinned above and to the right of its point: grab it there
    // and drag it 100 pixels to the right.
    const QPoint anchor = plot.pixelFor(500e6, 40.0).toPoint();
    const QPoint grab = anchor + QPoint{20, -14};
    QTest::mousePress(&plot, Qt::LeftButton, Qt::NoModifier, grab);
    QTest::mouseMove(&plot, grab + QPoint{100, 0});
    QTest::mouseRelease(&plot, Qt::LeftButton, Qt::NoModifier, grab + QPoint{100, 0});
    QCOMPARE(changed.size(), 1);
    QCOMPARE(changed.front().text, QStringLiteral("Fan on"));
    QVERIFY(changed.front().position.x() > 500e6 + 50e6);
    QVERIFY(std::abs(changed.front().position.y() - 40.0) < 1.0);
    // The graph itself was not zoomed by the drag.
    QVERIFY(std::abs(plot.view().left() - 30e6) < 1.0);
}

void WorkflowTest::anAmbientScanMarksThePointsItExplains()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* results = window.findChild<ui::ResultsDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* ambient = window.findChild<QAction*>(QStringLiteral("actionAmbientScan"));
    QVERIFY(instruments != nullptr && config != nullptr && results != nullptr && plot != nullptr &&
            start != nullptr && ambient != nullptr);

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled() && ambient->isEnabled(); }, 10000));
    auto run = config->configuration();
    run.dwellTime = std::chrono::milliseconds{20};
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    run.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    config->setConfiguration(run);

    // The ambient scan, answered as the operator would.
    QTimer::singleShot(0, &window, [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            box->button(QMessageBox::Ok)->click();
        }
    });
    ambient->trigger();
    QVERIFY(waitUntil([&] { return !start->isEnabled(); }, 5000));
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 60000));
    QVERIFY(plot->seriesIds().contains(QStringLiteral("ambient")));
    QVERIFY(results->points().empty());

    // The simulator cannot switch the equipment off: what it measures next is
    // all in the ambient, and every point says so.
    start->trigger();
    QVERIFY(waitUntil([&] { return !start->isEnabled(); }, 5000));
    QVERIFY(waitUntil([&] { return start->isEnabled() && !results->points().empty(); }, 60000));
    for (const auto& point : results->points()) {
        QVERIFY(point.ambient);
    }
    QVERIFY(window.session().ambient.has_value());

    // Cleared, the marks go with it.
    window.findChild<QAction*>(QStringLiteral("actionClearAmbient"))->trigger();
    QVERIFY(!plot->seriesIds().contains(QStringLiteral("ambient")));
    for (const auto& point : results->points()) {
        QVERIFY(!point.ambient);
    }
}

void WorkflowTest::referencesAreRenamedAndSavedWithTheSession()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("references.json"));
    QVERIFY(SessionSerializer::save(Session::createNew("test"), path).has_value());

    ui::MainWindow window;
    window.openSessionFile(path);
    auto* traces = window.findChild<ui::TracesDock*>();
    auto* list = window.findChild<QListWidget*>(QStringLiteral("referenceTraces"));
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    QVERIFY(traces != nullptr && list != nullptr && plot != nullptr);
    QVERIFY(!window.windowTitle().contains(QLatin1Char('*')));

    Trace trace;
    trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(130)}, 5);
    trace.amplitudes = {30.0, 41.5, 38.0, 35.0, 33.0};
    trace.label = "Measurement 14:02";
    traces->addReference(trace, QStringLiteral("Kept from the measurement on screen"));
    trace.label = "Measurement 14:10";
    trace.amplitudes = {29.0, 36.0, 37.0, 34.0, 31.0};
    traces->addReference(trace, QStringLiteral("Kept from the measurement on screen"));
    // Every change is the session's at once, and unsaved until saved.
    QCOMPARE(window.session().references.size(), std::size_t{2});
    QVERIFY(window.windowTitle().contains(QLatin1Char('*')));

    // Double-click to rename: the name asked for is the reference's own.
    QTimer::singleShot(0, &window, [] {
        auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog != nullptr);
        QCOMPARE(dialog->textValue(), QStringLiteral("Measurement 14:02"));
        dialog->setTextValue(QStringLiteral("DUT off, ferrite"));
        dialog->accept();
    });
    emit list->itemDoubleClicked(list->item(0));
    QCOMPARE(list->item(0)->text(), QStringLiteral("DUT off, ferrite"));
    // From the right-click menu too, through its Rename entry.
    list->setCurrentRow(1);
    QTimer::singleShot(0, &window, [] {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        QVERIFY(menu != nullptr);
        QAction* rename = nullptr;
        for (auto* action : menu->actions()) {
            if (action->text().startsWith(QStringLiteral("Rename"))) {
                rename = action;
            }
        }
        QVERIFY(rename != nullptr && rename->isEnabled());
        QTimer::singleShot(0, [] {
            auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog != nullptr);
            dialog->setTextValue(QStringLiteral("DUT on, ferrite"));
            dialog->accept();
        });
        menu->setActiveAction(rename);
        rename->trigger();
        menu->close();
    });
    emit list->customContextMenuRequested(list->visualItemRect(list->item(1)).center());
    QVERIFY(waitUntil([&] { return list->item(1)->text() == QStringLiteral("DUT on, ferrite"); },
                      5000));
    // A name cannot be empty.
    QVERIFY(!traces->renameReference(0, QStringLiteral("   ")));
    // The legend uses the new names.
    const auto overlays = traces->overlaySeries();
    QCOMPARE(overlays.size(), 2);
    QCOMPARE(overlays[0].label, QStringLiteral("DUT off, ferrite"));
    // Hidden ones are saved too, as hidden.
    list->item(1)->setCheckState(Qt::Unchecked);

    QVERIFY(QMetaObject::invokeMethod(&window, "saveSession", Qt::DirectConnection));
    QVERIFY(!window.windowTitle().contains(QLatin1Char('*')));

    // Opened again, in another window: every reference is back as it was.
    const auto saved = SessionSerializer::load(path);
    QVERIFY(saved.has_value());
    QCOMPARE(saved->references.size(), std::size_t{2});
    ui::MainWindow reopened;
    reopened.openSessionFile(path);
    auto* restored = reopened.findChild<QListWidget*>(QStringLiteral("referenceTraces"));
    QVERIFY(restored != nullptr);
    QCOMPARE(restored->count(), 2);
    QCOMPARE(restored->item(0)->text(), QStringLiteral("DUT off, ferrite"));
    QCOMPARE(restored->item(1)->text(), QStringLiteral("DUT on, ferrite"));
    QCOMPARE(restored->item(0)->checkState(), Qt::Checked);
    QCOMPARE(restored->item(1)->checkState(), Qt::Unchecked);
    QCOMPARE(reopened.findChild<ui::TracesDock*>()->references()[1].trace.amplitudes,
             trace.amplitudes);
    // Opening a session is not a change.
    QVERIFY(!reopened.windowTitle().contains(QLatin1Char('*')));
    // A new session starts without them.
    QTimer::singleShot(0, &reopened, [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            box->button(QMessageBox::Discard) != nullptr
                ? box->button(QMessageBox::Discard)->click()
                : box->accept();
        }
    });
    QVERIFY(QMetaObject::invokeMethod(&reopened, "newSession", Qt::DirectConnection));
    QCOMPARE(restored->count(), 0);

    // Live's max hold on the graph, never kept by hand, is in the file too.
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    auto* maxHold = window.findChild<QAction*>(QStringLiteral("actionMaxHold"));
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(instruments != nullptr && config != nullptr && live != nullptr && maxHold != nullptr);
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return live->isEnabled(); }, 10000));
    auto run = config->configuration();
    run.span = FrequencyRange{megahertz(100), megahertz(120)};
    config->setConfiguration(run);
    maxHold->setChecked(true);
    live->setChecked(true);
    QVERIFY(waitUntil([&] { return plot->seriesIds().contains(QStringLiteral("trace:maxhold")); },
                      30000));
    live->setChecked(false);
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 30000));
    QVERIFY(QMetaObject::invokeMethod(&window, "saveSession", Qt::DirectConnection));
    const auto withLive = SessionSerializer::load(path);
    QVERIFY(withLive.has_value());
    QVERIFY(withLive->references.size() >= 3);
    const bool heldSaved =
        std::any_of(withLive->references.begin(), withLive->references.end(), [](const auto& r) {
            return r.trace.label.starts_with("Max hold, ");
        });
    QVERIFY(heldSaved);
    // Saving again does not keep it a second time.
    const auto count = withLive->references.size();
    QVERIFY(QMetaObject::invokeMethod(&window, "saveSession", Qt::DirectConnection));
    QCOMPARE(SessionSerializer::load(path)->references.size(), count);
}

namespace {
/// Drag @p paths over @p target and drop them, as a file manager would;
/// whether the drag was accepted.
bool dropFiles(QWidget* target, const QStringList& paths)
{
    QMimeData mime;
    QList<QUrl> urls;
    for (const auto& path : paths) {
        urls << QUrl::fromLocalFile(path);
    }
    mime.setUrls(urls);
    const QPoint centre = target->rect().center();
    QDragEnterEvent enter{centre, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(target, &enter);
    if (!enter.isAccepted()) {
        return false;
    }
    QDropEvent drop{QPointF{centre}, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(target, &drop);
    return drop.isAccepted();
}
} // namespace

void WorkflowTest::droppedFilesOpenAsASessionOrAReference()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Trace trace;
    trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(130)}, 5);
    trace.amplitudes = {30.0, 41.5, 38.0, 35.0, 33.0};
    trace.label = "Shield closed";
    auto session = Session::createNew("test");
    session.references.push_back(ReferenceTrace{.trace = trace, .source = "a test"});
    trace.label = "Measured";
    session.traces.push_back(trace);
    const auto sessionPath = directory.filePath(QStringLiteral("bench.json"));
    QVERIFY(SessionSerializer::save(session, sessionPath).has_value());
    const auto csvPath = directory.filePath(QStringLiteral("before-fix.csv"));
    trace.label = "Before fix";
    QVERIFY(reporting::csv::writeTrace(Session{}, trace, csvPath).has_value());
    const auto textPath = directory.filePath(QStringLiteral("notes.txt"));
    QFile text{textPath};
    QVERIFY(text.open(QIODevice::WriteOnly));
    text.write("not a trace");
    text.close();

    const auto emptyPath = directory.filePath(QStringLiteral("empty.json"));
    QVERIFY(SessionSerializer::save(Session::createNew("test"), emptyPath).has_value());

    ui::MainWindow window;
    // A saved session on screen, so the first drop has nothing to ask about.
    window.openSessionFile(emptyPath);
    auto* traces = window.findChild<ui::TracesDock*>();
    QVERIFY(traces != nullptr);
    // Nothing else is taken.
    QVERIFY(!dropFiles(&window, {textPath}));

    // A session dropped on the window opens, references and all.
    QVERIFY(dropFiles(&window, {sessionPath}));
    QVERIFY(waitUntil([&] { return window.windowTitle().startsWith(QStringLiteral("bench.json")); },
                      5000));
    QCOMPARE(traces->referenceCount(), 1);
    QCOMPARE(traces->references()[0].trace.label, std::string{"Shield closed"});

    // A trace CSV dropped on the window is drawn as a reference, and the
    // session is changed.
    QVERIFY(dropFiles(&window, {csvPath}));
    QVERIFY(waitUntil([&] { return traces->referenceCount() == 2; }, 5000));
    QCOMPARE(traces->references()[1].trace.label, std::string{"Before fix"});
    QVERIFY(window.windowTitle().contains(QLatin1Char('*')));

    // With something on screen, a dropped session asks whether to open it or
    // add it; the boxes are answered in turn.
    const auto answer = [&window](QStringList clicks) {
        auto* timer = new QTimer{&window};
        QObject::connect(timer, &QTimer::timeout, &window, [timer, clicks]() mutable {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (box == nullptr || box->property("answered").toBool()) {
                return;
            }
            box->setProperty("answered", true);
            const auto click = clicks.takeFirst();
            QAbstractButton* button = box->findChild<QAbstractButton*>(click);
            if (button == nullptr) {
                button = click == QStringLiteral("Cancel") ? box->button(QMessageBox::Cancel)
                                                           : box->button(QMessageBox::Discard);
            }
            QVERIFY(button != nullptr);
            button->click();
            if (clicks.isEmpty()) {
                timer->deleteLater();
            }
        });
        timer->start(50);
    };
    // Open, then Cancel at the unsaved changes: they are kept.
    answer({QStringLiteral("droppedSessionsOpen"), QStringLiteral("Cancel")});
    QVERIFY(dropFiles(&window, {sessionPath}));
    QTest::qWait(700);
    QCOMPARE(traces->referenceCount(), 2);
    QVERIFY(window.windowTitle().contains(QLatin1Char('*')));
    // Cancel at the first question changes nothing.
    answer({QStringLiteral("Cancel")});
    QVERIFY(dropFiles(&window, {sessionPath}));
    QTest::qWait(500);
    QCOMPARE(traces->referenceCount(), 2);
    // Open, then Discard, opens it as saved.
    answer({QStringLiteral("droppedSessionsOpen"), QStringLiteral("Discard")});
    QVERIFY(dropFiles(&window, {sessionPath}));
    QVERIFY(waitUntil([&] { return traces->referenceCount() == 1; }, 5000));
    QVERIFY(!window.windowTitle().contains(QLatin1Char('*')));

    // Add to this view keeps the session on screen and draws the dropped
    // one's measurement and references over it.
    auto after = Session::createNew("test");
    trace.label = "Measured";
    after.traces.push_back(trace);
    trace.label = "Ferrite";
    after.references.push_back(ReferenceTrace{.trace = trace, .source = "a test"});
    const auto afterPath = directory.filePath(QStringLiteral("after-fix.json"));
    QVERIFY(SessionSerializer::save(after, afterPath).has_value());
    answer({QStringLiteral("droppedSessionsAdd")});
    QVERIFY(dropFiles(&window, {afterPath}));
    QVERIFY(waitUntil([&] { return traces->referenceCount() == 3; }, 5000));
    QCOMPARE(traces->references()[1].trace.label, std::string{"after-fix"});
    QCOMPARE(traces->references()[2].trace.label, std::string{"Ferrite (after-fix)"});
    QVERIFY(window.windowTitle().startsWith(QStringLiteral("bench.json")));
    QVERIFY(window.windowTitle().contains(QLatin1Char('*')));

    // On the Traces panel, a session is not opened: its trace is a reference.
    QVERIFY(dropFiles(traces, {sessionPath, csvPath}));
    QCOMPARE(traces->referenceCount(), 5);
    QVERIFY(window.windowTitle().startsWith(QStringLiteral("bench.json")));
}

void WorkflowTest::liveModeSweepsWithMaxHoldAndANoiseFloorIsChecked()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    auto* maxHold = window.findChild<QAction*>(QStringLiteral("actionMaxHold"));
    auto* noiseFloor = window.findChild<QAction*>(QStringLiteral("actionNoiseFloor"));
    QVERIFY(instruments != nullptr && config != nullptr && plot != nullptr && start != nullptr &&
            live != nullptr && maxHold != nullptr && noiseFloor != nullptr);

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled() && live->isEnabled(); }, 10000));
    auto run = config->configuration();
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    run.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    run.dwellTime = std::chrono::milliseconds{20};
    config->setConfiguration(run);

    // Live with max-hold: sweeps come until stopped, and nothing is filed.
    maxHold->setChecked(true);
    live->setChecked(true);
    QVERIFY(waitUntil([&] { return !start->isEnabled(); }, 5000));
    QVERIFY(live->isEnabled());
    QVERIFY(waitUntil([&] { return plot->seriesIds().contains(QStringLiteral("trace:maxhold")); },
                      30000));
    // The other holds take its place, one at a time.
    auto* average = window.findChild<QAction*>(QStringLiteral("actionAverage"));
    QVERIFY(average != nullptr);
    average->setChecked(true);
    QVERIFY(!maxHold->isChecked());
    QVERIFY(waitUntil([&] { return plot->seriesIds().contains(QStringLiteral("trace:maxhold")); },
                      30000));
    auto* waterfall = window.findChild<ui::WaterfallView*>();
    QVERIFY(waterfall != nullptr);
    QVERIFY(waterfall->rowCount() >= 1);
    live->setChecked(false);
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 30000));
    QVERIFY(!live->isChecked());
    QVERIFY(window.session().results.empty());
    QVERIFY(window.session().traces.empty());

    // The noise floor scan, the operator answering every question with OK.
    QTimer answer;
    connect(&answer, &QTimer::timeout, &window, [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            box->button(QMessageBox::Ok)->click();
        }
    });
    answer.start(50);
    noiseFloor->trigger();
    QVERIFY(waitUntil([&] { return window.session().noiseFloor.has_value(); }, 60000));
    QVERIFY(plot->seriesIds().contains(QStringLiteral("noisefloor")));
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    answer.stop();
}

void WorkflowTest::liveFollowsTheZoom()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    auto* follow = window.findChild<QAction*>(QStringLiteral("actionFollowZoom"));
    auto* banner = window.findChild<QFrame*>(QStringLiteral("liveZoomBanner"));
    auto* text = window.findChild<QLabel*>(QStringLiteral("liveZoomText"));
    auto* wholeSpan = window.findChild<QToolButton*>(QStringLiteral("liveZoomWholeSpan"));
    QVERIFY(instruments != nullptr && config != nullptr && plot != nullptr && live != nullptr &&
            follow != nullptr && banner != nullptr && text != nullptr && wholeSpan != nullptr);
    follow->setChecked(true);

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return live->isEnabled(); }, 10000));
    auto run = config->configuration();
    run.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    config->setConfiguration(run);

    live->setChecked(true);
    QVERIFY(
        waitUntil([&] { return plot->seriesIds().contains(QStringLiteral("trace:live")); }, 30000));
    QVERIFY(banner->isHidden()); // the whole span: nothing to say

    // Zoomed in to about half the span: Live sweeps only that, and says so.
    // A box drawn with the mouse over the left part of the graph.
    plot->resize(1000, 500);
    plot->zoomTo(QRectF{0.0, 0.0, 400.0, 500.0});
    QVERIFY(plot->view().width() < 0.9 * 970e6);
    const bool narrowed =
        waitUntil([&] { return text->text().contains(QStringLiteral("sweeps only")); }, 30000);
    QVERIFY2(narrowed,
             qPrintable(QStringLiteral("banner '%1', view %2 to %3")
                            .arg(text->text())
                            .arg(plot->view().left())
                            .arg(plot->view().right())));
    QVERIFY(!banner->isHidden());
    QVERIFY(!wholeSpan->isHidden());

    // Back to the whole span from the banner.
    wholeSpan->click();
    QVERIFY(waitUntil([&] { return banner->isHidden(); }, 30000));
    QCOMPARE(plot->view().left(), 30e6);

    live->setChecked(false);
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 30000));
    QVERIFY(banner->isHidden());
}

void WorkflowTest::updateVersionsAndChecksumsAreRead()
{
    using ui::UpdateChecker;
    QVERIFY(UpdateChecker::isNewer(u"0.9.1", u"0.9.0"));
    QVERIFY(UpdateChecker::isNewer(u"v1.0.0", u"0.9.9"));
    QVERIFY(UpdateChecker::isNewer(u"0.10.0", u"0.9.0")); // numbers, not text
    QVERIFY(!UpdateChecker::isNewer(u"0.9.0", u"0.9.0"));
    QVERIFY(!UpdateChecker::isNewer(u"0.8.0", u"0.9.0"));
    QVERIFY(!UpdateChecker::isNewer(u"0.9.0-rc1", u"0.9.0"));

    const auto release = UpdateChecker::parseRelease(R"({
        "tag_name": "v0.9.1",
        "html_url": "https://github.com/TVAVAE/peakemi/releases/tag/v0.9.1",
        "body": "### Added\n- Something",
        "assets": [
            {"name": "PeakEmi-0.9.1-windows-x64.zip", "size": 1,
             "browser_download_url": "https://example.invalid/zip"},
            {"name": "PeakEmi-0.9.1-windows-x64-setup.exe", "size": 4242,
             "browser_download_url": "https://example.invalid/setup"},
            {"name": "SHA256SUMS", "size": 300,
             "browser_download_url": "https://example.invalid/sums"}
        ]})");
    QVERIFY(release.has_value());
    QCOMPARE(release->version, QStringLiteral("0.9.1"));
    QCOMPARE(release->installerName, QStringLiteral("PeakEmi-0.9.1-windows-x64-setup.exe"));
    QCOMPARE(release->installerSize, 4242);
    QCOMPARE(release->checksumsUrl, QUrl{QStringLiteral("https://example.invalid/sums")});
    QVERIFY(!UpdateChecker::parseRelease("not json").has_value());

    const QByteArray hash(64, 'a');
    const QByteArray sums = QByteArray(64, 'b') + "  PeakEmi-0.9.1-windows-x64.zip\n" + hash +
                            " *PeakEmi-0.9.1-windows-x64-setup.exe\n";
    QCOMPARE(
        UpdateChecker::checksumFor(sums, QStringLiteral("PeakEmi-0.9.1-windows-x64-setup.exe")),
        std::optional<QByteArray>{hash});
    QVERIFY(!UpdateChecker::checksumFor(sums, QStringLiteral("other.exe")).has_value());
}

void WorkflowTest::anUpdateIsDownloadedAndCheckedBeforeUse()
{
    FileServer server;
    QVERIFY(server.isListening());
    const QByteArray installer = QByteArray{"pretend installer "}.repeated(5000);
    const QString name = QStringLiteral("PeakEmi-9.9.9-windows-x64-setup.exe");
    const auto setSums = [&](const QByteArray& content) {
        server.setFile(QStringLiteral("/SHA256SUMS"),
                       QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex() +
                           "  " + name.toUtf8() + "\n");
    };
    server.setFile(QStringLiteral("/latest"),
                   QStringLiteral(R"({"tag_name": "v9.9.9", "html_url": "%1", "body": "New",
                       "assets": [{"name": "%2", "size": %3, "browser_download_url": "%4"},
                                  {"name": "SHA256SUMS", "size": 100, "browser_download_url": "%5"}]})")
                       .arg(server.url(QStringLiteral("/page")),
                            name,
                            QString::number(installer.size()),
                            server.url(QStringLiteral("/setup.exe")),
                            server.url(QStringLiteral("/SHA256SUMS")))
                       .toUtf8());
    server.setFile(QStringLiteral("/setup.exe"), installer);
    setSums(installer);

    QTemporaryDir folder;
    ui::UpdateChecker checker{QStringLiteral("0.9.0")};
    checker.setApiUrl(QUrl{server.url(QStringLiteral("/latest"))});
    checker.setDownloadDirectory(folder.path());

    std::optional<ui::ReleaseInfo> found;
    connect(&checker, &ui::UpdateChecker::updateAvailable, this, [&](const ui::ReleaseInfo& r) {
        found = r;
    });
    checker.check();
    QVERIFY(waitUntil([&] { return found.has_value(); }, 10000));
    QCOMPARE(found->version, QStringLiteral("9.9.9"));

    // A download that matches its checksum is kept.
    QString path;
    QString failure;
    connect(&checker, &ui::UpdateChecker::downloaded, this, [&](const QString& p) { path = p; });
    connect(&checker, &ui::UpdateChecker::downloadFailed, this, [&](const QString& reason) {
        failure = reason;
    });
    checker.download(*found);
    QVERIFY(waitUntil([&] { return !path.isEmpty() || !failure.isEmpty(); }, 10000));
    QVERIFY2(failure.isEmpty(), qPrintable(failure));
    QFile file{path};
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), installer);
    file.close();

    // One that does not -- the file was swapped on the way -- is deleted, not run.
    path.clear();
    server.setFile(QStringLiteral("/setup.exe"), installer + "tampered");
    checker.download(*found);
    QVERIFY(waitUntil([&] { return !path.isEmpty() || !failure.isEmpty(); }, 10000));
    QVERIFY(path.isEmpty());
    QVERIFY(failure.contains(QStringLiteral("checksum")));
    QVERIFY(!QFile::exists(QDir{folder.path()}.filePath(name)));

    // A check finds nothing newer than itself.
    ui::UpdateChecker current{QStringLiteral("9.9.9")};
    current.setApiUrl(QUrl{server.url(QStringLiteral("/latest"))});
    QString latest;
    connect(&current, &ui::UpdateChecker::upToDate, this, [&](const QString& v) { latest = v; });
    current.check();
    QVERIFY(waitUntil([&] { return !latest.isEmpty(); }, 10000));
}

void WorkflowTest::theCulpritClockIsNamed()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* results = window.findChild<ui::ResultsDock*>();
    auto* logDock = window.findChild<ui::LogDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* findClock = window.findChild<QAction*>(QStringLiteral("actionFindClock"));
    QVERIFY(instruments != nullptr && config != nullptr && results != nullptr &&
            logDock != nullptr && plot != nullptr && start != nullptr && findClock != nullptr);

    // The simulated bench radiates a 48 MHz clock at its first harmonics,
    // most of them over class B.
    RunConfiguration run;
    run.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    run.phase1Points = 2001;
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    run.verificationDetector = Detector::QuasiPeak;
    run.dwellTime = std::chrono::milliseconds{20};
    run.verificationSpan = Hertz{0};
    config->setConfiguration(run);
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    start->trigger();
    QVERIFY(waitUntil([&] { return start->isEnabled() && !results->points().empty(); }, 60000));

    // Said in the log when the run is done, with the fundamental.
    const auto text = logDock->logText();
    const auto said = text.indexOf(QStringLiteral("are harmonics of "));
    QVERIFY2(said >= 0, qPrintable(text.right(600)));
    const auto fundamentalOf = [](const QString& words) {
        return QLocale{}.toDouble(words.section(QLatin1Char(' '), 0, 0));
    };
    const double logged =
        fundamentalOf(text.mid(said + static_cast<qsizetype>(qstrlen("are harmonics of "))));
    QVERIFY2(std::abs(logged - 48.0) < 0.1, qPrintable(QString::number(logged)));

    // And listed, the first family marked on the graph from the dialog.
    QString first;
    QTimer::singleShot(200, &window, [&] {
        auto* dialog = window.findChild<QDialog*>(QStringLiteral("harmonicFamiliesDialog"));
        if (dialog == nullptr) {
            return;
        }
        if (auto* table = dialog->findChild<QTableWidget*>(QStringLiteral("harmonicFamiliesTable"));
            table != nullptr && table->item(0, 0) != nullptr)
        {
            first = table->item(0, 0)->text();
        }
        if (auto* mark = dialog->findChild<QPushButton*>(QStringLiteral("markFamily"))) {
            mark->click();
        }
        dialog->reject();
    });
    findClock->trigger();
    QVERIFY2(std::abs(fundamentalOf(first) - 48.0) < 0.1, qPrintable(first));
    const auto marked = plot->harmonics();
    QVERIFY(!marked.isEmpty());
    QVERIFY(std::abs(marked.front().frequency - 96e6) < 0.5e6); // the second harmonic
}

void WorkflowTest::theLiveViewServesTheSpectrumReadOnly()
{
    ui::LiveViewServer server;
    const auto refused = server.start(0);
    QVERIFY2(!refused, qPrintable(refused.value_or(QString{})));

    // A long trace with one narrow peak: thinned for the page, the peak kept.
    Trace trace;
    trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), gigahertz(1.0)}, 10001);
    trace.amplitudes.assign(10001, 20.0);
    trace.amplitudes[6789] = 63.5;
    trace.unit = AmplitudeUnit::dBuV_per_m;
    server.setTitle(QStringLiteral("Board <b>rev 2</b>"));
    server.setStatus(QStringLiteral("Live, 3 sweeps"));
    server.setLimits({*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")});
    server.setTrace(trace);

    QNetworkAccessManager network;
    const auto fetch = [&](const QString& path, const QByteArray& method = "GET") {
        QNetworkRequest request{
            QUrl{QStringLiteral("http://127.0.0.1:%1%2").arg(server.port()).arg(path)}};
        auto* reply = network.sendCustomRequest(request, method);
        [[maybe_unused]] const bool done =
            waitUntil([reply] { return reply->isFinished(); }, 10000);
        reply->deleteLater();
        return std::pair{reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                         reply->readAll()};
    };

    const auto [pageStatus, page] = fetch(QStringLiteral("/"));
    QCOMPARE(pageStatus, 200);
    QVERIFY(page.contains("<canvas"));
    QVERIFY(!page.contains("http://") && !page.contains("https://")); // nothing from outside

    const auto [dataStatus, json] = fetch(QStringLiteral("/data.json"));
    QCOMPARE(dataStatus, 200);
    const auto data = QJsonDocument::fromJson(json).object();
    QCOMPARE(data.value(QStringLiteral("title")).toString(), QStringLiteral("Board <b>rev 2</b>"));
    QCOMPARE(data.value(QStringLiteral("unit")).toString(), QStringLiteral("dBuV/m"));
    const auto points = data.value(QStringLiteral("points")).toArray();
    QVERIFY(points.size() <= ui::LiveViewServer::MaximumPoints);
    QVERIFY(points.size() > 1000);
    double highest = 0.0;
    for (const auto& point : points) {
        highest = std::max(highest, point.toArray().at(1).toDouble());
    }
    QCOMPARE(highest, 63.5);
    const auto limits = data.value(QStringLiteral("limits")).toArray();
    QCOMPARE(limits.size(), 1);
    // The steps of the limit are drawn square: its 3 breakpoints, and a corner
    // before each jump.
    QCOMPARE(limits.at(0).toObject().value(QStringLiteral("points")).toArray().size(), 5);

    // Without a graph to show, the page draws the trace itself.
    QVERIFY(!data.value(QStringLiteral("plot")).toBool());
    QCOMPARE(fetch(QStringLiteral("/plot.png")).first, 404);

    // With one, it shows the graph, drawn for the screen that asks.
    QSize asked;
    server.setRenderer([&asked](QSize size, qreal scale) {
        asked = size;
        QImage image{(QSizeF{size} * scale).toSize(), QImage::Format_RGB32};
        image.fill(Qt::darkBlue);
        return image;
    });
    QVERIFY(QJsonDocument::fromJson(fetch(QStringLiteral("/data.json")).second)
                .object()
                .value(QStringLiteral("plot"))
                .toBool());
    const auto [pngStatus, png] = fetch(QStringLiteral("/plot.png?w=900&h=500&s=2&t=1"));
    QCOMPARE(pngStatus, 200);
    QImage image;
    QVERIFY(image.loadFromData(png, "PNG"));
    QCOMPARE(image.size(), QSize(1800, 1000));
    // A size or sharpness out of reason is kept within bounds.
    QVERIFY(image.loadFromData(fetch(QStringLiteral("/plot.png?w=99999&h=-4&s=40")).second, "PNG"));
    QCOMPARE(asked, QSize(2560, 160));
    QCOMPARE(image.size(), QSize(7680, 480));

    // Watching only.
    QCOMPARE(fetch(QStringLiteral("/data.json"), "POST").first, 405);
    QCOMPARE(fetch(QStringLiteral("/plot.png"), "POST").first, 405);
    QCOMPARE(fetch(QStringLiteral("/settings")).first, 404);

    server.stop();
    QVERIFY(!server.isListening());

    // The window's own server shows the window's graph, references and all:
    // the same picture as on screen.
    ui::MainWindow window;
    window.resize(1200, 800);
    auto* traces = window.findChild<ui::TracesDock*>();
    auto* own = window.findChild<ui::LiveViewServer*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    QVERIFY(traces != nullptr && own != nullptr && plot != nullptr);
    const auto blank = own->plotPng(800, 500, 1.0);
    QTest::qWait(500); // past the drawing shared between requests
    Trace reference;
    reference.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), gigahertz(1.0)}, 201);
    reference.amplitudes.assign(201, 45.0);
    reference.label = "Before ferrite";
    traces->addReference(reference, QStringLiteral("a test"));
    const auto drawn = own->plotPng(800, 500, 1.0);
    QVERIFY(image.loadFromData(drawn, "PNG"));
    QCOMPARE(image.size(), QSize(800, 500));
    QVERIFY(drawn != blank);
    QCOMPARE(image, plot->renderToImage(QSize{800, 500}, 1.0).convertToFormat(image.format()));
}

void WorkflowTest::theFixJournalFollowsTheRuns()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* results = window.findChild<ui::ResultsDock*>();
    auto* logDock = window.findChild<ui::LogDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* journal = window.findChild<QAction*>(QStringLiteral("actionFixJournal"));
    QVERIFY(instruments != nullptr && config != nullptr && results != nullptr &&
            logDock != nullptr && start != nullptr && journal != nullptr);

    RunConfiguration run;
    run.span = FrequencyRange{megahertz(30), megahertz(300)};
    run.phase1Points = 1001;
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    run.verificationDetector = Detector::QuasiPeak;
    run.dwellTime = std::chrono::milliseconds{20};
    run.verificationSpan = Hertz{0};
    config->setConfiguration(run);
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    start->trigger();
    QVERIFY(waitUntil([&] { return start->isEnabled() && !results->points().empty(); }, 60000));

    // A fix logged in the journal takes the measurement now as its "before".
    QTimer::singleShot(200, &window, [&] {
        if (auto* dialog = window.findChild<ui::FixJournalDialog*>()) {
            const auto refused =
                dialog->addFix(QStringLiteral("Ferrite on the USB cable"), QString{}, QString{});
            QVERIFY(!refused.has_value());
            dialog->accept();
        }
    });
    journal->trigger();
    QCOMPARE(window.session().fixes.size(), std::size_t{1});
    const auto& logged = window.session().fixes.front();
    QVERIFY(logged.before.has_value());
    QVERIFY(logged.awaitingRun());

    // The next run gives it its "after".
    start->trigger();
    QVERIFY(waitUntil([&] { return !start->isEnabled(); }, 10000));
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 60000));
    QVERIFY(!window.session().fixes.front().awaitingRun());
    QVERIFY(window.session().fixes.front().gainDb().has_value());
    QVERIFY2(logDock->logText().contains(QStringLiteral("Fix journal: Ferrite on the USB cable")),
             qPrintable(logDock->logText().right(400)));
}

void WorkflowTest::theFrontPanelSetsTheAnalyzer()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* panel = window.findChild<ui::AnalyzerPanel*>();
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* logDock = window.findChild<ui::LogDock*>();
    QVERIFY(instruments != nullptr && config != nullptr && panel != nullptr && live != nullptr &&
            start != nullptr && logDock != nullptr);
    auto* vbw = panel->findChild<QComboBox*>(QStringLiteral("panelVbw"));
    auto* detector = panel->findChild<QComboBox*>(QStringLiteral("panelDetector"));
    auto* refLevel = panel->findChild<QDoubleSpinBox*>(QStringLiteral("panelRefLevel"));
    QVERIFY(vbw != nullptr && detector != nullptr && refLevel != nullptr);

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    // The analyzer's settings are the Settings window's first tab.
    auto* tabs = window.findChild<QTabWidget*>(QStringLiteral("settingsTabs"));
    QVERIFY(tabs != nullptr);
    QCOMPARE(tabs->tabText(0), QStringLiteral("Analyzer"));
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return live->isEnabled(); }, 10000));
    auto run = config->configuration();
    run.span = FrequencyRange{megahertz(30), megahertz(300)};
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    config->setConfiguration(run);
    emit config->configurationChanged();
    tabs->setCurrentIndex(1);
    window.findChild<QAction*>(QStringLiteral("actionAnalyzerSettings"))->trigger();
    QCOMPARE(tabs->currentIndex(), 0);

    // A video bandwidth picked on the panel is the run's, and stays when the
    // run settings change elsewhere.
    QVERIFY(vbw->count() > 1);
    vbw->setCurrentIndex(vbw->count() - 1);
    emit vbw->activated(vbw->count() - 1);
    const auto picked = Hertz{vbw->currentData().toLongLong()};
    QCOMPARE(config->configuration().phase1Vbw, picked);
    auto other = config->configuration();
    other.dwellTime = std::chrono::milliseconds{30};
    config->setConfiguration(other);
    QCOMPARE(config->configuration().phase1Vbw, picked);

    // In Live, a change goes to the analyzer from the next sweep, and what it
    // set is shown beside the fields.
    live->setChecked(true);
    QVERIFY(waitUntil(
        [&] {
            const auto labels = panel->findChildren<QLabel*>(QStringLiteral("panelApplied"));
            return std::ranges::any_of(
                labels, [](const QLabel* label) { return !label->text().isEmpty(); });
        },
        30000));
    refLevel->setValue(refLevel->value() - 10.0);
    QCOMPARE(config->configuration().refLevel.value(), refLevel->value());
    QVERIFY(waitUntil(
        [&] { return logDock->logText().contains(QStringLiteral("new analyzer settings")); },
        30000));
    live->setChecked(false);
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 30000));
}

void WorkflowTest::referenceLinesAreKeptWithTheSession()
{
    // A display line and a frequency line, saved with a session...
    Session session = Session::createNew("test");
    session.referenceLines = {
        ReferenceLine{.kind = ReferenceLine::Kind::Level, .value = 34.0, .name = "Internal limit"},
        ReferenceLine{.kind = ReferenceLine::Kind::Frequency, .value = 48e6, .name = "Clock"}};
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY(restored.has_value());
    QCOMPARE(restored->referenceLines, session.referenceLines);

    // ...are drawn when it is opened, and moved lines go back into it.
    QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("lines.peakemi.json"));
    QVERIFY(SessionSerializer::save(session, path).has_value());
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    QVERIFY(plot != nullptr);
    window.openSessionFile(path);
    QCOMPARE(plot->referenceLines().size(), 2);
    QCOMPARE(plot->referenceLines().front().name, QStringLiteral("Internal limit"));
    QVERIFY(plot->referenceLines().back().vertical);

    auto moved = plot->referenceLines();
    moved.front().value = 30.0;
    emit plot->referenceLinesChanged(moved);
    QCOMPARE(window.session().referenceLines.front().value, 30.0);

    // Drawn without trouble, zoomed in or not.
    plot->resize(1000, 600);
    QVERIFY(!plot->renderToImage(QSize{1000, 600}).isNull());

    // The pointer swept across until it is on the frequency line, and
    // Delete: the line is gone, from the session too.
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    bool removed = false;
    for (int x = 0; x < plot->width() && !removed; ++x) {
        QTest::mouseMove(plot, QPoint{x, plot->height() / 2});
        QTest::keyClick(plot, Qt::Key_Delete);
        removed = plot->referenceLines().size() == 1;
    }
    QVERIFY(removed);
    QCOMPARE(window.session().referenceLines.size(), std::size_t{1});
    QVERIFY(!plot->referenceLines().front().vertical);
}

void WorkflowTest::aNamedEmissionIsKnownFromThenOn()
{
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    QSettings{}.setValue(QStringLiteral("setups/directory"), folder.path());
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* results = window.findChild<ui::ResultsDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(instruments != nullptr && config != nullptr && results != nullptr && start != nullptr);

    RunConfiguration run;
    run.span = FrequencyRange{megahertz(30), megahertz(300)};
    run.phase1Points = 2001;
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    run.verificationDetector = Detector::QuasiPeak;
    run.dwellTime = std::chrono::milliseconds{20};
    run.verificationSpan = Hertz{0};
    config->setConfiguration(run);
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    start->trigger();
    QVERIFY(waitUntil([&] { return start->isEnabled() && !results->points().empty(); }, 60000));

    // The simulated 48 MHz clock, named from its first harmonic: the dialog
    // offers it as a family, since the clock finder sees one.
    const auto clock = std::ranges::find_if(window.session().results, [](const auto& point) {
        return std::abs(toMegahertz(point.frequency) - 48.0) < 0.2;
    });
    QVERIFY(clock != window.session().results.end());
    QTimer::singleShot(200, &window, [&] {
        auto* dialog = window.findChild<QDialog*>(QStringLiteral("nameEmissionDialog"));
        if (dialog == nullptr) {
            return;
        }
        dialog->findChild<QLineEdit*>(QStringLiteral("emissionName"))
            ->setText(QStringLiteral("Board clock"));
        QVERIFY(dialog->findChild<QRadioButton*>(QStringLiteral("emissionHarmonics"))->isChecked());
        dialog->accept();
    });
    emit results->nameRequested(clock->frequency);

    // Its harmonics are known as it now, here and in the next session.
    int named = 0;
    for (const auto& point : window.session().results) {
        if (point.knownAs.starts_with("Board clock")) {
            ++named;
        }
    }
    QVERIFY2(named >= 3, qPrintable(QString::number(named)));
    QVERIFY(QFile::exists(QDir{folder.path()}.filePath(QStringLiteral("known-emissions.json"))));
    QSettings{}.remove(QStringLiteral("setups/directory"));
}

void WorkflowTest::theRunTimeIsShownBeforeStarting()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* estimate = window.findChild<QLabel*>(QStringLiteral("runEstimate"));
    QVERIFY(instruments != nullptr && estimate != nullptr);
    // Without an analyzer: a rough figure.
    QVERIFY(waitUntil([&] { return estimate->text().contains(QStringLiteral("roughly")); }, 10000));
    QVERIFY(estimate->toolTip().contains(QStringLiteral("rule of thumb")));

    // The simulated analyzer does not say its sweep times either; the figure
    // is asked again once it is connected, and still answers.
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    estimate->clear();
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return estimate->text().startsWith(QStringLiteral("≈")); }, 10000));
}

void WorkflowTest::aSteadySpectrumIsNotCaught()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    auto* catcher = window.findChild<QAction*>(QStringLiteral("actionCatcher"));
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(instruments != nullptr && config != nullptr && live != nullptr && catcher != nullptr &&
            start != nullptr);
    catcher->setChecked(true);

    auto run = config->configuration();
    run.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    config->setConfiguration(run);
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return live->isEnabled(); }, 10000));

    // The simulated bench: noise and emitters that stay as they are, some of
    // them over the limit all along. Nothing comes and goes, so nothing is caught.
    auto* waterfall = window.findChild<ui::WaterfallView*>();
    QVERIFY(waterfall != nullptr);
    live->setChecked(true);
    QVERIFY(waitUntil([&] { return waterfall->rowCount() >= 12; }, 60000));
    live->setChecked(false);
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 30000));
    QVERIFY(window.session().catches.empty());
    catcher->setChecked(false);
}

void WorkflowTest::theWaterfallStacksSweeps()
{
    ui::WaterfallView waterfall;
    waterfall.resize(600, 300);
    Trace sweep;
    sweep.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(230)}, 101);
    sweep.amplitudes.assign(101, 20.0);
    sweep.unit = AmplitudeUnit::dBuV_per_m;
    for (int i = 0; i < 5; ++i) {
        sweep.amplitudes[50] = i % 2 == 0 ? 60.0 : 20.0; // a burst every other sweep
        waterfall.addSweep(sweep);
    }
    QCOMPARE(waterfall.rowCount(), 5);
    // From the quietest to the loudest: blue to red.
    QVERIFY(waterfall.colourFor(20.0).blue() > waterfall.colourFor(20.0).red());
    QVERIFY(waterfall.colourFor(60.0).red() > waterfall.colourFor(60.0).blue());
    QVERIFY(!waterfall.grab().isNull());

    // Another span starts again; the oldest go beyond the most it keeps.
    sweep.axis = FrequencyAxis::linear(FrequencyRange{megahertz(230), gigahertz(1.0)}, 101);
    waterfall.addSweep(sweep);
    QCOMPARE(waterfall.rowCount(), 1);
    for (int i = 0; i < ui::WaterfallView::MaximumRows + 10; ++i) {
        waterfall.addSweep(sweep);
    }
    QCOMPARE(waterfall.rowCount(), ui::WaterfallView::MaximumRows);
    waterfall.clear();
    QCOMPARE(waterfall.rowCount(), 0);
}

void WorkflowTest::markerKeysStepFromPeakToPeak()
{
    ui::PainterPlotBackend plot;
    plot.resize(800, 500);
    plot.setLogarithmicFrequency(false);
    // A floor of 20 dB with peaks of 50 dB at 100 MHz, 40 at 200 and 45 at 300,
    // and a 1 dB ripple that is no peak.
    ui::PlotSeries trace;
    trace.id = QStringLiteral("trace:live");
    trace.role = ui::PlotRole::Trace;
    for (int i = 0; i <= 400; ++i) {
        const double frequency = 30e6 + i * 1e6;
        double level = 20.0 + (i % 2 == 0 ? 1.0 : 0.0);
        for (const auto& [at, height] : {std::pair{100e6, 50.0}, {200e6, 40.0}, {300e6, 45.0}}) {
            if (std::abs(frequency - at) < 0.5e6) {
                level = height;
            }
        }
        trace.points.append(QPointF{frequency, level});
    }
    plot.setSeries(trace);
    plot.setFrequencyRange(FrequencyRange{megahertz(30), megahertz(430)});
    QCOMPARE(plot.peaksInView().size(), 3);

    const auto marker = [&plot] {
        return plot.userMarkers().isEmpty() ? 0.0 : plot.userMarkers().front().frequency;
    };
    plot.peakSearch();
    QCOMPARE(marker(), 100e6);
    plot.nextPeak(ui::PainterPlotBackend::PeakStep::Lower);
    QCOMPARE(marker(), 300e6); // 45 dB, the next lower
    plot.nextPeak(ui::PainterPlotBackend::PeakStep::Lower);
    QCOMPARE(marker(), 200e6);
    plot.nextPeak(ui::PainterPlotBackend::PeakStep::Right);
    QCOMPARE(marker(), 300e6);
    plot.nextPeak(ui::PainterPlotBackend::PeakStep::Left);
    QCOMPARE(marker(), 200e6);
    plot.nextPeak(ui::PainterPlotBackend::PeakStep::Left);
    QCOMPARE(marker(), 100e6);
    plot.nextPeak(ui::PainterPlotBackend::PeakStep::Left); // none further: stays
    QCOMPARE(marker(), 100e6);

    // Only what is in view.
    plot.setFrequencyRange(FrequencyRange{megahertz(150), megahertz(430)});
    plot.peakSearch();
    QCOMPARE(marker(), 300e6);
}

void WorkflowTest::markersArePlacedFromTheTabAndSavedWithTheSession()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("markers.json"));
    QVERIFY(SessionSerializer::save(Session::createNew("test"), path).has_value());

    ui::MainWindow window;
    window.openSessionFile(path);
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* dock = window.findChild<ui::MarkersDock*>();
    QVERIFY(plot != nullptr && dock != nullptr);
    const auto button = [dock](const char* name) {
        auto* found = dock->findChild<QPushButton*>(QString::fromLatin1(name));
        Q_ASSERT(found != nullptr);
        return found;
    };

    // Peaks of 50 dB at 100 MHz, 40 at 200 and 45 at 300 on a 20 dB floor.
    ui::PlotSeries trace;
    trace.id = QStringLiteral("trace:live");
    trace.role = ui::PlotRole::Trace;
    for (int i = 0; i <= 400; ++i) {
        const double frequency = 30e6 + i * 1e6;
        double level = 20.0;
        for (const auto& [at, height] : {std::pair{100e6, 50.0}, {200e6, 40.0}, {300e6, 45.0}}) {
            if (std::abs(frequency - at) < 0.5e6) {
                level = height;
            }
        }
        trace.points.append(QPointF{frequency, level});
    }
    plot->setLogarithmicFrequency(false);
    plot->setSeries(trace);
    plot->setFrequencyRange(FrequencyRange{megahertz(30), megahertz(430)});
    const auto at = [plot](int number) {
        for (const auto& marker : plot->userMarkers()) {
            if (marker.number == number) {
                return marker.frequency;
            }
        }
        return 0.0;
    };

    // The highest peaks, highest first.
    button("markerHighest")->click();
    QCOMPARE(plot->userMarkers().size(), 3);
    QCOMPARE(at(1), 100e6);
    QCOMPARE(at(2), 300e6);
    QCOMPARE(at(3), 200e6);
    QCOMPARE(dock->rowCount(), 3);

    // One at a time: each on the highest peak still without a marker.
    button("markerClear")->click();
    QVERIFY(plot->userMarkers().isEmpty());
    button("markerAdd")->click();
    button("markerAdd")->click();
    QCOMPARE(at(1), 100e6);
    QCOMPARE(at(2), 300e6);

    // The peak keys move the selected marker, not M1.
    dock->selectMarker(2);
    button("markerNextPeak")->click();
    QCOMPARE(at(2), 200e6);
    button("markerPeakRight")->click();
    QCOMPARE(at(2), 300e6);
    QCOMPARE(at(1), 100e6);

    // A colour chosen in the tab stays with the marker as it moves.
    dock->selectMarker(1);
    QTimer::singleShot(0, [] {
        auto* dialog = qobject_cast<QColorDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog != nullptr);
        dialog->setCurrentColor(QColor{0x00, 0x96, 0x88});
        dialog->accept();
    });
    button("markerColour")->click();
    QCOMPARE(plot->userMarkerColour(1), QColor(0x00, 0x96, 0x88));

    // A typed frequency and a note.
    emit dock->frequencyEdited(1, 200e6);
    QCOMPARE(at(1), 200e6);
    QCOMPARE(plot->userMarkerColour(1), QColor(0x00, 0x96, 0x88));
    emit dock->noteEdited(1, QStringLiteral("clock harmonic"));

    // M2 read off a trace measured before: a flat 45 dB reference.
    Trace before;
    before.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(430)}, 401);
    before.amplitudes.assign(401, 45.0);
    before.label = "Before fix";
    window.findChild<ui::TracesDock*>()->addReference(before, QStringLiteral("a test"));
    dock->selectMarker(2);
    auto* traceMenu = dock->findChild<QMenu*>(QStringLiteral("markerTraceMenu"));
    QVERIFY(traceMenu != nullptr);
    emit traceMenu->aboutToShow();
    QAction* onBefore = nullptr;
    for (auto* action : traceMenu->actions()) {
        if (action->text() == QStringLiteral("Before fix")) {
            onBefore = action;
        }
    }
    QVERIFY(onBefore != nullptr);
    onBefore->trigger();
    QCOMPARE(plot->userMarkers().back().trace, QStringLiteral("Before fix"));
    QCOMPARE(plot->userMarkerLevel(plot->userMarkers().back()), 45.0);
    QCOMPARE(at(2), 300e6); // where it was
    window.findChild<QAction*>(QStringLiteral("actionSaveSession"))->trigger();

    const auto reopened = SessionSerializer::load(path);
    QVERIFY(reopened.has_value());
    QCOMPARE(reopened->markers.size(), std::size_t{2});
    QCOMPARE(reopened->markers.front().number, 1);
    QCOMPARE(reopened->markers.front().frequency, megahertz(200));
    QCOMPARE(reopened->markers.front().level, 40.0);
    QCOMPARE(reopened->markers.front().note, std::string{"clock harmonic"});
    QCOMPARE(reopened->markers.front().colour, std::string{"#009688"});
    QCOMPARE(reopened->markers.back().colour, std::string{});
    QCOMPARE(reopened->markers.back().trace, std::string{"Before fix"});
    QCOMPARE(reopened->markers.back().level, 45.0);
    QCOMPARE(reopened->markers.front().trace, std::string{});

    ui::MainWindow again;
    again.openSessionFile(path);
    auto* againPlot = again.findChild<ui::PainterPlotBackend*>();
    auto* againDock = again.findChild<ui::MarkersDock*>();
    QCOMPARE(againPlot->userMarkers().size(), 2);
    QCOMPARE(againPlot->userMarkerColour(1), QColor(0x00, 0x96, 0x88));
    QCOMPARE(againDock->rowCount(), 2);
    // The reference came back with the session, and M2 reads it again.
    QCOMPARE(againPlot->userMarkers().back().trace, QStringLiteral("Before fix"));
    QCOMPARE(againPlot->userMarkerLevel(againPlot->userMarkers().back()), 45.0);
    auto* table = againDock->findChild<QTableWidget*>(QStringLiteral("markerTable"));
    QVERIFY(table != nullptr);
    bool noted = false;
    for (int row = 0; row < table->rowCount(); ++row) {
        for (int column = 0; column < table->columnCount(); ++column) {
            const auto* item = table->item(row, column);
            noted = noted || (item != nullptr && item->text() == QStringLiteral("clock harmonic"));
        }
    }
    QVERIFY(noted);
}

void WorkflowTest::markersGoOnReferencesWhenThereIsNoMeasurement()
{
    // A session of references alone, as one kept to compare power supplies:
    // no measurement of its own, a hidden reference and two shown.
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("references.json"));
    auto session = Session::createNew("test");
    const auto reference = [](const char* label, double peakAt, double height, bool visible) {
        ReferenceTrace kept;
        kept.trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(430)}, 401);
        kept.trace.amplitudes.assign(401, 20.0);
        kept.trace.amplitudes[static_cast<std::size_t>((peakAt - 30e6) / 1e6)] = height;
        kept.trace.label = label;
        kept.source = "a test";
        kept.visible = visible;
        return kept;
    };
    session.references = {reference("Base", 100e6, 30.0, false),
                          reference("CLAF PSU", 150e6, 50.0, true),
                          reference("Meanwell PSU", 250e6, 60.0, true)};
    QVERIFY(SessionSerializer::save(session, path).has_value());

    ui::MainWindow window;
    window.openSessionFile(path);
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* dock = window.findChild<ui::MarkersDock*>();
    auto* choice = dock->findChild<QComboBox*>(QStringLiteral("markerTraceChoice"));
    QVERIFY(plot != nullptr && dock != nullptr && choice != nullptr);
    plot->setFrequencyRange(FrequencyRange{megahertz(30), megahertz(430)});

    // The shown references are offered, the first of them taken.
    QCOMPARE(choice->count(), 2);
    QVERIFY(choice->isEnabled());
    QCOMPARE(choice->currentText(), QStringLiteral("CLAF PSU"));
    QCOMPARE(plot->markerTrace(), QStringLiteral("CLAF PSU"));

    // Add puts a marker on its peak.
    dock->findChild<QPushButton*>(QStringLiteral("markerAdd"))->click();
    QCOMPARE(plot->userMarkers().size(), 1);
    QCOMPARE(plot->userMarkers().front().trace, QStringLiteral("CLAF PSU"));
    QCOMPARE(plot->userMarkers().front().frequency, 150e6);
    QCOMPARE(plot->userMarkerLevel(plot->userMarkers().front()), 50.0);

    // Chosen in the tab, the other reference takes the next one.
    choice->setCurrentIndex(1);
    emit choice->activated(1);
    QCOMPARE(plot->markerTrace(), QStringLiteral("Meanwell PSU"));
    dock->findChild<QPushButton*>(QStringLiteral("markerAdd"))->click();
    QCOMPARE(plot->userMarkers().size(), 2);
    QCOMPARE(plot->userMarkers().back().trace, QStringLiteral("Meanwell PSU"));
    QCOMPARE(plot->userMarkers().back().frequency, 250e6);

    // The table names each marker's trace.
    auto* table = dock->findChild<QTableWidget*>(QStringLiteral("markerTable"));
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("CLAF PSU"));
    QCOMPARE(table->item(1, 1)->text(), QStringLiteral("Meanwell PSU"));

    // Mark the highest peaks works on the chosen trace too.
    dock->findChild<QPushButton*>(QStringLiteral("markerHighest"))->click();
    QVERIFY(!plot->userMarkers().isEmpty());
    for (const auto& marker : plot->userMarkers()) {
        QCOMPARE(marker.trace, QStringLiteral("Meanwell PSU"));
    }
    QCOMPARE(plot->userMarkers().front().frequency, 250e6);
}

void WorkflowTest::aSnapshotKeepsTheGraphWithAComment()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("snapshots.json"));
    auto session = Session::createNew("test");
    Trace trace;
    trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(230)}, 3);
    trace.amplitudes = {20.0, 50.0, 30.0};
    trace.acquiredAt = std::chrono::system_clock::now();
    session.traces.push_back(trace);
    session.markers = {GraphMarker{.number = 1, .frequency = megahertz(130)}};
    QVERIFY(SessionSerializer::save(session, path).has_value());

    ui::MainWindow window;
    window.openSessionFile(path);
    auto* snapshot = window.findChild<QAction*>(QStringLiteral("actionSnapshot"));
    QVERIFY(snapshot != nullptr);
    QCOMPARE(snapshot->shortcut(), QKeySequence{Qt::Key_F9});

    // The comment is asked for; cancelled, nothing is kept.
    const auto answer = [](const QString& comment, bool accept) {
        QTimer::singleShot(0, [comment, accept] {
            auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog != nullptr);
            QCOMPARE(dialog->objectName(), QStringLiteral("snapshotDialog"));
            dialog->setTextValue(comment);
            accept ? dialog->accept() : dialog->reject();
        });
    };
    answer(QStringLiteral("never mind"), false);
    snapshot->trigger();
    answer(QStringLiteral("  cable moved to the left "), true);
    snapshot->trigger();
    window.findChild<QAction*>(QStringLiteral("actionSaveSession"))->trigger();

    const auto saved = SessionSerializer::load(path);
    QVERIFY(saved.has_value());
    QCOMPARE(saved->snapshots.size(), std::size_t{1});
    const auto& kept = saved->snapshots.front();
    QCOMPARE(kept.comment, std::string{"cable moved to the left"});
    QCOMPARE(kept.sweep.amplitudes, trace.amplitudes);
    QCOMPARE(kept.markers.size(), std::size_t{1});
    QCOMPARE(kept.markers.front().frequency, megahertz(130));
    QImage graph;
    QVERIFY(graph.loadFromData(reinterpret_cast<const uchar*>(kept.image.data()),
                               static_cast<int>(kept.image.size())));
    QCOMPARE(graph.size(), QSize(1600, 900));
    QVERIFY(std::chrono::abs(kept.takenAt - std::chrono::system_clock::now()) <
            std::chrono::minutes{1});
}

void WorkflowTest::theAppearanceIsChosenInTheViewMenu()
{
    QSettings{}.remove(QStringLiteral("appearance/scheme"));
    const auto system = ui::currentScheme();
    {
        ui::MainWindow window;
        auto* asWindows = window.findChild<QAction*>(QStringLiteral("actionAppearanceSystem"));
        auto* light = window.findChild<QAction*>(QStringLiteral("actionAppearanceLight"));
        auto* dark = window.findChild<QAction*>(QStringLiteral("actionAppearanceDark"));
        QVERIFY(asWindows != nullptr && light != nullptr && dark != nullptr);
        QVERIFY(asWindows->isChecked());

        dark->trigger();
        QCOMPARE(ui::currentScheme(), ui::Scheme::Dark);
        QVERIFY(dark->isChecked() && !asWindows->isChecked());
        QCOMPARE(ui::savedScheme(), std::optional{ui::Scheme::Dark});
        light->trigger();
        QCOMPARE(ui::currentScheme(), ui::Scheme::Light);
        QCOMPARE(ui::savedScheme(), std::optional{ui::Scheme::Light});
    }
    // The choice is kept for the next start.
    {
        ui::MainWindow window;
        QVERIFY(window.findChild<QAction*>(QStringLiteral("actionAppearanceLight"))->isChecked());
        window.findChild<QAction*>(QStringLiteral("actionAppearanceSystem"))->trigger();
        QCOMPARE(ui::savedScheme(), std::nullopt);
        QCOMPARE(ui::currentScheme(), system);
    }
}

void WorkflowTest::theWholeTestPlanRunsTestByTest()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* campaigns = window.findChild<ui::CampaignDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* plan = window.findChild<QAction*>(QStringLiteral("actionRunWholePlan"));
    QVERIFY(instruments != nullptr && campaigns != nullptr && start != nullptr && plan != nullptr);

    // A plan of three quick tests.
    auto campaign = campaignFromTemplate("cispr32-b", "workflow");
    QVERIFY(campaign.has_value());
    campaign->tests.resize(3);
    for (auto& test : campaign->tests) {
        test.config.dwellTime = std::chrono::milliseconds{20};
        test.config.phase1Points = 1001;
        test.session.reset();
    }
    campaigns->setCampaign(std::move(*campaign));

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled() && plan->isEnabled(); }, 10000));

    // The operator measures the first, skips the second, measures the third,
    // and closes the summary.
    QStringList answers{QStringLiteral("Measure"),
                        QStringLiteral("Skip"),
                        QStringLiteral("Measure"),
                        QStringLiteral("OK")};
    int prompts = 0;
    QTimer answer;
    connect(&answer, &QTimer::timeout, &window, [&] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box == nullptr || answers.isEmpty()) {
            return;
        }
        const auto wanted = answers.front();
        for (auto* button : box->buttons()) {
            if (button->text().remove(QLatin1Char('&')) == wanted) {
                answers.removeFirst();
                ++prompts;
                button->click();
                return;
            }
        }
    });
    answer.start(30);
    plan->trigger();
    QVERIFY(waitUntil([&] { return answers.isEmpty() && start->isEnabled(); }, 120000));
    answer.stop();

    const auto* filed = campaigns->campaign();
    QVERIFY(filed != nullptr);
    QVERIFY(filed->tests[0].session.has_value());
    QVERIFY(!filed->tests[1].session.has_value());
    QVERIFY(filed->tests[2].session.has_value());
    QCOMPARE(prompts, 4);
}

void WorkflowTest::theAnalyzerScreenIsKeptWithTheSession()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* screen = window.findChild<QAction*>(QStringLiteral("actionAnalyzerScreen"));
    QVERIFY(instruments != nullptr && start != nullptr && screen != nullptr);
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    // Connected when a run could start; the screenshot itself is never greyed.
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));

    screen->trigger();
    QVERIFY(waitUntil([&] { return !window.session().screens.empty(); }, 10000));
    const auto& kept = window.session().screens.front();
    QImage image;
    QVERIFY(image.loadFromData(reinterpret_cast<const uchar*>(kept.image.data()),
                               static_cast<int>(kept.image.size())));
    QCOMPARE(image.width(), 160);
    QVERIFY(window.findChild<QDialog*>(QStringLiteral("analyzerScreenDialog")) != nullptr);
}

void WorkflowTest::theAnalyzerIsResetFromTheBenchMenu()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* reset = window.findChild<QAction*>(QStringLiteral("actionResetAnalyzer"));
    auto* logDock = window.findChild<ui::LogDock*>();
    QVERIFY(instruments != nullptr && start != nullptr && reset != nullptr && logDock != nullptr);
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));

    // It asks first: a reset throws away what was set on the front panel.
    QString asked;
    QTimer::singleShot(0, &window, [&asked] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        asked = box->objectName();
        for (auto* button : box->buttons()) {
            if (button->text() == QStringLiteral("Reset")) {
                button->click();
            }
        }
    });
    reset->trigger();
    QCOMPARE(asked, QStringLiteral("resetAnalyzerQuestion"));
    QVERIFY(waitUntil(
        [&] { return logDock->logText().contains(QStringLiteral("back at its default")); }, 10000));
}

namespace {
/// Click the button saying @p text on the next modal box, once it is up;
/// the box's object name goes into @p seen.
void answerNextBox(QWidget* context, const QString& text, QString* seen)
{
    QTimer::singleShot(0, context, [text, seen] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        if (seen != nullptr) {
            *seen = box->objectName();
        }
        for (auto* button : box->buttons()) {
            if (button->text() == text) {
                button->click();
                return;
            }
        }
        box->reject();
    });
}

const TransportDescriptor SimulatedAnalyzer{.kind = TransportKind::Simulated,
                                            .address = "simulated",
                                            .port = 0,
                                            .baudRate = 0,
                                            .terminator = "\n",
                                            .defaultTimeout = std::chrono::milliseconds{1000}};
} // namespace

void WorkflowTest::theLastAnalyzerIsConnectedAgainAtStart()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    QSettings{}.remove(QStringLiteral("connection"));
    {
        ui::MainWindow first;
        auto* instruments = first.findChild<ui::InstrumentDock*>();
        auto* start = first.findChild<QAction*>(QStringLiteral("actionStartRun"));
        QVERIFY(instruments != nullptr && start != nullptr);
        emit instruments->connectRequested(SimulatedAnalyzer, QString{});
        QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    }
    QCOMPARE(QSettings{}.value(QStringLiteral("connection/last/kind")).toString(),
             QStringLiteral("simulated"));

    ui::MainWindow window;
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* badge = window.findChild<QToolButton*>(QStringLiteral("instrumentStatus"));
    QVERIFY(start != nullptr && badge != nullptr);
    QVERIFY2(badge->text().contains(QStringLiteral("connect")), qPrintable(badge->text()));
    window.reconnectLastAnalyzer();
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    // The badge says what is connected, that it is idle, and the span.
    QVERIFY2(badge->text().contains(QStringLiteral("Ready")), qPrintable(badge->text()));
    QVERIFY2(badge->text().contains(QStringLiteral("MHz")), qPrintable(badge->text()));

    // Switched off: a new window stays unconnected.
    auto* reconnect = window.findChild<QAction*>(QStringLiteral("actionReconnectAtStart"));
    QVERIFY(reconnect != nullptr && reconnect->isChecked());
    reconnect->setChecked(false);
    ui::MainWindow off;
    auto* offStart = off.findChild<QAction*>(QStringLiteral("actionStartRun"));
    off.reconnectLastAnalyzer();
    QTest::qWait(300);
    QVERIFY(!offStart->isEnabled());
    reconnect->setChecked(true);
}

void WorkflowTest::aStartUpConnectThatFailsIsOnlyLogged()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    QTcpServer closed;
    QVERIFY(closed.listen(QHostAddress::LocalHost, 0));
    const auto port = closed.serverPort();
    closed.close();
    {
        QSettings settings;
        settings.beginGroup(QStringLiteral("connection/last"));
        settings.setValue(QStringLiteral("kind"), QStringLiteral("tcp"));
        settings.setValue(QStringLiteral("address"), QStringLiteral("127.0.0.1"));
        settings.setValue(QStringLiteral("port"), port);
        settings.setValue(QStringLiteral("timeoutMs"), 500);
        settings.setValue(QStringLiteral("driver"), QString{});
    }
    ui::MainWindow window;
    auto* logDock = window.findChild<ui::LogDock*>();
    QVERIFY(logDock != nullptr);
    // Whatever box might come up is recorded and closed.
    QString boxSeen;
    QTimer watcher;
    connect(&watcher, &QTimer::timeout, &window, [&boxSeen] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            boxSeen = box->text();
            box->reject();
        }
    });
    watcher.start(50);
    window.reconnectLastAnalyzer();
    QVERIFY(waitUntil(
        [&] { return logDock->logText().contains(QStringLiteral("did not connect")); }, 15000));
    QVERIFY2(boxSeen.isEmpty(), qPrintable(boxSeen));
    QSettings{}.remove(QStringLiteral("connection"));
}

void WorkflowTest::theOverloadBannerFixesTheSettingsInOneClick()
{
    ui::MainWindow window;
    window.show();
    auto* controller = window.findChild<ui::RunController*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* banner = window.findChild<QFrame*>(QStringLiteral("overloadBanner"));
    auto* raiseReference = window.findChild<QToolButton*>(QStringLiteral("overloadRaiseReference"));
    auto* raiseAttenuation =
        window.findChild<QToolButton*>(QStringLiteral("overloadRaiseAttenuation"));
    QVERIFY(controller != nullptr && config != nullptr && banner != nullptr &&
            raiseReference != nullptr && raiseAttenuation != nullptr);
    QVERIFY(!banner->isVisible());

    const double reference = config->configuration().refLevel.value();
    emit controller->overloadDetected(QStringLiteral("The signal reached the reference level"));
    QVERIFY(banner->isVisible());
    raiseReference->click();
    QCOMPARE(config->configuration().refLevel.value(), reference + 10.0);
    QVERIFY(!banner->isVisible());

    const double attenuation = config->configuration().attenuation.value();
    emit controller->overloadDetected(QStringLiteral("The signal reached the reference level"));
    raiseAttenuation->click();
    QVERIFY(!config->configuration().automaticAttenuation);
    QVERIFY(config->configuration().attenuation.value() >= attenuation + 10.0 - 1e-9 ||
            config->configuration().attenuation.value() >= 20.0);
}

void WorkflowTest::unsavedWorkIsOfferedBackAfterACrash()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto original = directory.filePath(QStringLiteral("bench.json"));
    const auto recovery = ui::MainWindow::recoveryPath();
    QVERIFY(QDir{}.mkpath(QFileInfo{recovery}.absolutePath()));
    auto left = Session::createNew("test");
    left.meta.eutName = "Recovered EUT";
    QVERIFY(SessionSerializer::save(left, recovery).has_value());
    QSettings{}.setValue(QStringLiteral("recovery/path"), original);

    ui::MainWindow window;
    QString asked;
    answerNextBox(&window, QStringLiteral("Restore"), &asked);
    window.offerRecoveryAtStartup();
    QCOMPARE(asked, QStringLiteral("recoveryQuestion"));
    QCOMPARE(window.session().meta.eutName, std::string{"Recovered EUT"});
    // Unsaved, and saved where it came from once it is saved.
    QVERIFY(window.windowTitle().contains(QLatin1Char('*')));
    QVERIFY(window.windowTitle().contains(QStringLiteral("bench.json")));

    // Still unsaved, so it is kept aside again.
    QFile::remove(recovery);
    auto* timer = window.findChild<QTimer*>(QStringLiteral("recoveryTimer"));
    QVERIFY(timer != nullptr);
    timer->start(10);
    QVERIFY(waitUntil([&] { return QFileInfo::exists(recovery); }, 5000));
    timer->stop();

    // Discarded: gone, and not offered again.
    ui::MainWindow next;
    answerNextBox(&next, QStringLiteral("Discard"), nullptr);
    next.offerRecoveryAtStartup();
    QVERIFY(!QFileInfo::exists(recovery));
    QCOMPARE(next.session().meta.eutName, Session::createNew("test").meta.eutName);
}

void WorkflowTest::recentSessionsAndDroppedLimitsAndSetUps()
{
    QSettings{}.remove(QStringLiteral("recent"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto sessionPath = directory.filePath(QStringLiteral("morning.json"));
    QVERIFY(SessionSerializer::save(Session::createNew("test"), sessionPath).has_value());

    ui::MainWindow window;
    window.openSessionFile(sessionPath);
    QCOMPARE(QSettings{}.value(QStringLiteral("recent/sessions")).toStringList().value(0),
             QFileInfo{sessionPath}.absoluteFilePath());
    auto* recent = window.findChild<QMenu*>(QStringLiteral("menuRecent"));
    QVERIFY(recent != nullptr);
    emit recent->aboutToShow();
    QVERIFY(!recent->actions().isEmpty());
    QVERIFY2(recent->actions().first()->text().contains(QStringLiteral("morning.json")),
             qPrintable(recent->actions().first()->text()));

    // A limit line CSV dropped on the window is listed and ticked.
    const auto limitPath = directory.filePath(QStringLiteral("bench-limit.csv"));
    {
        QFile limit{limitPath};
        QVERIFY(limit.open(QIODevice::WriteOnly | QIODevice::Text));
        limit.write("# name: Bench limit\n# unit: dBuV\nfrequency_hz,amplitude\n"
                    "30000000,40\n1000000000,47\n");
    }
    auto* config = window.findChild<ui::RunConfigDock*>();
    QVERIFY(config != nullptr);
    QVERIFY(dropFiles(&window, {limitPath}));
    const auto hasLimit = [&] {
        const auto limits = config->configuration().limits;
        return std::any_of(limits.begin(), limits.end(), [](const LimitLine& line) {
            return line.name == "Bench limit";
        });
    };
    QVERIFY(waitUntil(hasLimit, 5000));

    // A set-up dropped on the window goes into the library and is chosen.
    TestSetup setup;
    setup.id = "dropped-bench";
    setup.name = "Dropped bench";
    const auto setupPath = directory.filePath(QStringLiteral("dropped-bench.json"));
    QVERIFY(TestSetupSerializer::save(setup, setupPath).has_value());
    QVERIFY(dropFiles(&window, {setupPath}));
    QVERIFY(waitUntil(
        [&] { return window.session().setup && window.session().setup->name == "Dropped bench"; },
        5000));
}

void WorkflowTest::theEmptyGraphSaysWhatToDoNext()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    window.show();
    auto* hint = window.findChild<QFrame*>(QStringLiteral("emptyGraphHint"));
    auto* text = window.findChild<QLabel*>(QStringLiteral("emptyGraphHintText"));
    auto* button = window.findChild<QPushButton*>(QStringLiteral("emptyGraphHintButton"));
    QVERIFY(hint != nullptr && text != nullptr && button != nullptr);
    QVERIFY(hint->isVisible());
    QVERIFY2(text->text().contains(QStringLiteral("No analyzer")), qPrintable(text->text()));
    QCOMPARE(button->text(), QStringLiteral("Connect"));

    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    emit instruments->connectRequested(SimulatedAnalyzer, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 10000));
    QVERIFY2(text->text().contains(QStringLiteral("ready")), qPrintable(text->text()));
    QCOMPARE(button->text(), QStringLiteral("Start Live"));

    // Something on the graph: the hint is out of the way.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Trace trace;
    trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(130)}, 5);
    trace.amplitudes = {30.0, 41.5, 38.0, 35.0, 33.0};
    trace.label = "Measured";
    auto session = Session::createNew("test");
    session.traces.push_back(trace);
    const auto path = directory.filePath(QStringLiteral("measured.json"));
    QVERIFY(SessionSerializer::save(session, path).has_value());
    window.openSessionFile(path);
    QVERIFY(!hint->isVisible());
}

void WorkflowTest::settingsChangesAreUndoneOneStepAtATime()
{
    ui::MainWindow window;
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* undo = window.findChild<QAction*>(QStringLiteral("actionUndoSettings"));
    QVERIFY(config != nullptr && undo != nullptr);
    QVERIFY(!undo->isEnabled());
    const double start = config->configuration().refLevel.value();
    const auto change = [config](double reference) {
        auto changed = config->configuration();
        changed.refLevel = Decibel{reference};
        config->setConfiguration(changed);
        emit config->configurationChanged();
    };

    change(start + 10.0);
    QVERIFY(undo->isEnabled());
    QTest::qWait(1700);
    // Quick edits, as typing a number makes, are one step.
    change(start + 15.0);
    change(start + 20.0);

    undo->trigger();
    QCOMPARE(config->configuration().refLevel.value(), start + 10.0);
    undo->trigger();
    QCOMPARE(config->configuration().refLevel.value(), start);
    QVERIFY(!undo->isEnabled());
}

void WorkflowTest::aNewSessionIsSavedWithoutAsking()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings{}.setValue(QStringLiteral("sessions/folder"), directory.path());
    // A session with an EUT and no file yet: restored unsaved work is one.
    const auto recovery = ui::MainWindow::recoveryPath();
    QVERIFY(QDir{}.mkpath(QFileInfo{recovery}.absolutePath()));
    auto left = Session::createNew("test");
    left.meta.eutName = "PSU rev/B";
    QVERIFY(SessionSerializer::save(left, recovery).has_value());
    QSettings{}.remove(QStringLiteral("recovery/path"));

    ui::MainWindow window;
    answerNextBox(&window, QStringLiteral("Restore"), nullptr);
    window.offerRecoveryAtStartup();
    QVERIFY(window.windowTitle().contains(QLatin1Char('*')));

    // Saved with no dialog: named after the EUT and the time, in the folder.
    QVERIFY(QMetaObject::invokeMethod(&window, "saveSession", Qt::DirectConnection));
    QVERIFY(!window.windowTitle().contains(QLatin1Char('*')));
    const auto saved = QDir{directory.path()}.entryList({QStringLiteral("*.json")});
    QCOMPARE(saved.size(), 1);
    QVERIFY2(saved.front().startsWith(QStringLiteral("PSU-rev-B_")), qPrintable(saved.front()));
    QSettings{}.remove(QStringLiteral("sessions"));
}

void WorkflowTest::theRunHistoryShowsTheMarginOverTime()
{
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto save = [&folder](const char* file, const char* eut, int daysAgo, double margin) {
        Session session = Session::createNew("test");
        session.meta.eutName = eut;
        session.meta.createdAt =
            std::chrono::system_clock::now() - std::chrono::hours{24 * daysAgo};
        MeasurementPoint point;
        point.frequency = megahertz(100);
        point.correctedAmplitude = 30.0 - margin;
        point.marginDb = margin;
        point.verdict = margin < 0.0 ? Verdict::Fail : Verdict::Pass;
        session.results = {point};
        QVERIFY(SessionSerializer::save(session, folder.filePath(QString::fromLatin1(file)))
                    .has_value());
    };
    save("rev-a.json", "Power supply", 10, -4.0);
    save("rev-b.json", "Power supply", 2, 3.5);
    save("other.json", "Motor drive", 5, 1.0);
    {
        QFile notASession{folder.filePath(QStringLiteral("notes.json"))};
        QVERIFY(notASession.open(QIODevice::WriteOnly));
        notASession.write("{\"hello\": 1}");
    }

    ui::RunHistoryDialog history{{folder.path()}};
    QCOMPARE(history.runs().size(), std::size_t{3});
    // The equipment measured last comes first.
    auto* equipment = history.findChild<QComboBox*>(QStringLiteral("historyEquipment"));
    QVERIFY(equipment != nullptr);
    QCOMPARE(equipment->currentText(), QStringLiteral("Power supply"));
    const auto shown = history.shownRuns();
    QCOMPARE(shown.size(), std::size_t{2});
    QCOMPARE(*shown.front().worstMarginDb, -4.0); // oldest first
    QCOMPARE(*shown.back().worstMarginDb, 3.5);
    QCOMPARE(shown.back().verdict, Verdict::Pass);
    auto* table = history.findChild<QTableWidget*>(QStringLiteral("historyTable"));
    QCOMPARE(table->rowCount(), 2);
    QVERIFY(!history.grab().isNull());

    equipment->setCurrentIndex(equipment->count() - 1); // all
    QCOMPARE(history.shownRuns().size(), std::size_t{3});
}

void WorkflowTest::aNearFieldMapIsBuiltSpotBySpot()
{
    ui::NearFieldDialog dialog;
    dialog.setBand(FrequencyRange{megahertz(100), megahertz(200)});
    QVector<NearFieldMap> changes;
    connect(&dialog, &ui::NearFieldDialog::mapChanged, &dialog, [&changes](const auto& map) {
        changes.append(map);
    });
    const auto sweep = [](double inBand, double outOfBand) {
        Trace trace;
        trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(300)}, 271);
        trace.amplitudes.assign(271, 20.0);
        for (int i = 0; i < 271; ++i) {
            if (i < 70 || i > 170) { // outside 100 - 200 MHz
                trace.amplitudes[static_cast<std::size_t>(i)] = outOfBand;
            }
        }
        trace.amplitudes[120] = inBand; // 150 MHz
        trace.unit = AmplitudeUnit::dBuV;
        return trace;
    };

    // No reading yet: a click keeps nothing.
    QVERIFY(!dialog.addSpot(0.5, 0.5));
    // The highest in the band over the sweeps since the last spot; what is
    // outside the band does not count.
    dialog.addSweep(sweep(40.0, 70.0));
    dialog.addSweep(sweep(48.0, 70.0));
    dialog.addSweep(sweep(44.0, 70.0));
    QCOMPARE(dialog.heldLevel(), std::optional<double>{48.0});
    QVERIFY(dialog.addSpot(0.25, 0.4));
    QVERIFY(!dialog.heldLevel().has_value());
    dialog.addSweep(sweep(30.0, 70.0));
    QVERIFY(dialog.addSpot(0.75, 0.6));
    QCOMPARE(dialog.map().spots.size(), std::size_t{2});
    QCOMPARE(dialog.map().spots.front().level, 48.0);
    QCOMPARE(changes.size(), 2);

    // Drawn without a photo too, and kept with a session.
    const auto image = reporting::renderNearFieldMap(dialog.map(), 600);
    QCOMPARE(image.width(), 600);
    QVERIFY(reporting::heatColour(48.0, 30.0, 48.0).red() >
            reporting::heatColour(30.0, 30.0, 48.0).red());
    Session session = Session::createNew("test");
    session.nearField = dialog.map();
    session.nearField->photo = {std::byte{1}, std::byte{2}, std::byte{3}};
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY(restored.has_value());
    QCOMPARE(restored->nearField, session.nearField);
}

void WorkflowTest::maxHoldReferencesSurviveResetAndDeviceOnSweeps()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* traces = window.findChild<ui::TracesDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    auto* maximum = window.findChild<QAction*>(QStringLiteral("actionMaxHold"));
    auto* average = window.findChild<QAction*>(QStringLiteral("actionAverage"));
    QVERIFY(instruments && config && traces && plot && live && maximum && average);
    auto* keep = traces->findChild<QPushButton*>(QStringLiteral("keepMaxHold"));
    auto* reset = traces->findChild<QPushButton*>(QStringLiteral("resetMaxHold"));
    QVERIFY(keep && reset);
    QVERIFY(!keep->isEnabled());
    QVERIFY(!reset->isEnabled());

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return live->isEnabled(); }, 10000));
    auto run = config->configuration();
    run.span = FrequencyRange{megahertz(100), megahertz(120)};
    run.phase1Rbw = kilohertz(10);
    config->setConfiguration(run);
    maximum->setChecked(true);
    live->setChecked(true);
    QVERIFY(waitUntil([&] { return keep->isEnabled(); }, 30000));
    reset->click();
    QVERIFY(!keep->isEnabled());

    // Controlled complete sweeps: each bin peaks in a different acquisition.
    const auto acquire = [&window, &run](std::vector<double> levels) {
        Trace trace;
        trace.axis = FrequencyAxis::linear(run.span, 3);
        trace.amplitudes = std::move(levels);
        trace.params = run.phase1SweepParams(run.span);
        return QMetaObject::invokeMethod(&window,
                                         "onTraceAcquired",
                                         Qt::DirectConnection,
                                         Q_ARG(peakemi::TracePtr, makeTracePtr(std::move(trace))));
    };
    QVERIFY(acquire({40.0, 20.0, 30.0}));
    QVERIFY(acquire({10.0, 50.0, 15.0}));
    QVERIFY(keep->isEnabled());
    keep->click();
    const QVector<QPointF> off{
        QPointF{100000000.0, 40.0}, QPointF{110000000.0, 50.0}, QPointF{120000000.0, 30.0}};
    QCOMPARE(traces->overlaySeries().size(), 1);
    QCOMPARE(traces->overlaySeries().front().points, off);
    QVERIFY(traces->overlaySeries().front().label.startsWith(QStringLiteral("Max hold reference")));
    QVERIFY(live->isChecked());

    // Reset starts a fresh device-on maximum without changing the off reference.
    reset->click();
    QVERIFY(!keep->isEnabled());
    QVERIFY(!reset->isEnabled());
    QVERIFY(!plot->seriesIds().contains(QStringLiteral("trace:maxhold")));
    QVERIFY(maximum->isChecked());
    QVERIFY(acquire({5.0, 10.0, 15.0}));
    QVERIFY(acquire({8.0, 6.0, 25.0}));
    keep->click();
    const auto references = traces->overlaySeries();
    QCOMPARE(references.size(), 2);
    QCOMPARE(references.front().points, off);
    QCOMPARE(references.back().points,
             (QVector<QPointF>{QPointF{100000000.0, 8.0},
                               QPointF{110000000.0, 10.0},
                               QPointF{120000000.0, 25.0}}));

    // Hiding Live also hides the previous sweep and stays effective on new data.
    // The acquisition and max hold still run, and the references remain intact.
    auto* showLive = traces->findChild<QCheckBox*>(QStringLiteral("showLiveTrace"));
    QVERIFY(showLive && showLive->isChecked());
    const QSize imageSize{1200, 800};
    showLive->setChecked(false);
    const auto hidden = plot->renderToImage(imageSize);
    QVERIFY(acquire({1.0, 2.0, 3.0}));
    QCOMPARE(plot->renderToImage(imageSize), hidden);
    QVERIFY(live->isChecked());
    QVERIFY(keep->isEnabled());
    QCOMPARE(traces->overlaySeries().front().points, off);
    showLive->setChecked(true);
    QVERIFY(plot->renderToImage(imageSize) != hidden);
    QCOMPARE(plot->measuredAmplitudeAt(110000000.0), 2.0);
    QVERIFY(acquire({8.0, 6.0, 25.0}));

    // Comparison transforms both curves without resetting the on measurement.
    auto* list = traces->findChild<QListWidget*>(QStringLiteral("referenceTraces"));
    auto* difference = traces->findChild<QPushButton*>(QStringLiteral("liveDifference"));
    QVERIFY(list && difference);
    list->setCurrentRow(0);
    difference->click();
    QVERIFY(difference->isChecked());
    QVERIFY(keep->isEnabled());
    QVERIFY(plot->seriesIds().contains(QStringLiteral("trace:maxhold")));
    QCOMPARE(plot->measuredAmplitudeAt(110000000.0), -44.0);
    QVERIFY(acquire({6.0, 7.0, 20.0}));
    QCOMPARE(plot->measuredAmplitudeAt(110000000.0), -43.0);
    // Raw 8/10/25 on the delta axis would force the top above 25.
    plot->resize(1200, 900);
    plot->autoScale();
    QVERIFY(plot->view().bottom() < 25.0);
    keep->click();
    QCOMPARE(traces->overlaySeries().back().points, references.back().points);
    difference->click();
    QVERIFY(keep->isEnabled());
    QCOMPARE(plot->measuredAmplitudeAt(110000000.0), 7.0);
    QCOMPARE(traces->overlaySeries().front().points, off);

    // A minimum/average must never be offered as a max-hold snapshot.
    average->setChecked(true);
    QVERIFY(acquire({1.0, 2.0, 3.0}));
    QVERIFY(!keep->isEnabled());
    maximum->setChecked(true);
    QVERIFY(!keep->isEnabled());
    QVERIFY(acquire({2.0, 3.0, 4.0}));
    QVERIFY(keep->isEnabled());
    live->setChecked(false);
    QVERIFY(waitUntil(
        [&] { return window.findChild<QAction*>(QStringLiteral("actionStartRun"))->isEnabled(); },
        30000));
    QVERIFY(keep->isEnabled());
    QCOMPARE(traces->referenceCount(), 3);
}

void WorkflowTest::liveIsShownAgainstAReference()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    auto* traces = window.findChild<ui::TracesDock*>();
    QVERIFY(instruments != nullptr && config != nullptr && plot != nullptr && start != nullptr &&
            live != nullptr && traces != nullptr);
    traces->show();
    traces->raise();
    auto* list = traces->findChild<QListWidget*>(QStringLiteral("referenceTraces"));
    auto* remove = traces->findChild<QPushButton*>(QStringLiteral("removeReference"));
    auto* difference = traces->findChild<QPushButton*>(QStringLiteral("liveDifference"));
    QPushButton* keep = nullptr;
    for (auto* button : traces->findChildren<QPushButton*>()) {
        if (button->text() == QStringLiteral("Keep current")) {
            keep = button;
        }
    }
    QVERIFY(list != nullptr && remove != nullptr && difference != nullptr && keep != nullptr);

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return start->isEnabled() && live->isEnabled(); }, 10000));
    auto run = config->configuration();
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    run.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    run.dwellTime = std::chrono::milliseconds{20};
    config->setConfiguration(run);

    const auto hasLimit = [plot] {
        const auto ids = plot->seriesIds();
        return std::any_of(ids.cbegin(), ids.cend(), [](const QString& id) {
            return id.startsWith(QStringLiteral("limit:"));
        });
    };
    live->setChecked(true);
    QVERIFY(
        waitUntil([&] { return plot->seriesIds().contains(QStringLiteral("trace:live")); }, 30000));
    // Two references kept from Live, while it sweeps on.
    QVERIFY(waitUntil([&] { return keep->isEnabled(); }, 30000));
    keep->click();
    QTest::qWait(50);
    keep->click();
    QCOMPARE(traces->referenceCount(), 2);
    QCOMPARE(plot->overlayIds().size(), 2);

    // Live shown against the first: a zero line, the limit and the other
    // reference out of sight.
    // A limit chosen in the bar, drawn over the sweep.
    auto* limit = window.findChild<QComboBox*>(QStringLiteral("benchLimit"));
    QVERIFY(limit != nullptr);
    const int radiated = limit->findText(QStringLiteral("CISPR 32 Class B radiated 10 m (QP)"));
    QVERIFY(radiated >= 0);
    limit->setCurrentIndex(radiated);
    emit limit->activated(radiated);
    QVERIFY(hasLimit());
    list->setCurrentRow(0);
    QVERIFY(difference->isEnabled());
    difference->click();
    QVERIFY(difference->isChecked());
    QVERIFY(plot->seriesIds().contains(QStringLiteral("difference:zero")));
    QVERIFY(plot->overlayIds().isEmpty());
    QVERIFY(!hasLimit());
    QVERIFY(list->item(0)->text().endsWith(QStringLiteral("(Δ)")));
    QVERIFY(
        waitUntil([&] { return plot->seriesIds().contains(QStringLiteral("trace:live")); }, 30000));

    // Back to Live as measured.
    difference->click();
    QVERIFY(!difference->isChecked());
    QVERIFY(!plot->seriesIds().contains(QStringLiteral("difference:zero")));
    QCOMPARE(plot->overlayIds().size(), 2);
    QVERIFY(hasLimit());

    // A reference picked by hand and removed, while Live sweeps on.
    const QRect first = list->visualItemRect(list->item(0));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, first.center());
    QTest::qWait(300);
    QCOMPARE(list->selectedItems().size(), 1);
    QVERIFY(remove->isEnabled());
    QTest::mouseClick(remove, Qt::LeftButton);
    QCOMPARE(traces->referenceCount(), 1);
    QCOMPARE(plot->overlayIds().size(), 1);

    // The one Live is shown against, removed: Live as measured again.
    list->setCurrentRow(0);
    difference->click();
    QVERIFY(plot->seriesIds().contains(QStringLiteral("difference:zero")));
    list->setCurrentRow(0);
    remove->click();
    QCOMPARE(traces->referenceCount(), 0);
    QVERIFY(!plot->seriesIds().contains(QStringLiteral("difference:zero")));
    QVERIFY(!difference->isChecked());

    live->setChecked(false);
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 30000));
}

void WorkflowTest::liveSurvivesZoomingAndButtons()
{
    // Live running while the operator zooms, pans and presses buttons as fast
    // as they come: the window must never stop answering.
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    ui::MainWindow window;
    window.resize(1400, 900);
    window.show();
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* config = window.findChild<ui::RunConfigDock*>();
    auto* plot = window.findChild<ui::PainterPlotBackend*>();
    auto* live = window.findChild<QAction*>(QStringLiteral("actionLive"));
    auto* start = window.findChild<QAction*>(QStringLiteral("actionStartRun"));
    QVERIFY(instruments != nullptr && config != nullptr && plot != nullptr && live != nullptr);
    QList<QAction*> buttons;
    for (const auto* name : {"actionMaxHold", "actionMinHold", "actionAverage", "actionFollowZoom"})
    {
        auto* action = window.findChild<QAction*>(QString::fromLatin1(name));
        QVERIFY2(action != nullptr, name);
        buttons.append(action);
    }
    auto* wholeSpan = window.findChild<QToolButton*>(QStringLiteral("liveZoomWholeSpan"));
    QVERIFY(wholeSpan != nullptr);

    auto run = config->configuration();
    run.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    run.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)"),
                  *builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    config->setConfiguration(run);
    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(waitUntil([&] { return live->isEnabled(); }, 10000));
    live->setChecked(true);
    QVERIFY(
        waitUntil([&] { return plot->seriesIds().contains(QStringLiteral("trace:live")); }, 30000));

    std::mt19937 random{20261130U};
    const auto pick = [&random](int count) {
        return std::uniform_int_distribution<int>{0, count - 1}(random);
    };
    const QList<int> keys{Qt::Key_Plus, Qt::Key_Minus, Qt::Key_Left, Qt::Key_Right, Qt::Key_Home};
    qint64 longest = 0;
    QElapsedTimer total;
    total.start();
    int step = 0;
    while (total.elapsed() < 10000) {
        QElapsedTimer one;
        one.start();
        switch (pick(7)) {
            case 0: {
                const double x = 60 + pick(900);
                const double w = 2 + pick(300);
                plot->zoomTo(QRectF{x, 40.0, w, 400.0});
                break;
            }
            case 1:
            case 2:
                QTest::keyClick(plot,
                                static_cast<Qt::Key>(keys[pick(static_cast<int>(keys.size()))]));
                break;
            case 3:
                buttons[pick(static_cast<int>(buttons.size()))]->trigger();
                break;
            case 4:
                if (wholeSpan->isVisible()) {
                    wholeSpan->click();
                }
                break;
            case 5: {
                QWheelEvent wheel{QPointF{400.0 + pick(400), 300.0},
                                  plot->mapToGlobal(QPointF{400.0, 300.0}),
                                  QPoint{},
                                  QPoint{0, pick(2) == 0 ? 120 : -120},
                                  Qt::NoButton,
                                  Qt::NoModifier,
                                  Qt::NoScrollPhase,
                                  false};
                QApplication::sendEvent(plot, &wheel);
                break;
            }
            default:
                if (pick(10) == 0) {
                    live->trigger(); // stop, and the next time start again
                }
                break;
        }
        QTest::qWait(pick(60));
        longest = std::max(longest, one.elapsed());
        QVERIFY2(one.elapsed() < 3000,
                 qPrintable(QStringLiteral("step %1 took %2 ms").arg(step).arg(one.elapsed())));
        ++step;
    }
    qInfo() << "steps" << step << "longest" << longest << "ms";
    if (live->isChecked()) {
        live->setChecked(false);
    }
    QVERIFY(waitUntil([&] { return start->isEnabled(); }, 30000));
}

void WorkflowTest::aDeepZoomDrawsQuickly()
{
    // Zoomed in to the narrowest span on a dashed limit line from 30 MHz to
    // 1 GHz -- an average limit -- and a trace: the window hung, drawing a line
    // millions of pixels long dash by dash.
    ui::PainterPlotBackend plot;
    plot.resize(1200, 700);
    plot.setLogarithmicFrequency(false);
    ui::PlotSeries limit;
    limit.id = QStringLiteral("limit:average");
    limit.role = ui::PlotRole::LimitAverage;
    limit.style = ui::PlotStyle::Dashed;
    limit.marginBandDb = 6.0;
    limit.points = {
        QPointF{30e6, 30.0}, QPointF{230e6, 30.0}, QPointF{230e6, 37.0}, QPointF{1e9, 37.0}};
    plot.setSeries(limit);
    ui::PlotSeries trace;
    trace.id = QStringLiteral("trace:live");
    trace.role = ui::PlotRole::Trace;
    for (int i = 0; i < 4001; ++i) {
        trace.points.append(QPointF{30e6 + i * 242.5e3, 20.0 + (i % 7)});
    }
    plot.setSeries(trace);

    for (const bool logarithmic : {false, true}) {
        plot.setLogarithmicFrequency(logarithmic);
        plot.setFrequencyRange(FrequencyRange{Hertz{500'000'000}, Hertz{500'001'000}});
        QElapsedTimer timer;
        timer.start();
        const auto image = plot.renderToImage(QSize{1200, 700});
        QVERIFY(!image.isNull());
        QVERIFY2(timer.elapsed() < 2000, qPrintable(QString::number(timer.elapsed())));
    }
}

void WorkflowTest::aZoomedTraceStaysOneLine()
{
    ui::PainterPlotBackend plot;
    plot.resize(1200, 600);
    plot.setLogarithmicFrequency(false);
    plot.setDisplayScheme(ui::Scheme::Light);
    // A long scan: 4001 points over 150 kHz - 30 MHz, a floor of 10 dBuV and
    // a narrow peak of 60 dBuV at 5 MHz.
    ui::PlotSeries trace;
    trace.id = QStringLiteral("trace:live");
    trace.role = ui::PlotRole::Trace;
    trace.colour = QColor{0x1A, 0x73, 0xE8};
    trace.width = 1.0;
    for (int i = 0; i <= 4000; ++i) {
        const double frequency = 150e3 + i * (30e6 - 150e3) / 4000.0;
        trace.points.append(QPointF{frequency, std::abs(frequency - 5e6) < 4e3 ? 60.0 : 10.0});
    }
    plot.setSeries(trace);
    plot.setAmplitudeRange(0.0, 80.0);
    // Zoomed to 4 - 6 MHz: some 270 points across 1100 or so columns.
    plot.setFrequencyRange(FrequencyRange{megahertz(4), megahertz(6)});
    const QImage image = plot.renderToImage(QSize{1200, 600});
    const auto isTrace = [](QRgb pixel) {
        return qBlue(pixel) > 150 && qRed(pixel) < 120 && qGreen(pixel) < 170;
    };
    const int left = static_cast<int>(plot.pixelFor(4.01e6, 0.0).x());
    const int right = static_cast<int>(plot.pixelFor(5.99e6, 0.0).x());
    const int top = static_cast<int>(plot.pixelFor(4e6, 80.0).y());
    const int bottom = static_cast<int>(plot.pixelFor(4e6, 0.0).y());
    int gaps = 0;
    for (int x = left; x <= right; ++x) {
        bool found = false;
        for (int y = top; y <= bottom && !found; ++y) {
            found = isTrace(image.pixel(x, y));
        }
        gaps += found ? 0 : 1;
    }
    // Every column of the view has the line in it: no breaks.
    QCOMPARE(gaps, 0);
    // And the peak reaches its level, not lost between columns.
    const int peakX = static_cast<int>(plot.pixelFor(5e6, 0.0).x());
    const int peakY = static_cast<int>(plot.pixelFor(5e6, 58.0).y());
    bool peak = false;
    for (int x = peakX - 2; x <= peakX + 2 && !peak; ++x) {
        for (int y = peakY - 3; y <= peakY + 3 && !peak; ++y) {
            peak = isTrace(image.pixel(x, y));
        }
    }
    QVERIFY(peak);
}

void WorkflowTest::aScriptRunsAMeasurement()
{
    QSettings{}.remove(QStringLiteral("bench/setupId"));
    QSettings{}.remove(QStringLiteral("scripting/enabled"));
    QSettings{}.setValue(QStringLiteral("scripting/port"), 0); // any free port
    ui::MainWindow window;
    auto* instruments = window.findChild<ui::InstrumentDock*>();
    auto* scripting = window.findChild<QAction*>(QStringLiteral("actionScripting"));
    auto* server = window.findChild<ui::ScriptServer*>();
    QVERIFY(instruments != nullptr && scripting != nullptr && server != nullptr);
    QVERIFY(!server->isListening()); // off until switched on
    scripting->setChecked(true);
    QVERIFY(server->isListening());

    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, server->port());
    QVERIFY(socket.waitForConnected(5000));
    const auto ask = [&socket](const QString& command) {
        socket.write(command.toUtf8() + '\n');
        socket.flush();
        QString reply;
        [[maybe_unused]] const bool answered = waitUntil(
            [&] {
                if (socket.canReadLine()) {
                    reply = QString::fromUtf8(socket.readLine()).trimmed();
                    return true;
                }
                socket.waitForReadyRead(10);
                return false;
            },
            10000);
        return reply;
    };

    QVERIFY(ask(QStringLiteral("*IDN?")).startsWith(QStringLiteral("PeakEmi,")));
    QCOMPARE(ask(QStringLiteral("CONNECTED?")), QStringLiteral("0"));
    QVERIFY(ask(QStringLiteral("RUN")).startsWith(QStringLiteral("ERR")));
    QVERIFY(ask(QStringLiteral("NONSENSE")).startsWith(QStringLiteral("ERR")));

    const TransportDescriptor simulated{.kind = TransportKind::Simulated,
                                        .address = "simulated",
                                        .port = 0,
                                        .baudRate = 0,
                                        .terminator = "\n",
                                        .defaultTimeout = std::chrono::milliseconds{1000}};
    emit instruments->connectRequested(simulated, QString{});
    QVERIFY(
        waitUntil([&] { return ask(QStringLiteral("CONNECTED?")) == QLatin1String("1"); }, 10000));
    QCOMPARE(ask(QStringLiteral("LIMIT CISPR 32 Class B radiated 10 m (QP)")),
             QStringLiteral("OK"));
    QCOMPARE(ask(QStringLiteral("SPAN 30000000,1000000000")), QStringLiteral("OK"));
    QCOMPARE(ask(QStringLiteral("SPAN?")), QStringLiteral("30000000,1000000000"));
    QCOMPARE(ask(QStringLiteral("LIMIT?")), QStringLiteral("CISPR 32 Class B radiated 10 m (QP)"));
    QCOMPARE(ask(QStringLiteral("RUN")), QStringLiteral("OK"));
    QVERIFY(
        waitUntil([&] { return ask(QStringLiteral("STATE?")) == QLatin1String("IDLE"); }, 90000));
    QCOMPARE(ask(QStringLiteral("VERDICT?")),
             QStringLiteral("FAIL")); // the simulator fails class B
    QVERIFY(ask(QStringLiteral("WORST?")).contains(QLatin1Char(',')));
    const auto results = QJsonDocument::fromJson(ask(QStringLiteral("RESULTS?")).toUtf8());
    QVERIFY(results.isArray() && !results.array().isEmpty());

    QCOMPARE(ask(QStringLiteral("SPAN 100000000,120000000")), QStringLiteral("OK"));
    QVERIFY(ask(QStringLiteral("CAPTURE 0")).startsWith(QStringLiteral("ERR")));
    QVERIFY(ask(QStringLiteral("CAPTURE KEEP too early")).startsWith(QStringLiteral("ERR")));
    const auto captureStatus = [&ask] {
        return QJsonDocument::fromJson(ask(QStringLiteral("CAPTURE?")).toUtf8()).object();
    };
    QCOMPARE(ask(QStringLiteral("CAPTURE 2")), QStringLiteral("OK"));
    QVERIFY(waitUntil(
        [&] {
            return captureStatus().value(QStringLiteral("state")).toString() ==
                   QLatin1String("complete");
        },
        30000));
    const auto off = captureStatus();
    QCOMPARE(off.value(QStringLiteral("completed_sweeps")).toInt(), 2);
    QVERIFY(off.value(QStringLiteral("levels")).toArray().size() > 2);
    QCOMPARE(ask(QStringLiteral("CAPTURE KEEP DUT off max hold")), QStringLiteral("OK"));
    auto* traces = window.findChild<ui::TracesDock*>();
    QVERIFY(traces);
    const auto baseline = traces->overlaySeries().back().points;
    QTemporaryDir captureDirectory;
    QVERIFY(captureDirectory.isValid());
    const auto csvPath = captureDirectory.filePath(QStringLiteral("off.csv"));
    QCOMPARE(ask(QStringLiteral("CAPTURE CSV ") + csvPath), QStringLiteral("OK"));
    QVERIFY(QFileInfo::exists(csvPath));
    QCOMPARE(ask(QStringLiteral("CAPTURE 2")), QStringLiteral("OK"));
    QVERIFY(waitUntil(
        [&] {
            return captureStatus().value(QStringLiteral("state")).toString() ==
                   QLatin1String("complete");
        },
        30000));
    const auto on = captureStatus();
    QCOMPARE(on.value(QStringLiteral("completed_sweeps")).toInt(), 2);
    QCOMPARE(on.value(QStringLiteral("frequency_hz")), off.value(QStringLiteral("frequency_hz")));
    QCOMPARE(on.value(QStringLiteral("config")), off.value(QStringLiteral("config")));
    QCOMPARE(traces->overlaySeries().back().points, baseline);
    QCOMPARE(ask(QStringLiteral("CAPTURE KEEP DUT on max hold")), QStringLiteral("OK"));
    QCOMPARE(traces->referenceCount(), 2);
    // Publish a known comparison through the actual scripting connection.
    auto* resultsDock = window.findChild<ui::ResultsDock*>();
    QVERIFY(resultsDock);
    const auto verifiedBefore = resultsDock->points();
    auto offFile = off;
    auto onFile = on;
    QJsonArray offLevels;
    QJsonArray onLevels;
    const int bins = static_cast<int>(off.value(QStringLiteral("levels")).toArray().size());
    for (int bin = 0; bin < bins; ++bin) {
        offLevels.append(20.0);
        onLevels.append(bin == bins / 2 ? 34.0 : 20.0);
    }
    offFile.insert(QStringLiteral("levels"), offLevels);
    onFile.insert(QStringLiteral("levels"), onLevels);
    const auto writeCapture = [&captureDirectory](const QString& name, const QJsonObject& object) {
        QFile file{captureDirectory.filePath(name)};
        if (!file.open(QIODevice::WriteOnly))
            return false;
        return file.write(QJsonDocument{object}.toJson(QJsonDocument::Compact)) > 0;
    };
    QVERIFY(writeCapture(QStringLiteral("dut-off.json"), offFile));
    QVERIFY(writeCapture(QStringLiteral("dut-on.json"), onFile));
    QCOMPARE(ask(QStringLiteral("COMPARISON LOAD ") + captureDirectory.path()),
             QStringLiteral("OK"));
    auto* comparison =
        resultsDock->findChild<QTableWidget*>(QStringLiteral("dutComparisonResults"));
    auto* measure = resultsDock->findChild<QPushButton*>(QStringLiteral("measureComparisonPeaks"));
    QVERIFY(comparison && measure);
    QCOMPARE(comparison->rowCount(), 1);
    QCOMPARE(comparison->item(0, 3)->data(Qt::EditRole).toDouble(), 14.0);
    QCOMPARE(resultsDock->points().size(), verifiedBefore.size());
    QCOMPARE(traces->referenceCount(), 2); // importing upserts, without duplicate traces
    QVERIFY(traces->differenceReference().has_value());
#ifdef Q_OS_WIN
    auto* templateAction =
        window.findChild<QAction*>(QStringLiteral("actionDutComparisonTemplate"));
    QVERIFY(templateAction && templateAction->isEnabled());
    bool templateOpened = false;
    QTimer::singleShot(0, &window, [&templateOpened] {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            templateOpened = dialog->objectName() == QLatin1String("dutComparisonTemplate");
            auto* automatic =
                dialog->findChild<QCheckBox*>(QStringLiteral("autoVerifyComparisonPeaks"));
            templateOpened = templateOpened && automatic && automatic->isChecked();
            dialog->reject();
        }
    });
    templateAction->trigger();
    QVERIFY(templateOpened);
#endif
    // Invalid imports leave the accepted UI comparison untouched.
    onFile.insert(QStringLiteral("unit"), QStringLiteral("dBm"));
    QVERIFY(writeCapture(QStringLiteral("dut-on.json"), onFile));
    QVERIFY(ask(QStringLiteral("COMPARISON LOAD ") + captureDirectory.path())
                .startsWith(QStringLiteral("ERR")));
    QCOMPARE(comparison->rowCount(), 1);
    onFile.insert(QStringLiteral("unit"), offFile.value(QStringLiteral("unit")));
    QVERIFY(writeCapture(QStringLiteral("dut-on.json"), onFile));
    // Quasi-peak and average at one frequency must both survive remeasurement.
    auto* runConfig = window.findChild<ui::RunConfigDock*>();
    QVERIFY(runConfig);
    auto verification = runConfig->configuration();
    LimitLine qp;
    qp.name = "Test QP";
    qp.standard = "Test fixture";
    qp.unit = AmplitudeUnit::dBuV;
    qp.detector = Detector::QuasiPeak;
    qp.points = {{megahertz(100), 50.0}, {megahertz(120), 50.0}};
    auto av = qp;
    av.name = "Test AV";
    av.detector = Detector::Average;
    verification.limits = {qp, av};
    verification.dwellTime = std::chrono::milliseconds{20};
    verification.verificationDetector = Detector::QuasiPeak;
    runConfig->setConfiguration(verification);
    QVERIFY(measure->isEnabled());
    QCOMPARE(ask(QStringLiteral("COMPARISON CHECK")), QStringLiteral("OK"));
    QCOMPARE(ask(QStringLiteral("COMPARISON VERIFY")), QStringLiteral("OK"));
    QVERIFY(!traces->differenceReference().has_value());
    QVERIFY(
        waitUntil([&] { return ask(QStringLiteral("STATE?")) == QLatin1String("IDLE"); }, 30000));
    const auto verificationStatus =
        QJsonDocument::fromJson(ask(QStringLiteral("COMPARISON VERIFY?")).toUtf8()).object();
    QCOMPARE(verificationStatus.value(QStringLiteral("state")).toString(),
             QStringLiteral("complete"));
    QCOMPARE(verificationStatus.value(QStringLiteral("completed_points")).toInt(), 2);
    QCOMPARE(verificationStatus.value(QStringLiteral("target_points")).toInt(), 2);
    QCOMPARE(resultsDock->points().size(), 2U);
    const auto frequency = hertz(comparison->item(0, 0)->data(Qt::UserRole).toLongLong());
    bool measuredQp = false;
    bool measuredAv = false;
    for (const auto& point : resultsDock->points()) {
        if (std::abs((point.frequency - frequency).value()) > kilohertz(100).value())
            continue;
        measuredQp |= point.detector == Detector::QuasiPeak;
        measuredAv |= point.detector == Detector::Average;
    }
    QVERIFY(measuredQp && measuredAv);
    const auto saved = captureDirectory.filePath(QStringLiteral("comparison.session.json"));
    QCOMPARE(ask(QStringLiteral("SAVE ") + saved), QStringLiteral("OK"));
    ui::MainWindow restoredComparison;
    restoredComparison.openSessionFile(saved);
    auto* restoredRows =
        restoredComparison.findChild<QTableWidget*>(QStringLiteral("dutComparisonResults"));
    QVERIFY(restoredRows && restoredRows->rowCount() > 0);
    auto noChange = offFile;
    QVERIFY(writeCapture(QStringLiteral("dut-on.json"), noChange));
    verification.limits.clear();
    runConfig->setConfiguration(verification);
    QCOMPARE(ask(QStringLiteral("COMPARISON LOAD ") + captureDirectory.path()),
             QStringLiteral("OK"));
    QCOMPARE(ask(QStringLiteral("COMPARISON VERIFY")), QStringLiteral("OK"));
    const auto skipped =
        QJsonDocument::fromJson(ask(QStringLiteral("COMPARISON VERIFY?")).toUtf8()).object();
    QCOMPARE(skipped.value(QStringLiteral("state")).toString(), QStringLiteral("skipped"));
    QCOMPARE(resultsDock->points().size(), 0U);
    QCOMPARE(ask(QStringLiteral("CAPTURE 1000")), QStringLiteral("OK"));
    QCOMPARE(ask(QStringLiteral("ABORT")), QStringLiteral("OK"));
    QVERIFY(
        waitUntil([&] { return ask(QStringLiteral("STATE?")) == QLatin1String("IDLE"); }, 30000));
    QCOMPARE(captureStatus().value(QStringLiteral("state")).toString(), QStringLiteral("error"));
    QVERIFY(ask(QStringLiteral("CAPTURE KEEP incomplete")).startsWith(QStringLiteral("ERR")));

    scripting->setChecked(false);
    QVERIFY(!server->isListening());
    QSettings{}.remove(QStringLiteral("scripting/port"));
    QSettings{}.remove(QStringLiteral("scripting/enabled"));
}

QTEST_MAIN(WorkflowTest)
#include "WorkflowTest.moc"
