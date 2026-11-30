#include "TestSupport.h"

#include <peakemi/core/CisprBands.h>
#include <peakemi/core/LimitCatalogue.h>
#include <peakemi/core/MeasurementEngine.h>
#include <peakemi/core/SessionSerializer.h>
#include <peakemi/core/Transmission.h>
#include <peakemi/drivers/SimulatedDriver.h>
#include <peakemi/reporting/CsvExporter.h>

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>
#include <cmath>
#include <memory>

using namespace peakemi;

namespace {

/// A run configuration that finishes quickly but exercises both phases.
[[nodiscard]] RunConfiguration makeConfiguration()
{
    RunConfiguration config;
    config.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    config.phase1Points = 4001;
    config.phase1Detector = Detector::Peak;
    config.phase1Rbw = kilohertz(120);
    config.refLevel = decibel(80.0);

    config.peaks.marginThresholdDb = 6.0;
    config.peaks.prominenceDb = 3.0;
    config.peaks.minimumSpacing = megahertz(5);
    config.peaks.maximumCount = 5;

    config.verificationDetector = Detector::QuasiPeak;
    config.dwellTime = std::chrono::milliseconds{50};
    config.verificationSpan = kilohertz(400);
    config.verificationPoints = 201;
    config.marginalThresholdDb = 6.0;
    config.autosave = false;

    // Class B radiated at 10 m, with an antenna factor that lifts the simulated
    // emitters over the limit — a bench setup that fails, which is the case
    // worth testing end to end.
    config.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};

    CorrectionTable antenna;
    antenna.name = "biconilog";
    antenna.kind = CorrectionKind::AntennaFactor;
    antenna.points = {{megahertz(30), 12.0}, {gigahertz(1.0), 24.0}};
    config.corrections = {antenna};
    return config;
}

[[nodiscard]] std::shared_ptr<drivers::SimulatedDriver> makeDriver()
{
    auto driver = std::make_shared<drivers::SimulatedDriver>();
    [[maybe_unused]] const auto opened = driver->open(nullptr);
    return driver;
}

} // namespace

/// End-to-end run of the two-phase loop against the simulated driver, headless
/// (NFR-QUA-3). No hardware, no network, no GUI.
class EngineRunTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void completeRunProducesVerifiedPoints();
    void runWithoutDriverFails();
    void invalidConfigurationFails();
    void abortStopsTheRunAndKeepsPartialResults();
    void pauseAndResumeSurviveARun();
    void autosaveWritesAfterEveryPoint();
    void callerSuppliedRunIdIsKept();
    void multiPassKeepsTheWorstCase();
    void resultsExportToCsv();
    void startAndStopCommandsBracketTheRun();
    void eachBandSwitchesItsOwnRelays();
    void liveSweepsUntilStopped();
    void liveFollowsANewSpan();
    void aSweepAtTheReferenceLevelIsReported();
    void aCableIsMeasuredWithTheTrackingGenerator();
    void stopCommandsRunAfterAnAbort();
    void stopCommandsRunAfterAFailure();
    void aFailingStartCommandStopsTheRun();
    void commandsNeedSomethingToSendThem();
};

void EngineRunTest::initTestCase()
{
    registerMetaTypes();
}

void EngineRunTest::completeRunProducesVerifiedPoints()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());
    engine.setConfiguration(makeConfiguration());

    QSignalSpy traces{&engine, &MeasurementEngine::traceAcquired};
    QSignalSpy peaks{&engine, &MeasurementEngine::peaksFlagged};
    QSignalSpy points{&engine, &MeasurementEngine::pointMeasured};
    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    QSignalSpy failed{&engine, &MeasurementEngine::runFailed};

    engine.start();

    QCOMPARE(failed.count(), 0);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(engine.phase(), MeasurementEngine::Phase::Finished);
    QCOMPARE(traces.count(), 1);
    QCOMPARE(peaks.count(), 1);
    QVERIFY(points.count() > 0);

    const auto session = finished.front().front().value<Session>();
    QCOMPARE(static_cast<int>(session.results.size()), points.count());
    QVERIFY(!session.traces.empty());
    QVERIFY(session.traces.front().corrected);
    QCOMPARE(session.traces.front().unit, AmplitudeUnit::dBuV_per_m);

    for (const auto& point : session.results) {
        // Full provenance is the point of Phase 2 (FR-RUN-4).
        QCOMPARE(point.detector, Detector::QuasiPeak);
        QCOMPARE(point.rbw, mandatedResolutionBandwidth(point.frequency));
        QCOMPARE(point.dwell, std::chrono::milliseconds{50});
        QCOMPARE(point.unit, AmplitudeUnit::dBuV_per_m);
        QVERIFY(!point.corrections.empty());
        QVERIFY(!point.limitName.empty());
        QVERIFY(point.verdict != Verdict::Unknown);
        QVERIFY(point.instrument.model == std::string{"Simulated Analyzer"});
        QVERIFY(std::isfinite(point.marginDb));
        // The corrected level is the raw reading plus the antenna factor.
        QVERIFY(point.correctedAmplitude > point.rawAmplitude);
    }

    // The simulated bench is designed to fail class B: at least one point does.
    QCOMPARE(session.overallVerdict(), Verdict::Fail);
    QVERIFY(session.worstResult().has_value());
}

void EngineRunTest::runWithoutDriverFails()
{
    MeasurementEngine engine;
    engine.setConfiguration(makeConfiguration());

    QSignalSpy failed{&engine, &MeasurementEngine::runFailed};
    engine.start();

    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.front().front().value<Error>().code, ErrorCode::NotConnected);
    QCOMPARE(engine.phase(), MeasurementEngine::Phase::Failed);
    QVERIFY(!engine.isRunning());
}

void EngineRunTest::invalidConfigurationFails()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());

    auto config = makeConfiguration();
    config.span = FrequencyRange{gigahertz(1.0), megahertz(30)};
    engine.setConfiguration(config);

    QSignalSpy failed{&engine, &MeasurementEngine::runFailed};
    engine.start();

    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.front().front().value<Error>().code, ErrorCode::InvalidConfiguration);
}

void EngineRunTest::abortStopsTheRunAndKeepsPartialResults()
{
    auto driver = makeDriver();
    auto simulatedConfig = driver->config();
    simulatedConfig.timeScale = 1.0; // make the dwell take real time
    driver->setConfig(simulatedConfig);

    MeasurementEngine engine;
    engine.setDriver(driver);
    auto config = makeConfiguration();
    config.dwellTime = std::chrono::milliseconds{400};
    engine.setConfiguration(config);

    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    QSignalSpy points{&engine, &MeasurementEngine::pointMeasured};

    // Abort from another thread while the engine is dwelling, which is exactly
    // how the GUI thread's abort button behaves (FR-RUN-5, FR-THR-3). The
    // trigger is the first verified point rather than a sleep: a loaded machine
    // must not decide whether this test exercises an abort mid-run or an abort
    // after the run already finished.
    std::atomic_int measured{0};
    connect(&engine, &MeasurementEngine::pointMeasured, &engine, [&measured] {
        measured.fetch_add(1);
    });

    auto* aborter = QThread::create([&engine, &measured] {
        while (measured.load() == 0 && engine.isRunning()) {
            QThread::msleep(5);
        }
        engine.requestAbort();
    });
    aborter->start();

    engine.start();
    aborter->wait();
    delete aborter;

    QCOMPARE(engine.phase(), MeasurementEngine::Phase::Aborted);
    QCOMPARE(finished.count(), 1);
    const auto session = finished.front().front().value<Session>();
    QVERIFY(session.results.size() < 5U); // stopped before finishing every peak
    QCOMPARE(static_cast<int>(session.results.size()), points.count());
    QVERIFY(!engine.isRunning());
}

void EngineRunTest::pauseAndResumeSurviveARun()
{
    auto driver = makeDriver();
    auto simulatedConfig = driver->config();
    simulatedConfig.timeScale = 1.0;
    driver->setConfig(simulatedConfig);

    MeasurementEngine engine;
    engine.setDriver(driver);
    auto config = makeConfiguration();
    config.dwellTime = std::chrono::milliseconds{200};
    config.peaks.maximumCount = 3;
    engine.setConfiguration(config);

    QSignalSpy phases{&engine, &MeasurementEngine::phaseChanged};
    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};

    // The helper thread must never assert: QVERIFY returns from the enclosing
    // function on failure, and a return here would leave the engine parked on
    // its condition variable with nobody left to resume it -- a hang, not a
    // failed test. It records what it saw and always resumes; the assertions
    // happen on the test thread afterwards.
    std::atomic_bool reachedPaused{false};
    auto* controller = QThread::create([&engine, &reachedPaused] {
        while (!engine.isRunning()) {
            QThread::msleep(5);
        }
        engine.requestPause();

        // The engine parks at its next checkpoint, which is one dwell away at
        // most. Wait generously: this is about ordering, not about speed.
        constexpr int PollIntervalMs = 10;
        constexpr int MaximumWaitMs = 10000;
        for (int waited = 0; waited < MaximumWaitMs; waited += PollIntervalMs) {
            if (engine.phase() == MeasurementEngine::Phase::Paused) {
                reachedPaused.store(true);
                break;
            }
            if (!engine.isRunning()) {
                break; // the run ended before the pause could take effect
            }
            QThread::msleep(PollIntervalMs);
        }
        engine.requestResume();
    });
    controller->start();

    engine.start();
    controller->wait();
    delete controller;

    QVERIFY2(reachedPaused.load(), "the engine never reported the paused phase");
    QCOMPARE(engine.phase(), MeasurementEngine::Phase::Finished);
    QCOMPARE(finished.count(), 1);

    bool sawPaused = false;
    for (const auto& phase : phases) {
        sawPaused = sawPaused || phase.front().value<MeasurementEngine::Phase>() ==
                                     MeasurementEngine::Phase::Paused;
    }
    QVERIFY(sawPaused);
}

void EngineRunTest::autosaveWritesAfterEveryPoint()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("autosave.json"));

    MeasurementEngine engine;
    engine.setDriver(makeDriver());
    auto config = makeConfiguration();
    config.autosave = true;
    config.autosavePath = path.toStdString();
    engine.setConfiguration(config);

    engine.start();

    // Crash safety: the file on disk holds the results without an explicit save.
    const auto recovered = SessionSerializer::load(path);
    const auto reason = test::errorText(recovered);
    QVERIFY2(recovered.has_value(), reason.constData());
    QVERIFY(!recovered->results.empty());
    QVERIFY(!recovered->traces.empty());
    QCOMPARE(recovered->config.span, config.span);
}

void EngineRunTest::callerSuppliedRunIdIsKept()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());
    auto config = makeConfiguration();
    config.peaks.maximumCount = 1;
    engine.setConfiguration(config);

    SessionMeta meta;
    meta.applicationVersion = "0.1.0";
    meta.runId = "run-under-test";
    meta.eutName = "Widget rev C";
    engine.setSessionMeta(meta);

    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    engine.start();

    QCOMPARE(finished.count(), 1);
    const auto session = finished.front().front().value<Session>();
    QCOMPARE(session.meta.runId, std::string{"run-under-test"});
    QCOMPARE(session.meta.eutName, std::string{"Widget rev C"});

    // Without one, the engine generates an identifier of its own.
    MeasurementEngine generated;
    generated.setDriver(makeDriver());
    generated.setConfiguration(config);
    QSignalSpy generatedFinished{&generated, &MeasurementEngine::runFinished};
    generated.start();
    QCOMPARE(generatedFinished.count(), 1);
    QVERIFY(!generatedFinished.front().front().value<Session>().meta.runId.empty());
}

void EngineRunTest::multiPassKeepsTheWorstCase()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());
    auto config = makeConfiguration();
    config.passes = 2;
    config.peaks.maximumCount = 3;
    engine.setConfiguration(config);

    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    engine.start();

    QCOMPARE(finished.count(), 1);
    const auto session = finished.front().front().value<Session>();
    // Two passes over the same deterministic spectrum still yield one row per
    // frequency: the worst case is kept, not appended (FR-RUN-8).
    QVERIFY(session.results.size() <= 3U);
    for (std::size_t i = 1; i < session.results.size(); ++i) {
        QVERIFY(session.results[i].frequency != session.results[i - 1].frequency);
    }
}

void EngineRunTest::resultsExportToCsv()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());
    auto config = makeConfiguration();
    config.peaks.maximumCount = 2;
    engine.setConfiguration(config);

    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    engine.start();
    QCOMPARE(finished.count(), 1);

    const auto session = finished.front().front().value<Session>();
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("results.csv"));
    QVERIFY(reporting::csv::writeResults(session, path).has_value());

    QFile file{path};
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto content = QString::fromUtf8(file.readAll());
    QVERIFY(content.contains(QStringLiteral("PRE-COMPLIANCE DATA ONLY")));
    QVERIFY(content.contains(QStringLiteral("quasi-peak")));
    QCOMPARE(content.count(QLatin1Char('\n')) > static_cast<int>(session.results.size()), true);
}

void EngineRunTest::startAndStopCommandsBracketTheRun()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());

    auto config = makeConfiguration();
    config.peaks.maximumCount = 1;
    config.startCommands = {":LISN:LINE L1", ":LISN:CLAMP ON"};
    config.stopCommands = {":LISN:LINE OFF"};
    engine.setConfiguration(config);

    std::vector<std::string> sent;
    engine.setCommandSender([&sent](const std::string& command) -> Status {
        sent.push_back(command);
        return {};
    });

    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    engine.start();

    QCOMPARE(finished.count(), 1);
    // In order, and the stop command last: the setup is switched before the
    // first sweep and released after the last one.
    QCOMPARE(sent, (std::vector<std::string>{":LISN:LINE L1", ":LISN:CLAMP ON", ":LISN:LINE OFF"}));
}

void EngineRunTest::eachBandSwitchesItsOwnRelays()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());

    auto config = makeConfiguration();
    config.startCommands = {"START"};
    config.stopCommands = {"STOP"};
    // Listed out of order: the scan goes by frequency.
    config.sweepSegments = {
        SweepSegment{.range = FrequencyRange{megahertz(200), gigahertz(1.0)},
                     .commandBefore = "RELAY 2 ON",
                     .commandAfter = "RELAY 2 OFF"},
        SweepSegment{.range = FrequencyRange{megahertz(30), megahertz(200)},
                     .commandBefore = "RELAY 1 ON",
                     .commandAfter = "RELAY 1 OFF"},
    };
    engine.setConfiguration(config);

    std::vector<std::string> sent;
    engine.setCommandSender([&sent](const std::string& command) -> Status {
        sent.push_back(command);
        return {};
    });
    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    engine.start();
    QCOMPARE(finished.count(), 1);
    QVERIFY(sent.size() >= 6);

    // The scan: each band switched on before it and off after it.
    QCOMPARE((std::vector<std::string>{sent.begin(), sent.begin() + 4}),
             (std::vector<std::string>{"START", "RELAY 1 ON", "RELAY 1 OFF", "RELAY 2 ON"}));
    QCOMPARE(sent.back(), std::string{"STOP"});
    // Phase 2 switches to a peak's band when it is not the one switched on;
    // never two bands on at once, and the last one off before STOP.
    bool on1 = false;
    bool on2 = false;
    for (const auto& command : sent) {
        if (command == "RELAY 1 ON") {
            QVERIFY(!on1 && !on2);
            on1 = true;
        } else if (command == "RELAY 1 OFF") {
            QVERIFY(on1);
            on1 = false;
        } else if (command == "RELAY 2 ON") {
            QVERIFY(!on1 && !on2);
            on2 = true;
        } else if (command == "RELAY 2 OFF") {
            QVERIFY(on2);
            on2 = false;
        } else if (command == "STOP") {
            QVERIFY(!on1 && !on2);
        }
    }
}

void EngineRunTest::aCableIsMeasuredWithTheTrackingGenerator()
{
    auto driver = makeDriver();
    QVERIFY(driver->open(nullptr).has_value());
    SweepParams params;
    params.span = FrequencyRange{megahertz(10), gigahertz(1.0)};
    params.points = 1001;
    params.rbw = kilohertz(100);
    params.detector = Detector::Peak;
    const auto sweep = [&driver, &params](double lossAt1GHz) {
        auto config = driver->config();
        config.insertedLossAt1GHzDb = lossAt1GHz;
        driver->setConfig(config);
        Trace trace;
        if (driver->setTrackingGenerator(true, -10.0) && driver->configureSweep(params) &&
            driver->armAndTrigger(CancelToken{}))
        {
            if (auto fetched = driver->fetchTrace(CancelToken{})) {
                trace = std::move(*fetched);
            }
        }
        [[maybe_unused]] const auto off = driver->setTrackingGenerator(false, -10.0);
        return trace;
    };
    const auto through = sweep(0.0);
    const auto withCable = sweep(4.0); // 4 dB at 1 GHz, 1 dB at 62.5 MHz
    QCOMPARE(through.size(), 1001);
    // -10 dBm is 97 dBuV at the input.
    QVERIFY(std::abs(through.amplitudes[500] - 97.0) < 0.5);

    const auto table =
        lossFromTransmission(through, withCable, "Cable 2 m", CorrectionKind::CableLoss, 51);
    QVERIFY2(table.has_value(), table ? "" : table.error().message().c_str());
    QCOMPARE(table->kind, CorrectionKind::CableLoss);
    QVERIFY(table->points.size() <= 51);
    QVERIFY(std::abs(table->valueAt(gigahertz(1.0)) - 4.0) < 0.2);
    QVERIFY(std::abs(table->valueAt(Hertz{62'500'000}) - 1.0) < 0.2);
    // A loss adds to the reading.
    QVERIFY(table->contributionAt(gigahertz(1.0)) > 3.5);

    // Different sweeps cannot be compared.
    params.points = 501;
    QVERIFY(!lossFromTransmission(through, sweep(4.0), "x", CorrectionKind::CableLoss).has_value());
}

void EngineRunTest::aSweepAtTheReferenceLevelIsReported()
{
    // A run as usual says nothing.
    {
        MeasurementEngine engine;
        engine.setDriver(makeDriver());
        engine.setConfiguration(makeConfiguration());
        QSignalSpy overload{&engine, &MeasurementEngine::overloadDetected};
        engine.start();
        QCOMPARE(overload.count(), 0);
    }
    // A reference level far under the signal: said once, and the run goes on.
    {
        MeasurementEngine engine;
        engine.setDriver(makeDriver());
        auto config = makeConfiguration();
        config.refLevel = decibel(-40.0);
        engine.setConfiguration(config);
        QSignalSpy overload{&engine, &MeasurementEngine::overloadDetected};
        QSignalSpy points{&engine, &MeasurementEngine::pointMeasured};
        QSignalSpy failed{&engine, &MeasurementEngine::runFailed};
        engine.start();
        QCOMPARE(overload.count(), 1);
        QVERIFY(overload.front().front().toString().contains(QStringLiteral("reference level")));
        QVERIFY(points.count() > 0);
        QCOMPARE(failed.count(), 0);
    }
    // Asked to, it stops instead.
    {
        MeasurementEngine engine;
        engine.setDriver(makeDriver());
        auto config = makeConfiguration();
        config.refLevel = decibel(-40.0);
        config.stopOnOverload = true;
        config.maxRetries = 0;
        engine.setConfiguration(config);
        QSignalSpy failed{&engine, &MeasurementEngine::runFailed};
        QSignalSpy points{&engine, &MeasurementEngine::pointMeasured};
        engine.start();
        QCOMPARE(failed.count(), 1);
        QCOMPARE(points.count(), 0);
    }
}

void EngineRunTest::liveSweepsUntilStopped()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());
    auto config = makeConfiguration();
    config.live = true;
    config.stopCommands = {"OFF"};
    engine.setConfiguration(config);
    std::vector<std::string> sent;
    engine.setCommandSender([&sent](const std::string& command) -> Status {
        sent.push_back(command);
        return {};
    });

    // Stopped from the third sweep, as the Live button would.
    int sweeps = 0;
    connect(&engine, &MeasurementEngine::traceAcquired, &engine, [&](const TracePtr&) {
        if (++sweeps == 3) {
            engine.requestAbort();
        }
    });
    QSignalSpy points{&engine, &MeasurementEngine::pointMeasured};
    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    engine.start();

    QCOMPARE(sweeps, 3);
    QCOMPARE(points.count(), 0); // no Phase 2
    QCOMPARE(finished.count(), 1);
    const auto session = finished.front().front().value<Session>();
    QVERIFY(session.results.empty());
    QCOMPARE(session.traces.size(), std::size_t{1}); // the last sweep only
    QCOMPARE(sent, std::vector<std::string>{"OFF"});
    QVERIFY(!engine.isRunning());
}

void EngineRunTest::liveFollowsANewSpan()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());
    auto config = makeConfiguration();
    config.live = true;
    engine.setConfiguration(config);
    QVERIFY(config.phase1Plan().size() > 1);

    // Zoomed in after the first sweep, as the plot does; stopped after the next.
    const FrequencyRange zoomed{megahertz(100), megahertz(150)};
    std::vector<TracePtr> sweeps;
    connect(&engine, &MeasurementEngine::traceAcquired, &engine, [&](const TracePtr& trace) {
        sweeps.push_back(trace);
        if (sweeps.size() == 1) {
            engine.requestLiveSpan(zoomed);
        } else {
            engine.requestAbort();
        }
    });
    QSignalSpy partial{&engine, &MeasurementEngine::liveSweepProgress};
    QSignalSpy applied{&engine, &MeasurementEngine::liveSpanApplied};
    engine.start();

    QCOMPARE(sweeps.size(), std::size_t{2});
    // The whole span came in segment by segment before it was complete.
    QVERIFY(partial.count() >= 1);
    QCOMPARE(applied.count(), 1);
    QCOMPARE(applied.front().at(0).toDouble(), 100e6);
    QCOMPARE(applied.front().at(1).toDouble(), 150e6);
    QVERIFY(applied.front().at(2).toInt() < static_cast<int>(config.phase1Plan().size()));
    const auto& second = *sweeps.back();
    QVERIFY(second.axis.frequencyAt(0) >= megahertz(100));
    QVERIFY(second.axis.frequencyAt(second.size() - 1) <= megahertz(150));
}

void EngineRunTest::stopCommandsRunAfterAnAbort()
{
    auto driver = makeDriver();
    auto simulatedConfig = driver->config();
    simulatedConfig.timeScale = 1.0;
    driver->setConfig(simulatedConfig);

    MeasurementEngine engine;
    engine.setDriver(driver);
    auto config = makeConfiguration();
    config.dwellTime = std::chrono::milliseconds{300};
    config.startCommands = {":LISN:LINE L1"};
    config.stopCommands = {":LISN:LINE OFF"};
    engine.setConfiguration(config);

    std::vector<std::string> sent;
    engine.setCommandSender([&sent](const std::string& command) -> Status {
        sent.push_back(command);
        return {};
    });

    std::atomic_int measured{0};
    connect(&engine, &MeasurementEngine::pointMeasured, &engine, [&measured] {
        measured.fetch_add(1);
    });
    auto* aborter = QThread::create([&engine, &measured] {
        while (measured.load() == 0 && engine.isRunning()) {
            QThread::msleep(5);
        }
        engine.requestAbort();
    });
    aborter->start();

    engine.start();
    aborter->wait();
    delete aborter;

    // A LISN left switched to a live line after an aborted run is worse than
    // the abort, so the stop commands run on this path too.
    QCOMPARE(engine.phase(), MeasurementEngine::Phase::Aborted);
    QVERIFY(!sent.empty());
    QCOMPARE(sent.back(), std::string{":LISN:LINE OFF"});
}

void EngineRunTest::stopCommandsRunAfterAFailure()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());

    // A span the simulated instrument cannot sweep fails the run in phase 1.
    auto config = makeConfiguration();
    config.span = FrequencyRange{megahertz(30), gigahertz(9.0)};
    config.startCommands = {":LISN:LINE L1"};
    config.stopCommands = {":LISN:LINE OFF"};
    engine.setConfiguration(config);

    std::vector<std::string> sent;
    engine.setCommandSender([&sent](const std::string& command) -> Status {
        sent.push_back(command);
        return {};
    });

    QSignalSpy failed{&engine, &MeasurementEngine::runFailed};
    engine.start();

    QCOMPARE(failed.count(), 1);
    QCOMPARE(engine.phase(), MeasurementEngine::Phase::Failed);
    QCOMPARE(sent.back(), std::string{":LISN:LINE OFF"});
}

void EngineRunTest::aFailingStartCommandStopsTheRun()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());

    auto config = makeConfiguration();
    config.startCommands = {":LISN:LINE L1"};
    config.stopCommands = {":LISN:LINE OFF"};
    engine.setConfiguration(config);

    std::vector<std::string> sent;
    engine.setCommandSender([&sent](const std::string& command) -> Status {
        sent.push_back(command);
        if (command == ":LISN:LINE L1") {
            return fail(ErrorCode::TransportFailure, "the LISN did not answer");
        }
        return {};
    });

    QSignalSpy failed{&engine, &MeasurementEngine::runFailed};
    QSignalSpy points{&engine, &MeasurementEngine::pointMeasured};
    engine.start();

    // Measuring with the setup in an unknown state would produce numbers nobody
    // can defend, so the run does not start -- but the release still runs.
    QCOMPARE(failed.count(), 1);
    QCOMPARE(points.count(), 0);
    QCOMPARE(engine.phase(), MeasurementEngine::Phase::Failed);
    QCOMPARE(sent, (std::vector<std::string>{":LISN:LINE L1", ":LISN:LINE OFF"}));
}

void EngineRunTest::commandsNeedSomethingToSendThem()
{
    MeasurementEngine engine;
    engine.setDriver(makeDriver());

    auto config = makeConfiguration();
    config.startCommands = {":LISN:LINE L1"};
    engine.setConfiguration(config);
    // No sender: the run must refuse rather than quietly skip the commands.

    QSignalSpy failed{&engine, &MeasurementEngine::runFailed};
    engine.start();

    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.front().front().value<Error>().code, ErrorCode::NotConnected);
}

QTEST_APPLESS_MAIN(EngineRunTest)
#include "EngineRunTest.moc"
