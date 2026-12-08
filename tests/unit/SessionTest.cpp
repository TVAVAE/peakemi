#include "TestSupport.h"

#include <peakemi/core/Ambient.h>
#include <peakemi/core/BenchCheck.h>
#include <peakemi/core/Capabilities.h>
#include <peakemi/core/Comparison.h>
#include <peakemi/core/KnownEmissions.h>
#include <peakemi/core/LimitCatalogue.h>
#include <peakemi/core/RunConfiguration.h>
#include <peakemi/core/SessionSerializer.h>
#include <peakemi/core/SetupLibrary.h>
#include <peakemi/core/TestSetup.h>
#include <peakemi/core/Time.h>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace peakemi;

namespace {

[[nodiscard]] Session makeSession()
{
    Session session = Session::createNew("0.1.0");
    session.meta.eutName = "Widget rev C";
    session.meta.eutSerial = "SN-42";
    session.meta.operatorName = "Test operator";
    session.meta.notes = "Fan running at full speed";

    session.config.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    session.config.phase1Points = 1001;
    session.config.dwellTime = std::chrono::milliseconds{1500};
    session.config.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    session.config.startCommands = {":LISN:LINE L1", ":LISN:CLAMP ON"};
    session.config.stopCommands = {":LISN:LINE OFF"};
    session.config.commandDevice =
        TransportDescriptor{.kind = TransportKind::Serial,
                            .address = "COM7",
                            .port = 0,
                            .baudRate = 9600,
                            .terminator = "\r\n",
                            .defaultTimeout = std::chrono::milliseconds{2000}};
    session.config.labUncertaintyDb = 4.5;
    session.screens = {
        AnalyzerScreen{.title = "Analyzer screen",
                       .takenAt = std::chrono::system_clock::now(),
                       .image = {std::byte{0x89}, std::byte{0x50}, std::byte{0x00}}}};
    session.labels = {GraphLabel{.frequency = megahertz(48), .level = 42.5, .text = "Clock, 2nd"}};
    session.config.sweepSegments = {
        SweepSegment{.range = FrequencyRange{megahertz(30), megahertz(300)},
                     .rbw = kilohertz(120),
                     .sweepTime = std::chrono::milliseconds{50},
                     .attenuationDb = 10.0,
                     .preamp = true,
                     .detector = Detector::Peak,
                     .commandBefore = "RELAY 1 ON",
                     .commandAfter = "RELAY 1 OFF"},
        SweepSegment{.range = FrequencyRange{megahertz(300), gigahertz(1.0)},
                     .detector = Detector::QuasiPeak}};

    CorrectionTable antenna;
    antenna.name = "biconilog";
    antenna.kind = CorrectionKind::AntennaFactor;
    antenna.points = {{megahertz(30), 12.5}, {gigahertz(1.0), 24.0}};
    session.config.corrections = {antenna};

    Trace trace;
    trace.axis = FrequencyAxis::linear(session.config.span, 5);
    trace.amplitudes = {10.0, 20.5, 30.25, 25.0, 12.0};
    trace.unit = AmplitudeUnit::dBuV_per_m;
    trace.detector = Detector::Peak;
    trace.label = "Phase 1";
    trace.corrected = true;
    trace.source = InstrumentId{"PeakEmi",
                                "Simulated Analyzer",
                                "SIM-0001",
                                "1.0",
                                "PeakEmi,Simulated Analyzer,SIM-0001,1.0"};
    trace.acquiredAt = std::chrono::system_clock::now();
    session.traces.push_back(trace);

    MeasurementPoint point;
    point.frequency = megahertz(144);
    point.rawAmplitude = 28.0;
    point.correctedAmplitude = 41.5;
    point.limitValue = 30.0;
    point.marginDb = -11.5;
    point.unit = AmplitudeUnit::dBuV_per_m;
    point.detector = Detector::QuasiPeak;
    point.rbw = kilohertz(120);
    point.dwell = std::chrono::milliseconds{1000};
    point.verdict = Verdict::Fail;
    point.limitName = session.config.limits.front().name;
    point.corrections = {AppliedCorrection{"biconilog", CorrectionKind::AntennaFactor, 13.5, 13.5}};
    point.instrument = trace.source;
    point.measuredAt = std::chrono::system_clock::now();
    session.results.push_back(point);
    session.markers = {GraphMarker{.number = 1,
                                   .frequency = megahertz(48),
                                   .level = 41.0,
                                   .note = "clock",
                                   .colour = "#e53935"},
                       GraphMarker{.number = 2, .frequency = megahertz(96), .trace = "Before fix"}};
    session.snapshots = {LiveSnapshot{.takenAt = std::chrono::system_clock::now(),
                                      .comment = "cable moved to the left",
                                      .sweep = trace,
                                      .markers = session.markers,
                                      .image = {std::byte{0x89}, std::byte{0x50}}}};
    return session;
}

} // namespace

class SessionTest : public QObject
{
    Q_OBJECT

private slots:
    void jsonRoundTripPreservesEverything();
    void aFastPreviewTakesEachBandInOneSweep();
    void theFixJournalRecordsWhatEachFixGained();
    void anIntermittentEmissionIsCaught();
    void knownEmissionsNameThePeaks();
    void newerSchemaIsRejected();
    void garbageIsRejected();
    void missingLimitIsStoredAsNull();
    void savesAtomicallyAndReloads();
    void overallVerdictIsTheWorstOne();
    void segmentPlanningSplitsWideSpans();
    void sweepSegmentsSetEachBandsSettings();
    void pointsNearTheAmbientAreMarked();
    void runsAreComparedPeakByPeak();
    void theWorstCaseKeepsWhereEachPointCameFrom();
    void theBenchIsCheckedAgainstItsReference();
    void phase2UsesTheMandatedBandwidth();
    void configurationValidationCatchesMistakes();
    void capabilityValidationIsActionable();
    void capabilityCoercionSnapsToSupportedValues();
    void isoTimestampsRoundTrip();
    void referencesAreSavedWithTheSession();
};

void SessionTest::jsonRoundTripPreservesEverything()
{
    const auto original = makeSession();
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(original));
    const auto reason = test::errorText(restored);
    QVERIFY2(restored.has_value(), reason.constData());

    QCOMPARE(restored->meta.eutName, original.meta.eutName);
    QCOMPARE(restored->meta.runId, original.meta.runId);
    QCOMPARE(restored->config.span, original.config.span);
    QCOMPARE(restored->config.dwellTime, original.config.dwellTime);
    // A run is only reproducible if what surrounded it is stored too.
    QCOMPARE(restored->config.startCommands, original.config.startCommands);
    QCOMPARE(restored->config.stopCommands, original.config.stopCommands);
    QCOMPARE(restored->config.commandTimeout, original.config.commandTimeout);
    QCOMPARE(restored->config.sweepSegments, original.config.sweepSegments);
    QCOMPARE(restored->labels, original.labels);
    QCOMPARE(restored->config.commandDevice, original.config.commandDevice);
    QCOMPARE(restored->config.labUncertaintyDb, std::optional<double>{4.5});
    QCOMPARE(restored->screens.size(), std::size_t{1});
    QCOMPARE(restored->screens.front().image, original.screens.front().image);
    QCOMPARE(restored->config.limits.size(), 1U);
    QCOMPARE(restored->config.limits.front().name, original.config.limits.front().name);
    QCOMPARE(restored->config.corrections.front().points,
             original.config.corrections.front().points);
    QCOMPARE(restored->traces.size(), 1U);
    QCOMPARE(restored->traces.front().amplitudes, original.traces.front().amplitudes);
    QCOMPARE(restored->traces.front().unit, AmplitudeUnit::dBuV_per_m);
    QCOMPARE(restored->results.size(), 1U);
    QCOMPARE(restored->results.front().frequency, original.results.front().frequency);
    QCOMPARE(restored->results.front().verdict, Verdict::Fail);
    QCOMPARE(restored->results.front().corrections.size(), 1U);
}

void SessionTest::newerSchemaIsRejected()
{
    auto text = SessionSerializer::toJson(makeSession());
    text.replace(text.find("\"schema_version\": 1"),
                 std::string{"\"schema_version\": 1"}.size(),
                 "\"schema_version\": 9");

    const auto restored = SessionSerializer::fromJson(text);
    QVERIFY(!restored.has_value());
    QCOMPARE(restored.error().code, ErrorCode::SchemaVersionUnsupported);
}

void SessionTest::garbageIsRejected()
{
    QCOMPARE(SessionSerializer::fromJson("not json at all").error().code, ErrorCode::ParseFailure);
    QCOMPARE(SessionSerializer::fromJson(R"({"schema":"something.else"})").error().code,
             ErrorCode::ParseFailure);
}

void SessionTest::missingLimitIsStoredAsNull()
{
    auto session = makeSession();
    session.results.front().limitValue = std::numeric_limits<double>::quiet_NaN();
    session.results.front().marginDb = std::numeric_limits<double>::quiet_NaN();
    session.results.front().verdict = Verdict::Unknown;

    const auto text = SessionSerializer::toJson(session);
    QVERIFY(text.find("\"limit\": null") != std::string::npos);

    const auto restored = SessionSerializer::fromJson(text);
    QVERIFY(restored.has_value());
    QVERIFY(std::isnan(restored->results.front().limitValue));
    QCOMPARE(restored->results.front().verdict, Verdict::Unknown);
}

void SessionTest::savesAtomicallyAndReloads()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("nested/session.json"));

    const auto session = makeSession();
    QVERIFY(SessionSerializer::save(session, path).has_value());
    QVERIFY(QFile::exists(path));
    // Write-temp-then-rename leaves no stray temporary behind.
    QCOMPARE(QDir{directory.filePath(QStringLiteral("nested"))}
                 .entryList(QDir::Files | QDir::Hidden)
                 .size(),
             1);

    const auto reloaded = SessionSerializer::load(path);
    QVERIFY(reloaded.has_value());
    QCOMPARE(reloaded->results.size(), session.results.size());

    QCOMPARE(
        SessionSerializer::load(directory.filePath(QStringLiteral("missing.json"))).error().code,
        ErrorCode::IoFailure);
}

void SessionTest::overallVerdictIsTheWorstOne()
{
    Session session;
    QCOMPARE(session.overallVerdict(), Verdict::Unknown);
    QVERIFY(!session.worstResult().has_value());

    MeasurementPoint pass;
    pass.verdict = Verdict::Pass;
    pass.marginDb = 12.0;
    pass.frequency = megahertz(100);
    MeasurementPoint marginal;
    marginal.verdict = Verdict::Marginal;
    marginal.marginDb = 3.0;
    marginal.frequency = megahertz(200);

    session.results = {pass, marginal};
    QCOMPARE(session.overallVerdict(), Verdict::Marginal);
    QCOMPARE(session.worstResult()->frequency, megahertz(200));

    MeasurementPoint failure;
    failure.verdict = Verdict::Fail;
    failure.marginDb = -4.0;
    failure.frequency = megahertz(300);
    session.results.push_back(failure);
    QCOMPARE(session.overallVerdict(), Verdict::Fail);
    QCOMPARE(session.worstResult()->frequency, megahertz(300));
}

void SessionTest::segmentPlanningSplitsWideSpans()
{
    RunConfiguration config;
    config.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    config.phase1Points = 1001;
    config.phase1Rbw = kilohertz(120);

    // 1000 bins at 120 kHz cover 120 MHz per sweep, so 970 MHz needs 9 segments.
    const auto segments = config.planSegments();
    QCOMPARE(segments.size(), 9U);
    QCOMPARE(segments.front().start, config.span.start);
    QCOMPARE(segments.back().stop, config.span.stop);
    for (std::size_t i = 1; i < segments.size(); ++i) {
        QCOMPARE(segments[i].start, segments[i - 1].stop);
    }

    config.span = FrequencyRange{megahertz(30), megahertz(60)};
    QCOMPARE(config.planSegments().size(), 1U);

    config.span = FrequencyRange{megahertz(60), megahertz(30)};
    QVERIFY(config.planSegments().empty());
}

void SessionTest::theBenchIsCheckedAgainstItsReference()
{
    // A comb: a line of 60 dBuV every 10 MHz over a 20 dBuV floor.
    const auto comb = [](double offsetDb, int weakLine = -1) {
        Trace trace;
        trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(230)}, 2001);
        trace.amplitudes.assign(2001, 20.0);
        for (int line = 0; line < 20; ++line) {
            trace.amplitudes[(static_cast<std::size_t>(line) * 100) + 50] =
                60.0 + offsetDb - (line == weakLine ? 5.0 : 0.0);
        }
        trace.unit = AmplitudeUnit::dBuV;
        return trace;
    };
    const BenchReference reference{.trace = comb(0.0), .toleranceDb = 2.0};

    const auto same = checkBench(reference, comb(1.0));
    QCOMPARE(same.lines.size(), std::size_t{20});
    QVERIFY(same.passed());
    QVERIFY(std::abs(same.worst()->deviationDb() - 1.0) < 1e-9);

    // A cable gone bad at one line: 5 dB down there.
    const auto bad = checkBench(reference, comb(0.0, 7));
    QVERIFY(!bad.passed());
    QCOMPARE(bad.worst()->frequency, reference.trace.axis.frequencyAt(750));
    QVERIFY(std::abs(bad.worst()->deviationDb() + 5.0) < 1e-9);

    // The source not switched on: the floor where every line was.
    Trace off = comb(0.0);
    off.amplitudes.assign(off.amplitudes.size(), 20.0);
    QVERIFY(!checkBench(reference, off).passed());

    // The reference with its set-up, and the check with its session.
    auto setup = TestSetup::createFor("Conducted bench", SetupMethod::LisnAc);
    setup.checkReference = reference;
    const auto restoredSetup = TestSetupSerializer::fromJson(TestSetupSerializer::toJson(setup));
    QVERIFY2(restoredSetup.has_value(),
             restoredSetup ? "" : restoredSetup.error().message().c_str());
    QVERIFY(restoredSetup->checkReference.has_value());
    QCOMPARE(restoredSetup->checkReference->trace.amplitudes, reference.trace.amplitudes);
    QCOMPARE(restoredSetup->checkReference->toleranceDb, 2.0);

    auto session = makeSession();
    session.benchCheck = bad;
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY(restored.has_value());
    QVERIFY(restored->benchCheck.has_value());
    QCOMPARE(restored->benchCheck->lines.size(), bad.lines.size());
    QVERIFY(!restored->benchCheck->passed());
}

void SessionTest::theWorstCaseKeepsWhereEachPointCameFrom()
{
    const auto point = [](Hertz frequency, double margin, const char* position) {
        MeasurementPoint measured;
        measured.frequency = frequency;
        measured.correctedAmplitude = 40.0 - margin;
        measured.marginDb = margin;
        measured.detector = Detector::QuasiPeak;
        measured.rbw = kilohertz(120);
        measured.position = position;
        return measured;
    };
    const std::vector<MeasurementPoint> horizontal{point(megahertz(48), 2.0, "Horizontal"),
                                                   point(megahertz(144), -1.0, "Horizontal")};
    const std::vector<MeasurementPoint> vertical{point(Hertz{48'050'000}, -3.0, "Vertical"),
                                                 point(megahertz(144), 4.0, "Vertical"),
                                                 point(megahertz(300), 6.0, "Vertical")};
    const auto worst = worstCaseOf({horizontal, vertical});
    QCOMPARE(worst.size(), std::size_t{3});
    QCOMPARE(worst[0].position, std::string{"Vertical"}); // -3 dB beats +2 dB at 48 MHz
    QCOMPARE(worst[0].marginDb, -3.0);
    QCOMPARE(worst[1].position, std::string{"Horizontal"}); // -1 dB beats +4 dB at 144 MHz
    QCOMPARE(worst[2].frequency, megahertz(300));

    // The position is saved with the points and the session.
    auto session = makeSession();
    session.meta.position = "Vertical";
    session.results.front().position = "Vertical";
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY(restored.has_value());
    QCOMPARE(restored->meta.position, std::string{"Vertical"});
    QCOMPARE(restored->results.front().position, std::string{"Vertical"});
}

void SessionTest::runsAreComparedPeakByPeak()
{
    const auto point = [](Hertz frequency, double level, Detector detector) {
        MeasurementPoint measured;
        measured.frequency = frequency;
        measured.correctedAmplitude = level;
        measured.detector = detector;
        measured.rbw = kilohertz(120);
        return measured;
    };
    const std::vector<MeasurementPoint> before{
        point(megahertz(48), 45.0, Detector::QuasiPeak),
        point(megahertz(96), 40.0, Detector::QuasiPeak),
        point(megahertz(96), 30.0, Detector::Average),
        point(megahertz(144), 38.0, Detector::QuasiPeak)}; // gone after the fix
    const std::vector<MeasurementPoint> after{
        point(Hertz{48'100'000}, 37.5, Detector::QuasiPeak), // drifted 100 kHz, 7.5 dB lower
        point(megahertz(96), 41.0, Detector::QuasiPeak),
        point(megahertz(96), 30.0, Detector::Average),
        point(megahertz(300), 33.0, Detector::QuasiPeak)}; // new
    const auto compared = compareResults(before, after);
    QCOMPARE(compared.size(), std::size_t{5});
    QCOMPARE(compared[0].frequency, Hertz{48'100'000});
    QVERIFY(std::abs(*compared[0].changeDb() + 7.5) < 1e-9);
    // Each detector against its own.
    int at96 = 0;
    for (const auto& entry : compared) {
        if (entry.frequency == megahertz(96)) {
            ++at96;
            QVERIFY(entry.before && entry.after);
            QCOMPARE(entry.before->detector, entry.after->detector);
        }
    }
    QCOMPARE(at96, 2);
    QVERIFY(compared[3].before && !compared[3].after); // 144 MHz, gone
    QVERIFY(!compared[3].changeDb());
    QVERIFY(!compared[4].before && compared[4].after); // 300 MHz, new

    // Kept with the session.
    auto session = makeSession();
    session.before = Baseline{.name = "Before the ferrite", .results = before};
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY(restored.has_value());
    QVERIFY(restored->before.has_value());
    QCOMPARE(restored->before->name, std::string{"Before the ferrite"});
    QCOMPARE(restored->before->results.size(), before.size());
}

void SessionTest::pointsNearTheAmbientAreMarked()
{
    // An ambient of 20 dBuV/m everywhere, with an FM carrier of 50 dBuV/m at
    // 100 MHz.
    Trace ambient;
    ambient.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(230)}, 201);
    ambient.amplitudes.assign(201, 20.0);
    ambient.amplitudes[70] = 50.0; // 100 MHz
    ambient.unit = AmplitudeUnit::dBuV_per_m;

    const auto point = [](Hertz frequency, double level) {
        MeasurementPoint measured;
        measured.frequency = frequency;
        measured.correctedAmplitude = level;
        measured.rbw = kilohertz(120);
        measured.verdict = Verdict::Fail;
        return measured;
    };
    std::vector<MeasurementPoint> points{point(megahertz(100), 52.0),  // the carrier
                                         point(megahertz(150), 45.0),  // well above ambient
                                         point(megahertz(60), 24.0),   // in the noise
                                         point(megahertz(500), 40.0)}; // no ambient there
    markAmbient(points, ambient);
    QVERIFY(points[0].ambient);
    QVERIFY(!points[1].ambient);
    QVERIFY(points[2].ambient);
    QVERIFY(!points[3].ambient);
    // The verdict is the operator's to judge, not excused.
    QCOMPARE(points[0].verdict, Verdict::Fail);
    QCOMPARE(ambientLevelAt(ambient, megahertz(100), kilohertz(120)), 50.0);
    QVERIFY(std::isnan(ambientLevelAt(ambient, megahertz(500), kilohertz(120))));

    // Kept with the session.
    auto session = makeSession();
    session.ambient = ambient;
    session.results.front().ambient = true;
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY(restored.has_value());
    QVERIFY(restored->ambient.has_value());
    QCOMPARE(restored->ambient->amplitudes, ambient.amplitudes);
    QVERIFY(restored->results.front().ambient);
}

void SessionTest::sweepSegmentsSetEachBandsSettings()
{
    RunConfiguration config;
    config.span = FrequencyRange{kilohertz(150), megahertz(30)};
    config.phase1Points = 1001;
    config.automaticAttenuation = true;
    // 150 kHz - 1 MHz at 9 kHz with 10 dB, 1 - 10 MHz with the preamp, and
    // 10 - 30 MHz left to the run's own settings.
    config.sweepSegments = {
        SweepSegment{.range = FrequencyRange{megahertz(1), megahertz(10)},
                     .rbw = kilohertz(9),
                     .preamp = true,
                     .detector = Detector::Peak},
        SweepSegment{.range = FrequencyRange{kilohertz(150), megahertz(1)},
                     .rbw = kilohertz(9),
                     .sweepTime = std::chrono::milliseconds{100},
                     .attenuationDb = 10.0,
                     .detector = Detector::Average},
    };
    const auto plan = config.phase1Plan();
    QVERIFY(plan.size() >= 3);
    // In order, back to back, over the whole span.
    QCOMPARE(plan.front().params.span.start, config.span.start);
    QCOMPARE(plan.back().params.span.stop, config.span.stop);
    for (std::size_t i = 1; i < plan.size(); ++i) {
        QCOMPARE(plan[i].params.span.start, plan[i - 1].params.span.stop);
    }
    const auto& first = plan.front().params;
    QCOMPARE(first.rbw, kilohertz(9));
    QCOMPARE(first.detector, Detector::Average);
    QCOMPARE(first.sweepTime, std::chrono::milliseconds{100});
    QVERIFY(!first.automaticAttenuation);
    QCOMPARE(first.attenuation.value(), 10.0);
    // 9 MHz at 9 kHz is just what 1000 bins resolve: one sweep for that band.
    const auto preamped =
        std::ranges::count_if(plan, [](const PlannedSweep& sweep) { return sweep.params.preamp; });
    QCOMPARE(preamped, 1);
    QVERIFY(plan.back().params.automaticAttenuation);
    QVERIFY(!plan.back().params.preamp);
    QCOMPARE(plan.back().params.detector, config.phase1Detector);
    // Each sweep knows its band, by its place in the list: the first band
    // scanned is the second one listed.
    QCOMPARE(plan.front().segment, 1);
    QCOMPARE(plan.back().segment, -1);

    // A peak is verified with its band's settings.
    const auto verify = config.phase2SweepParams(megahertz(5), Detector::QuasiPeak);
    QVERIFY(verify.preamp);
    QCOMPARE(verify.rbw, kilohertz(9));
    QCOMPARE(verify.detector, Detector::QuasiPeak);
    QVERIFY(!config.phase2SweepParams(megahertz(20), Detector::QuasiPeak).preamp);

    // Without segments the plan is the plain one.
    config.sweepSegments.clear();
    QCOMPARE(config.phase1Plan().size(), config.planSegments().size());

    config.sweepSegments = {SweepSegment{.range = FrequencyRange{megahertz(2), megahertz(1)}}};
    QVERIFY(!config.validate().has_value());
}

void SessionTest::phase2UsesTheMandatedBandwidth()
{
    RunConfiguration config;
    config.verificationSpan = kilohertz(200);
    config.dwellTime = std::chrono::milliseconds{1000};

    const auto conducted = config.phase2SweepParams(megahertz(1));
    QCOMPARE(conducted.rbw, kilohertz(9));
    QCOMPARE(conducted.span.centre(), megahertz(1));
    QCOMPARE(conducted.span.width(), kilohertz(200));
    QCOMPARE(conducted.detector, Detector::QuasiPeak);
    QCOMPARE(conducted.sweepTime, std::chrono::milliseconds{1000});

    QCOMPARE(config.phase2SweepParams(megahertz(100)).rbw, kilohertz(120));
    QCOMPARE(config.phase2SweepParams(gigahertz(2.0)).rbw, megahertz(1));

    config.verificationRbw = kilohertz(10);
    QCOMPARE(config.phase2SweepParams(megahertz(100)).rbw, kilohertz(10));
}

void SessionTest::configurationValidationCatchesMistakes()
{
    RunConfiguration config;
    QVERIFY(config.validate().has_value());

    config.span = FrequencyRange{megahertz(100), megahertz(30)};
    QCOMPARE(config.validate().error().code, ErrorCode::InvalidConfiguration);

    config = RunConfiguration{};
    config.dwellTime = std::chrono::milliseconds{0};
    QVERIFY(!config.validate().has_value());

    config = RunConfiguration{};
    config.passes = 0;
    QVERIFY(!config.validate().has_value());
}

void SessionTest::capabilityValidationIsActionable()
{
    Capabilities capabilities;
    capabilities.range = FrequencyRange{hertz(9000), gigahertz(1.5)};
    capabilities.minimumPoints = 601;
    capabilities.maximumPoints = 601;
    capabilities.detectors = {Detector::Peak, Detector::QuasiPeak};
    capabilities.resolutionBandwidths = {kilohertz(10), kilohertz(100)};
    capabilities.preamp = false;

    SweepParams params;
    params.span = FrequencyRange{megahertz(30), gigahertz(3.0)};
    params.points = 601;
    auto status = capabilities.validate(params);
    QVERIFY(!status.has_value());
    QCOMPARE(status.error().code, ErrorCode::UnsupportedSetting);
    QVERIFY(status.error().detail.find("instrument range") != std::string::npos);

    params.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    params.points = 1001;
    QVERIFY(!capabilities.validate(params).has_value());

    params.points = 601;
    params.detector = Detector::Average;
    QVERIFY(!capabilities.validate(params).has_value());

    params.detector = Detector::Peak;
    params.rbw = kilohertz(9);
    QVERIFY(!capabilities.validate(params).has_value());

    params.rbw = kilohertz(10);
    params.preamp = true;
    QVERIFY(!capabilities.validate(params).has_value());

    params.preamp = false;
    QVERIFY(capabilities.validate(params).has_value());
}

void SessionTest::capabilityCoercionSnapsToSupportedValues()
{
    Capabilities capabilities;
    capabilities.range = FrequencyRange{hertz(9000), gigahertz(1.5)};
    capabilities.minimumPoints = 601;
    capabilities.maximumPoints = 601;
    capabilities.detectors = {Detector::Peak};
    capabilities.resolutionBandwidths = {kilohertz(10), kilohertz(100), megahertz(1)};

    SweepParams params;
    params.span = FrequencyRange{hertz(1000), gigahertz(3.0)};
    params.points = 40001;
    params.detector = Detector::QuasiPeak;
    params.rbw = kilohertz(120);
    params.preamp = true;

    const auto coerced = capabilities.coerce(params);
    QCOMPARE(coerced.span.start, hertz(9000));
    QCOMPARE(coerced.span.stop, gigahertz(1.5));
    QCOMPARE(coerced.points, 601);
    QCOMPARE(coerced.detector, Detector::Peak);
    QCOMPARE(coerced.rbw, megahertz(1)); // nearest supported at or above 120 kHz
    QVERIFY(!coerced.preamp);
    QVERIFY(capabilities.validate(coerced).has_value());
}

void SessionTest::theFixJournalRecordsWhatEachFixGained()
{
    const auto point = [](double megahertzAt, double margin, Verdict verdict) {
        MeasurementPoint p;
        p.frequency = megahertz(megahertzAt);
        p.marginDb = margin;
        p.verdict = verdict;
        return p;
    };
    const std::vector<MeasurementPoint> failing{point(48.0, -6.5, Verdict::Fail),
                                                point(96.0, -2.0, Verdict::Fail),
                                                point(144.0, 3.0, Verdict::Marginal),
                                                point(700.0, 0.0, Verdict::Unknown)};
    const auto before = outcomeOf(failing);
    QVERIFY(before.has_value());
    QCOMPARE(before->worstMarginDb, -6.5);
    QCOMPARE(before->worstFrequency, megahertz(48.0));
    QCOMPARE(before->failing, 2);
    QCOMPARE(before->marginal, 1);
    QVERIFY(!outcomeOf({point(700.0, 0.0, Verdict::Unknown)}).has_value());

    // A ferrite, logged before the run that measures it.
    Session session = Session::createNew("test");
    FixAttempt ferrite;
    ferrite.what = "Ferrite on the USB cable";
    ferrite.note = "Two turns, close to the connector";
    ferrite.loggedAt =
        std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());
    ferrite.photo = {std::byte{0xFF}, std::byte{0xD8}, std::byte{0x01}};
    ferrite.before = before;
    session.fixes.push_back(ferrite);
    QVERIFY(session.fixes.front().awaitingRun());
    QVERIFY(!session.fixes.front().gainDb().has_value());

    const std::vector<MeasurementPoint> better{point(48.0, -1.5, Verdict::Fail),
                                               point(96.0, 4.0, Verdict::Marginal)};
    QCOMPARE(recordFixOutcome(session.fixes, better), 1);
    QVERIFY(!session.fixes.front().awaitingRun());
    QCOMPARE(*session.fixes.front().gainDb(), 5.0); // -6.5 dB to -1.5 dB
    // A later run leaves a fix that has its outcome as it is.
    QCOMPARE(recordFixOutcome(session.fixes, failing), 0);

    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY2(restored.has_value(), test::errorText(restored).constData());
    QCOMPARE(restored->fixes, session.fixes);
}

void SessionTest::anIntermittentEmissionIsCaught()
{
    // A quiet board at 30 dBuV/m, with a 40 dBuV/m class B limit.
    Trace quiet;
    quiet.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(230)}, 201);
    quiet.amplitudes.assign(201, 30.0);
    quiet.unit = AmplitudeUnit::dBuV_per_m;
    LimitLine limit{.name = "flat 40",
                    .kind = EmissionKind::Radiated,
                    .unit = AmplitudeUnit::dBuV_per_m,
                    .points = {{.frequency = megahertz(30), .amplitude = 40.0},
                               {.frequency = megahertz(230), .amplitude = 40.0}}};
    IntermittentCatcher catcher{6.0};
    catcher.setLimits({limit});
    const auto now =
        std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());

    // While the usual level is learnt, nothing is caught, a burst neither.
    auto burst = quiet;
    burst.amplitudes[100] = 45.0;
    for (int i = 0; i < IntermittentCatcher::LearningSweeps; ++i) {
        QVERIFY(!catcher.feed(i == 1 ? burst : quiet, now).has_value());
    }
    QVERIFY(!catcher.feed(quiet, now).has_value());

    // A burst over the limit, where it is usually quiet.
    const auto over = catcher.feed(burst, now);
    QVERIFY(over.has_value());
    QCOMPARE(over->reason, CatchReason::OverLimit);
    QCOMPARE(over->frequency, megahertz(130));
    QCOMPARE(over->level, 45.0);
    QVERIFY(over->marginDb.has_value());
    QVERIFY(*over->marginDb < -4.9 && *over->marginDb > -5.1);
    QVERIFY(over->riseDb > 10.0);

    // A rise of 8 dB under the limit: above the usual.
    for (int i = 0; i < 6; ++i) {
        [[maybe_unused]] const auto settle = catcher.feed(quiet, now);
    }
    auto rise = quiet;
    rise.amplitudes[50] = 38.0;
    const auto above = catcher.feed(rise, now);
    QVERIFY(above.has_value());
    QCOMPARE(above->reason, CatchReason::AboveUsual);
    QCOMPARE(above->frequency, megahertz(80));
    QVERIFY(above->riseDb > 6.0);
    // A rise of 3 dB is the usual wobble.
    rise.amplitudes[50] = 33.0;
    QVERIFY(!catcher.feed(rise, now).has_value());

    // Noise wobbling by a few dB on every sweep is not caught; a 12 dB step
    // standing out of it is.
    IntermittentCatcher noisy{6.0};
    unsigned seed = 12345U;
    const auto wobble = [&seed] {
        seed = seed * 1103515245U + 12345U;
        return (static_cast<double>((seed >> 16U) % 1000U) / 1000.0 - 0.5) * 6.0; // +-3 dB
    };
    auto floor = quiet;
    for (int sweep = 0; sweep < 60; ++sweep) {
        for (auto& level : floor.amplitudes) {
            level = 30.0 + wobble();
        }
        QVERIFY2(!noisy.feed(floor, now).has_value(), qPrintable(QString::number(sweep)));
    }
    floor.amplitudes[150] = 42.0;
    const auto stepped = noisy.feed(floor, now);
    QVERIFY(stepped.has_value());
    QCOMPARE(stepped->frequency, megahertz(180));

    // Always over the limit is a failure, not something to catch.
    IntermittentCatcher steady{6.0};
    steady.setLimits({limit});
    auto failing = quiet;
    failing.amplitudes[20] = 48.0;
    for (int i = 0; i < 10; ++i) {
        QVERIFY(!steady.feed(failing, now).has_value());
    }

    // Kept with the session.
    Session session = Session::createNew("test");
    session.catches = {*over, *above};
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY2(restored.has_value(), test::errorText(restored).constData());
    QCOMPARE(restored->catches.size(), std::size_t{2});
    QCOMPARE(restored->catches.front().reason, CatchReason::OverLimit);
    QCOMPARE(restored->catches.front().frequency, megahertz(130));
    QCOMPARE(restored->catches.front().marginDb, over->marginDb);
    QCOMPARE(restored->catches.front().sweep.amplitudes, over->sweep.amplitudes);
    QCOMPARE(restored->catches.back().at, now);
}

void SessionTest::knownEmissionsNameThePeaks()
{
    const std::vector<KnownEmission> known{
        {.name = "DC-DC 450 kHz", .frequency = kilohertz(450), .harmonics = true},
        {.name = "USB 480 MHz", .frequency = megahertz(480), .tolerance = megahertz(1)},
        {.name = "CPU clock 25 MHz", .frequency = megahertz(25), .harmonics = true}};
    const Hertz tolerance = kilohertz(250);

    // The emission itself, within its own tolerance.
    auto match = identifyEmission(megahertz(480.6), known, tolerance);
    QVERIFY(match.has_value());
    QCOMPARE(match->label(), std::string{"USB 480 MHz"});
    // A harmonic: the fourth of 25 MHz, a little off as a scan reads it.
    match = identifyEmission(megahertz(100.12), known, tolerance);
    QVERIFY(match.has_value());
    QCOMPARE(match->harmonic, 4);
    QCOMPARE(match->label(), std::string{"CPU clock 25 MHz ×4"});
    // The 40th harmonic, allowing the clock its 100 ppm.
    QVERIFY(identifyEmission(megahertz(1000.3), known, tolerance).has_value());
    // Nothing near.
    QVERIFY(!identifyEmission(megahertz(137.3), known, tolerance).has_value());

    std::vector<MeasurementPoint> points(3);
    points[0].frequency = megahertz(75.05);
    points[1].frequency = megahertz(137.3);
    points[1].knownAs = "stale";
    points[2].frequency = kilohertz(1350);
    QCOMPARE(nameKnownEmissions(points, known, tolerance), 2);
    QCOMPARE(points[0].knownAs, std::string{"CPU clock 25 MHz ×3"});
    QVERIFY(points[1].knownAs.empty());
    QCOMPARE(points[2].knownAs, std::string{"DC-DC 450 kHz ×3"});

    // The library file, and the name kept with the point in the session.
    QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("known-emissions.json"));
    QVERIFY(loadKnownEmissions(path).has_value()); // no file yet: empty
    QVERIFY(saveKnownEmissions(path, known).has_value());
    const auto loaded = loadKnownEmissions(path);
    QVERIFY(loaded.has_value());
    QCOMPARE(*loaded, known);

    Session session = Session::createNew("test");
    session.results = points;
    const auto restored = SessionSerializer::fromJson(SessionSerializer::toJson(session));
    QVERIFY(restored.has_value());
    QCOMPARE(restored->results.front().knownAs, std::string{"CPU clock 25 MHz ×3"});
}

void SessionTest::isoTimestampsRoundTrip()
{
    const auto now =
        std::chrono::time_point_cast<std::chrono::milliseconds>(std::chrono::system_clock::now());
    const auto text = toIso8601(now);
    QVERIFY(text.ends_with("Z") || text.find('+') != std::string::npos);

    const auto parsed = fromIso8601(text);
    QVERIFY(parsed.has_value());
    QCOMPARE(std::chrono::time_point_cast<std::chrono::milliseconds>(*parsed), now);
    QVERIFY(!fromIso8601("yesterday").has_value());
}

void SessionTest::referencesAreSavedWithTheSession()
{
    auto session = makeSession();
    Trace kept;
    kept.label = "Before the ferrite";
    kept.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(130)}, 5);
    kept.amplitudes = {30.0, 41.5, 38.0, 35.25, 33.0};
    Trace difference = kept;
    difference.label = "After − before";
    // Trace math leaves a point without a value where only one operand reaches.
    difference.amplitudes = {-1.0, std::numeric_limits<double>::quiet_NaN(), -6.5, -2.0, 0.0};
    session.references = {ReferenceTrace{.trace = kept,
                                         .source = "Kept from the measurement on screen",
                                         .colour = "#1f77b4"},
                          ReferenceTrace{.trace = difference,
                                         .source = "Difference A − B",
                                         .colour = "#d62728",
                                         .visible = false}};

    const auto text = SessionSerializer::toJson(session);
    const auto restored = SessionSerializer::fromJson(text);
    QVERIFY2(restored.has_value(), test::errorText(restored).constData());
    QCOMPARE(restored->references.size(), std::size_t{2});
    QVERIFY(restored->references[0] == session.references[0]);
    const auto& back = restored->references[1];
    QCOMPARE(back.trace.label, std::string{"After − before"});
    QCOMPARE(back.source, std::string{"Difference A − B"});
    QCOMPARE(back.colour, std::string{"#d62728"});
    QVERIFY(!back.visible);
    // Every point is there, the one without a value too: one null must not
    // cost the whole trace.
    QCOMPARE(back.trace.amplitudes.size(), std::size_t{5});
    QVERIFY(std::isnan(back.trace.amplitudes[1]));
    QCOMPARE(back.trace.amplitudes[2], -6.5);
    // The run's own traces are untouched (their time is kept to the millisecond).
    QCOMPARE(restored->traces.size(), session.traces.size());
    QCOMPARE(restored->traces.front().amplitudes, session.traces.front().amplitudes);

    // A file from before references were saved opens with none.
    auto older = text;
    const auto key = older.find("\"references\"");
    QVERIFY(key != std::string::npos);
    older.replace(key, 12, "\"unused_key\"");
    const auto opened = SessionSerializer::fromJson(older);
    QVERIFY2(opened.has_value(), test::errorText(opened).constData());
    QVERIFY(opened->references.empty());
}

void SessionTest::aFastPreviewTakesEachBandInOneSweep()
{
    RunConfiguration config;
    config.span = FrequencyRange{megahertz(30), megahertz(1000)};
    config.phase1Points = 1001;
    config.phase1Detector = Detector::QuasiPeak;
    // The full settings: 120 kHz across 970 MHz takes several sweeps.
    QVERIFY(config.phase1Plan().size() > 1);
    QCOMPARE(config.livePlan().size(), config.phase1Plan().size());

    config.livePreview = true;
    const auto quick = config.livePlan();
    QCOMPARE(quick.size(), std::size_t{1});
    QCOMPARE(quick.front().params.rbw, Hertz{1'000'000});
    QCOMPARE(quick.front().params.detector, Detector::Peak);

    // Zoomed in, the quick look is finer -- never finer than CISPR 16 sets.
    config.span = FrequencyRange{megahertz(95), megahertz(105)};
    QCOMPARE(config.livePlan().front().params.rbw, Hertz{120'000});
    config.span = FrequencyRange{megahertz(95), megahertz(300)};
    QCOMPARE(config.livePlan().front().params.rbw, Hertz{300'000});

    // Bands keep their own commands, swept quickly too.
    config.span = FrequencyRange{kilohertz(150), megahertz(1000)};
    config.sweepSegments = {
        SweepSegment{.range = FrequencyRange{kilohertz(150), megahertz(30)},
                     .detector = Detector::QuasiPeak,
                     .commandBefore = "ROUT:CLOS 1"},
        SweepSegment{.range = FrequencyRange{megahertz(30), megahertz(1000)},
                     .detector = Detector::QuasiPeak,
                     .commandBefore = "ROUT:CLOS 2"},
    };
    const auto banded = config.livePlan();
    QCOMPARE(banded.size(), std::size_t{2});
    QCOMPARE(banded[0].segment, 0);
    QCOMPARE(banded[0].params.rbw, Hertz{30'000});
    QCOMPARE(banded[1].params.rbw, Hertz{1'000'000});
    QCOMPARE(banded[1].params.detector, Detector::Peak);
    // The scan itself is untouched.
    QCOMPARE(config.phase1Plan().front().params.detector, Detector::QuasiPeak);
}

QTEST_APPLESS_MAIN(SessionTest)
#include "SessionTest.moc"

#include <cmath>
#include <cstddef>
#include <limits>
