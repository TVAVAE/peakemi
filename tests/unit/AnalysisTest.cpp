#include "TestSupport.h"

#include <peakemi/core/HarmonicFamilies.h>
#include <peakemi/core/LimitCatalogue.h>
#include <peakemi/core/MeasurementEngine.h>
#include <peakemi/core/RunEstimate.h>
#include <peakemi/core/Session.h>
#include <peakemi/core/TraceMath.h>
#include <peakemi/drivers/SimulatedDriver.h>
#include <peakemi/reporting/CsvExporter.h>
#include <peakemi/ui/CurveEditorDialog.h>
#include <peakemi/ui/PainterPlotBackend.h>
#ifdef PEAKEMI_HAVE_AUDIO
#    include <peakemi/ui/ProbeTone.h>
#endif
#include <peakemi/ui/ResultsDock.h>
#include <peakemi/ui/TracesDock.h>

#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

#include <cmath>
#include <memory>

using namespace peakemi;

namespace {

/// 30 to 100 MHz in 10 MHz steps, rising 1 dB per step from @p base.
[[nodiscard]] Trace ramp(double base, AmplitudeUnit unit = AmplitudeUnit::dBuV)
{
    Trace trace;
    trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(100)}, 8);
    for (int i = 0; i < 8; ++i) {
        trace.amplitudes.push_back(base + i);
    }
    trace.unit = unit;
    trace.label = "ramp";
    return trace;
}

[[nodiscard]] MeasurementPoint pointAt(double frequencyMHz, double level)
{
    MeasurementPoint point;
    point.frequency = megahertz(frequencyMHz);
    point.correctedAmplitude = level;
    point.marginDb = 40.0 - level;
    point.verdict = level > 40.0 ? Verdict::Fail : Verdict::Pass;
    return point;
}

} // namespace

class AnalysisTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void aDraggedBoxZoomsBothAxes();
    void harmonicFamiliesAreFound();
    void aRunIsEstimatedBeforeItStarts();
    void scatteredPeaksMakeNoFamily();
    void theProbeToneRisesWithTheLevel();
    void amplitudeIsInterpolatedBetweenBins();
    void traceMathWorksOnTheFirstTracesAxis();
    void traceMathRefusesWhatCannotBeCombined();
    void exportedTracesReadBack();
    void malformedTraceCsvIsRefused();
    void verifyOnlyRunsSkipTheScan();
    void plotMarkersReadTheMeasurement();
    void aMarkerReadsAnEarlierTrace();
    void remeasuredPointsReplaceTheirPredecessors();
    void referencesBecomeColouredOverlays();
    void editorRoundTripsALimitAndACorrection();
};

void AnalysisTest::initTestCase()
{
    registerMetaTypes();
}

void AnalysisTest::aDraggedBoxZoomsBothAxes()
{
    ui::PainterPlotBackend plot;
    plot.resize(900, 500);
    plot.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plot));
    ui::PlotSeries trace;
    trace.id = QStringLiteral("trace:live");
    trace.role = ui::PlotRole::Trace;
    for (int i = 0; i <= 100; ++i) {
        trace.points.append(QPointF{30e6 + (i * 1e6), 20.0 + (i % 40)});
    }
    plot.setSeries(trace);
    plot.autoScale();
    const QRectF fit = plot.view();

    QTest::mousePress(&plot, Qt::LeftButton, {}, QPoint{300, 220});
    QTest::mouseMove(&plot, QPoint{600, 380});
    QTest::mouseRelease(&plot, Qt::LeftButton, {}, QPoint{600, 380});
    const QRectF zoomed = plot.view();
    QVERIFY(zoomed.left() > fit.left());
    QVERIFY(zoomed.right() < fit.right());
    QVERIFY(zoomed.top() > fit.top());       // the lowest level shown is higher
    QVERIFY(zoomed.bottom() < fit.bottom()); // and the highest lower

    // A click is not a box: nothing moves.
    QTest::mouseClick(&plot, Qt::LeftButton, {}, QPoint{400, 300});
    QCOMPARE(plot.view(), zoomed);

    // Home, or a double-click, fits the measurement again.
    plot.autoScale();
    QCOMPARE(plot.view(), fit);
}

void AnalysisTest::amplitudeIsInterpolatedBetweenBins()
{
    const auto trace = ramp(10.0);
    QCOMPARE(amplitudeAt(trace, megahertz(30)), 10.0);
    QCOMPARE(amplitudeAt(trace, megahertz(100)), 17.0);
    QCOMPARE(amplitudeAt(trace, megahertz(45)), 11.5);
    QVERIFY(std::isnan(amplitudeAt(trace, megahertz(29))));
    QVERIFY(std::isnan(amplitudeAt(trace, megahertz(101))));
}

void AnalysisTest::traceMathWorksOnTheFirstTracesAxis()
{
    auto a = ramp(10.0);
    a.label = "L";
    auto b = ramp(12.0);
    b.label = "N";
    b.amplitudes[3] = 0.0; // N is lower than L at 60 MHz only

    const auto worst = combineTraces(a, b, TraceOperation::Maximum);
    const auto reason = test::errorText(worst);
    QVERIFY2(worst.has_value(), reason.constData());
    QCOMPARE(worst->label, std::string{"max(L, N)"});
    QCOMPARE(worst->amplitudes[0], 12.0);
    QCOMPARE(worst->amplitudes[3], 13.0);
    QCOMPARE(worst->axis, a.axis);

    QCOMPARE(combineTraces(a, b, TraceOperation::Minimum)->amplitudes[3], 0.0);
    QCOMPARE(combineTraces(a, b, TraceOperation::Average)->amplitudes[0], 11.0);
    const auto difference = combineTraces(a, b, TraceOperation::Difference);
    QCOMPARE(difference->amplitudes[0], -2.0);
    QVERIFY(difference->label.find("[dB]") != std::string::npos);

    // Where B has no data, the result has none either.
    Trace narrow = ramp(0.0);
    narrow.axis = FrequencyAxis::linear(FrequencyRange{megahertz(50), megahertz(70)}, 8);
    const auto partial = combineTraces(a, narrow, TraceOperation::Maximum);
    QVERIFY(partial.has_value());
    QVERIFY(std::isnan(partial->amplitudes[0]));
    QVERIFY(std::isfinite(partial->amplitudes[3]));
}

void AnalysisTest::traceMathRefusesWhatCannotBeCombined()
{
    const auto mixed =
        combineTraces(ramp(0.0), ramp(0.0, AmplitudeUnit::dBuV_per_m), TraceOperation::Maximum);
    QVERIFY(!mixed.has_value());
    QVERIFY(mixed.error().detail.find("units") != std::string::npos);

    Trace elsewhere = ramp(0.0);
    elsewhere.axis = FrequencyAxis::linear(FrequencyRange{megahertz(200), megahertz(300)}, 8);
    QVERIFY(!combineTraces(ramp(0.0), elsewhere, TraceOperation::Maximum).has_value());
}

void AnalysisTest::exportedTracesReadBack()
{
    auto trace = ramp(41.25, AmplitudeUnit::dBuV_per_m);
    trace.label = "Before the ferrite";
    trace.detector = Detector::Peak;
    trace.corrected = true;
    const auto csv = reporting::csv::traceToCsv(Session{}, trace);

    const auto back = trace_io::fromCsvText(csv);
    const auto reason = test::errorText(back);
    QVERIFY2(back.has_value(), reason.constData());
    QCOMPARE(back->label, trace.label);
    QCOMPARE(back->unit, AmplitudeUnit::dBuV_per_m);
    QVERIFY(back->corrected);
    QCOMPARE(back->size(), trace.size());
    for (int i = 0; i < trace.size(); ++i) {
        QCOMPARE(back->axis.frequencyAt(i), trace.axis.frequencyAt(i));
        QCOMPARE(back->amplitudes[static_cast<std::size_t>(i)],
                 trace.amplitudes[static_cast<std::size_t>(i)]);
    }

    // A bare two-column file reads too, taking its unit from the header.
    const auto bare =
        trace_io::fromCsvText("frequency_hz,amplitude_dBuA\n150000,20\n300000,25.5\n");
    QVERIFY(bare.has_value());
    QCOMPARE(bare->unit, AmplitudeUnit::dBuA);
    QCOMPARE(bare->amplitudes[1], 25.5);
}

void AnalysisTest::malformedTraceCsvIsRefused()
{
    QVERIFY(!trace_io::fromCsvText("100,1\n50,2\n").has_value()); // descending
    QVERIFY(!trace_io::fromCsvText("100,1\n200,abc\n").has_value());
    QVERIFY(!trace_io::fromCsvText("100,1\n").has_value()); // one point
    QVERIFY(!trace_io::fromCsvText("-5,1\n200,2\n").has_value());
}

void AnalysisTest::verifyOnlyRunsSkipTheScan()
{
    RunConfiguration config;
    config.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    config.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    config.verificationDetector = Detector::QuasiPeak;
    config.dwellTime = std::chrono::milliseconds{20};
    config.verificationSpan = Hertz{0};
    config.autosave = false;
    config.passes = 3; // ignored: re-measuring is one pass
    config.verifyOnly = {megahertz(48), megahertz(667)};

    auto driver = std::make_shared<drivers::SimulatedDriver>();
    QVERIFY(driver->open(nullptr).has_value());
    MeasurementEngine engine;
    engine.setDriver(driver);
    engine.setConfiguration(config);

    QSignalSpy traces{&engine, &MeasurementEngine::traceAcquired};
    QSignalSpy peaks{&engine, &MeasurementEngine::peaksFlagged};
    QSignalSpy points{&engine, &MeasurementEngine::pointMeasured};
    QSignalSpy finished{&engine, &MeasurementEngine::runFinished};
    QSignalSpy failed{&engine, &MeasurementEngine::runFailed};
    engine.start();

    QCOMPARE(failed.count(), 0);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(traces.count(), 0); // no scan
    QCOMPARE(peaks.count(), 0);
    QCOMPARE(points.count(), 2);
    const auto session = finished.front().front().value<Session>();
    QCOMPARE(session.results.size(), std::size_t{2});
    QCOMPARE(session.results[0].frequency, megahertz(48));
    QCOMPARE(session.results[1].frequency, megahertz(667));
    QCOMPARE(session.results[0].detector, Detector::QuasiPeak);
}

void AnalysisTest::plotMarkersReadTheMeasurement()
{
    ui::PainterPlotBackend plot;
    plot.resize(800, 400);
    QVERIFY(std::isnan(plot.measuredAmplitudeAt(50e6))); // nothing measured yet

    ui::PlotSeries trace;
    trace.id = QStringLiteral("trace:live");
    trace.role = ui::PlotRole::Trace;
    for (int i = 0; i <= 100; ++i) {
        trace.points.append(QPointF{30e6 + i * 1e6, i == 40 ? 60.0 : 20.0});
    }
    plot.setSeries(trace);
    QCOMPARE(plot.measuredAmplitudeAt(70e6), 60.0);
    QCOMPARE(plot.measuredAmplitudeAt(70.2e6), 60.0); // nearest bin

    plot.placeUserMarker(2, 50e6);
    plot.placeUserMarker(1, 70e6);
    QCOMPARE(plot.userMarkers().size(), 2);
    QCOMPARE(plot.userMarkers().front().number, 1); // kept in number order
    plot.placeUserMarker(1, 80e6);                  // moving M1 replaces it
    QCOMPARE(plot.userMarkers().size(), 2);
    QCOMPARE(plot.userMarkers().front().frequency, 80e6);

    // Overlays and markers are drawn without trouble, and markers survive
    // the measurement being cleared.
    plot.setOverlaySeries({trace});
    QVERIFY(!plot.renderToImage(QSize{800, 400}).isNull());
    plot.clearSeries();
    QCOMPARE(plot.userMarkers().size(), 2);
    plot.clearUserMarkers();
    QVERIFY(plot.userMarkers().isEmpty());
}

void AnalysisTest::aMarkerReadsAnEarlierTrace()
{
    ui::PainterPlotBackend plot;
    plot.resize(800, 400);
    // The measurement peaks at 70 MHz; the reference measured before the fix
    // at 90 MHz, and higher.
    ui::PlotSeries trace;
    trace.id = QStringLiteral("trace:live");
    trace.label = QStringLiteral("Live");
    trace.role = ui::PlotRole::Trace;
    ui::PlotSeries before;
    before.id = QStringLiteral("reference:0");
    before.label = QStringLiteral("Before fix");
    ui::PlotSeries limit;
    limit.id = QStringLiteral("limit");
    limit.label = QStringLiteral("Class B");
    limit.role = ui::PlotRole::Limit;
    for (int i = 0; i <= 100; ++i) {
        const double frequency = 30e6 + i * 1e6;
        trace.points.append(QPointF{frequency, i == 40 ? 60.0 : 20.0});
        before.points.append(QPointF{frequency, i == 60 ? 75.0 : 25.0});
        limit.points.append(QPointF{frequency, 40.0});
    }
    plot.setSeries(trace);
    plot.setSeries(limit);
    plot.setOverlaySeries({before});
    plot.setFrequencyRange(FrequencyRange{megahertz(30), megahertz(130)});

    // The reference can be chosen, the limit cannot.
    QCOMPARE(plot.markerTraces(), QStringList{QStringLiteral("Before fix")});

    const int number = plot.addUserMarker(90e6, QStringLiteral("Before fix"));
    QCOMPARE(number, 1);
    QCOMPARE(plot.userMarkers().front().trace, QStringLiteral("Before fix"));
    QCOMPARE(plot.userMarkerLevel(plot.userMarkers().front()), 75.0);

    // The peak keys search the marker's own trace.
    plot.placeUserMarker(1, 50e6);
    QCOMPARE(plot.userMarkers().front().trace, QStringLiteral("Before fix")); // kept
    plot.peakSearch(1);
    QCOMPARE(plot.userMarkers().front().frequency, 90e6);
    const auto peaks = plot.peaksInView(QStringLiteral("Before fix"));
    QCOMPARE(peaks.size(), 1);
    QCOMPARE(peaks.front().x(), 90e6);

    // Back on the measurement, it reads that at the same frequency.
    QSignalSpy changed{&plot, &ui::PainterPlotBackend::userMarkersChanged};
    plot.setUserMarkerTrace(1, {});
    QCOMPARE(changed.count(), 1);
    QCOMPARE(plot.userMarkerLevel(plot.userMarkers().front()), 20.0);
    plot.peakSearch(1);
    QCOMPARE(plot.userMarkers().front().frequency, 70e6);

    // A reference taken off the graph leaves its marker reading nothing,
    // never another trace.
    plot.setUserMarkerTrace(1, QStringLiteral("Before fix"));
    plot.setOverlaySeries({});
    QVERIFY(std::isnan(plot.userMarkerLevel(plot.userMarkers().front())));
    QVERIFY(!plot.renderToImage(QSize{800, 400}).isNull());
}

void AnalysisTest::remeasuredPointsReplaceTheirPredecessors()
{
    ui::ResultsDock dock;
    dock.setPoints({pointAt(100.0, 45.0), pointAt(200.0, 30.0)});

    // Re-measured 50 kHz away -- within the drift tolerance -- and now passing.
    dock.mergePoints({pointAt(100.05, 38.0)}, kilohertz(100));
    QCOMPARE(dock.points().size(), std::size_t{2});
    QCOMPARE(dock.points()[0].frequency, megahertz(100.05));
    QCOMPARE(dock.points()[0].correctedAmplitude, 38.0);

    // A frequency nothing was measured at before is added, in order.
    dock.mergePoints({pointAt(150.0, 33.0)}, kilohertz(100));
    QCOMPARE(dock.points().size(), std::size_t{3});
    QCOMPARE(dock.points()[1].frequency, megahertz(150));
}

void AnalysisTest::referencesBecomeColouredOverlays()
{
    ui::TracesDock dock;
    QSignalSpy changed{&dock, &ui::TracesDock::overlaysChanged};
    auto before = ramp(30.0);
    before.label = "Before";
    auto after = ramp(25.0);
    after.label = "After";
    dock.addReference(before, QStringLiteral("test"));
    dock.addReference(after, QStringLiteral("test"));
    QCOMPARE(changed.count(), 2);

    const auto overlays = dock.overlaySeries();
    QCOMPARE(overlays.size(), 2);
    QCOMPARE(overlays[0].label, QStringLiteral("Before"));
    QCOMPARE(overlays[0].points.size(), 8);
    QVERIFY(overlays[0].colour != overlays[1].colour);
    QCOMPARE(overlays[0].role, ui::PlotRole::Custom);

    // Picked in the list and removed, as by hand.
    dock.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dock));
    auto* list = dock.findChild<QListWidget*>(QStringLiteral("referenceTraces"));
    auto* remove = dock.findChild<QPushButton*>(QStringLiteral("removeReference"));
    QVERIFY(list != nullptr && remove != nullptr);
    QVERIFY(!remove->isEnabled());
    const QRect first = list->visualItemRect(list->item(0));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, first.center());
    QCOMPARE(list->selectedItems().size(), 1);
    QVERIFY(remove->isEnabled());
    QTest::mouseClick(remove, Qt::LeftButton);
    QCOMPARE(dock.referenceCount(), 1);
    QCOMPARE(dock.overlaySeries().size(), 1);
    QCOMPARE(dock.overlaySeries()[0].label, QStringLiteral("After"));

    // The Delete key in the list removes the one picked.
    list->setFocus();
    list->setCurrentRow(0);
    QTest::keyClick(list, Qt::Key_Delete);
    QCOMPARE(dock.referenceCount(), 0);
}

void AnalysisTest::editorRoundTripsALimitAndACorrection()
{
    const auto builtIn = *builtInLimitLine("CISPR 32 Class B conducted (QP)");
    ui::CurveEditorDialog limitEditor{ui::CurveEditorDialog::Mode::Limit};
    limitEditor.setLimit(builtIn);
    const auto limit = limitEditor.limit();
    QCOMPARE(limit.name, builtIn.name);
    QCOMPARE(limit.detector, builtIn.detector);
    QCOMPARE(limit.unit, builtIn.unit);
    QVERIFY(!limit.builtIn); // an edited limit is never a catalogue entry
    QCOMPARE(limit.points.size(), builtIn.points.size());
    for (std::size_t i = 0; i < limit.points.size(); ++i) {
        QCOMPARE(limit.points[i].frequency, builtIn.points[i].frequency);
        QCOMPARE(limit.points[i].amplitude, builtIn.points[i].amplitude);
        QCOMPARE(limit.points[i].interpolationToNext, builtIn.points[i].interpolationToNext);
    }
    QVERIFY(limit.validate().has_value());

    CorrectionTable cable{.name = "RG-58 2 m",
                          .kind = CorrectionKind::CableLoss,
                          .enabled = false,
                          .points = {{megahertz(0.15), 0.1}, {megahertz(30), 0.4}}};
    ui::CurveEditorDialog correctionEditor{ui::CurveEditorDialog::Mode::Correction};
    correctionEditor.setCorrection(cable);
    QCOMPARE(correctionEditor.correction(), cable);
}

void AnalysisTest::aRunIsEstimatedBeforeItStarts()
{
    RunConfiguration config;
    config.span = FrequencyRange{megahertz(30), gigahertz(1.0)};
    config.phase1Points = 1001;
    config.limits = {*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    config.verificationDetector = Detector::QuasiPeak;
    config.dwellTime = std::chrono::milliseconds{1000};
    config.peaks.maximumCount = 6;
    const auto segments = static_cast<int>(config.phase1Plan().size());
    QVERIFY(segments > 1);

    // Every sweep 4.5 s by the analyzer's own account, as the FSL said.
    const auto fromAnalyzer = estimateRun(
        config, [](const SweepParams&) { return std::optional{std::chrono::milliseconds{4500}}; });
    QVERIFY(fromAnalyzer.fromAnalyzer);
    QCOMPARE(fromAnalyzer.segments, segments);
    QCOMPARE(fromAnalyzer.scan, std::chrono::milliseconds{4800} * segments); // + transfer
    QCOMPARE(fromAnalyzer.peaks, 6);
    QCOMPARE(fromAnalyzer.detectors, 1);
    QCOMPARE(fromAnalyzer.verify, std::chrono::milliseconds{1500} * 6); // dwell + commands
    QCOMPARE(fromAnalyzer.total(), fromAnalyzer.scan + fromAnalyzer.verify);

    // Without an analyzer: the rule of thumb, said to be rough.
    const auto rough = estimateRun(config, {});
    QVERIFY(!rough.fromAnalyzer);
    QVERIFY(rough.scan > std::chrono::milliseconds{0});
    // 108 MHz at 120 kHz with EMI filters, the FSL's 4.5 s: the rule is close.
    SweepParams fsl;
    fsl.span = FrequencyRange{megahertz(30), megahertz(138)};
    fsl.rbw = kilohertz(120);
    const auto guessed = roughSweepTime(fsl);
    QVERIFY2(guessed >= std::chrono::milliseconds{3000} &&
                 guessed <= std::chrono::milliseconds{6000},
             qPrintable(QString::number(guessed.count())));

    // Re-measuring chosen peaks: no scan.
    config.verifyOnly = {megahertz(48), megahertz(96)};
    const auto remeasure = estimateRun(config, {});
    QCOMPARE(remeasure.segments, 0);
    QCOMPARE(remeasure.peaks, 2);
}

void AnalysisTest::harmonicFamiliesAreFound()
{
    // A 25 MHz clock seen at 8 of its harmonics, each a little off as a scan
    // with a 240 kHz step reads it; a 27.12 MHz one at odd harmonics only, as
    // a square wave has them; and three peaks belonging to neither.
    std::vector<EmissionPeak> peaks;
    peaks.reserve(16);
    const std::vector<std::pair<int, double>> clock{
        {2, 0.05}, {3, -0.08}, {4, 0.1}, {6, -0.04}, {8, 0.07}, {9, -0.1}, {12, 0.02}, {16, -0.06}};
    for (const auto& [n, offsetMhz] : clock) {
        peaks.push_back(EmissionPeak{.frequency = megahertz(25.0 * n + offsetMhz),
                                     .verdict = n < 8 ? Verdict::Fail : Verdict::Pass});
    }
    for (const int n : {3, 5, 7, 9, 11}) {
        peaks.push_back(
            EmissionPeak{.frequency = megahertz(27.12 * n + 0.03), .verdict = Verdict::Marginal});
    }
    for (const double stray : {97.3, 441.7, 871.4}) {
        peaks.push_back(EmissionPeak{.frequency = megahertz(stray), .verdict = Verdict::Pass});
    }

    const auto families = findHarmonicFamilies(peaks, HarmonicSearch{.tolerance = kilohertz(250)});
    QVERIFY(families.size() >= 2);

    // The clock itself, not half of it, though half explains the same peaks.
    const auto& first = families.front();
    QVERIFY2(std::abs(toMegahertz(first.fundamental) - 25.0) < 0.02,
             qPrintable(QString::number(toMegahertz(first.fundamental))));
    QCOMPARE(first.members.size(), clock.size());
    QCOMPARE(first.members.front().harmonic, 2);
    QCOMPARE(first.members.back().harmonic, 16);
    QCOMPARE(first.expected, 15);
    QCOMPARE(first.failingOrMarginal(), 4); // harmonics 2, 3, 4 and 6

    const auto& second = families[1];
    QVERIFY2(std::abs(toMegahertz(second.fundamental) - 27.12) < 0.05,
             qPrintable(QString::number(toMegahertz(second.fundamental))));
    QCOMPARE(second.members.size(), std::size_t{5});
    QCOMPARE(second.failingOrMarginal(), 5);

    // No peak is in two families.
    for (const auto& member : second.members) {
        for (const auto& other : first.members) {
            QVERIFY(member.peak.frequency != other.peak.frequency);
        }
    }
}

void AnalysisTest::scatteredPeaksMakeNoFamily()
{
    QVERIFY(findHarmonicFamilies({}, HarmonicSearch{.tolerance = kilohertz(250)}).empty());
    // Two harmonics are not a family.
    const std::vector<EmissionPeak> two{{.frequency = megahertz(50)}, {.frequency = megahertz(75)}};
    QVERIFY(findHarmonicFamilies(two, HarmonicSearch{.tolerance = kilohertz(250)}).empty());
    // Peaks with no common fundamental worth the name.
    const std::vector<EmissionPeak> scattered{{.frequency = megahertz(31.7)},
                                              {.frequency = megahertz(88.1)},
                                              {.frequency = megahertz(143.9)},
                                              {.frequency = megahertz(402.6)},
                                              {.frequency = megahertz(719.3)}};
    const auto families =
        findHarmonicFamilies(scattered, HarmonicSearch{.tolerance = kilohertz(50)});
    QVERIFY2(families.empty(),
             qPrintable(families.empty()
                            ? QString{}
                            : QString::number(toMegahertz(families.front().fundamental))));
}

void AnalysisTest::theProbeToneRisesWithTheLevel()
{
#ifdef PEAKEMI_HAVE_AUDIO
    using ui::ProbeTone;
    // The bottom of the levels heard, the top, and evenly in octaves between.
    QCOMPARE(ProbeTone::pitchFor(20.0, 20.0, 50.0), ProbeTone::LowestPitch);
    QCOMPARE(ProbeTone::pitchFor(50.0, 20.0, 50.0), ProbeTone::HighestPitch);
    // Half way in dB is 1.5 of the 3 octaves up: 220 Hz x 2^1.5.
    QVERIFY(std::abs(ProbeTone::pitchFor(35.0, 20.0, 50.0) -
                     ProbeTone::LowestPitch * std::pow(2.0, 1.5)) < 0.01);
    QCOMPARE(ProbeTone::pitchFor(99.0, 20.0, 50.0), ProbeTone::HighestPitch); // clamped
    // One reading: the middle.
    QVERIFY(ProbeTone::pitchFor(30.0, 30.0, 30.0) > ProbeTone::LowestPitch);

    // The generator plays what it is set to: count the zero crossings of a
    // second of its samples, once it has faded in and glided to the pitch.
    ui::ToneGenerator generator;
    QVERIFY(generator.open(QIODevice::ReadOnly));
    generator.setPitch(1000.0);
    const auto readSamples = [&](int count) {
        const qsizetype wanted = qsizetype{count} * 2;
        QByteArray bytes;
        while (bytes.size() < wanted) {
            bytes.append(generator.read(wanted - bytes.size()));
        }
        return bytes;
    };
    readSamples(ui::ToneGenerator::SampleRate); // settle
    const auto second = readSamples(ui::ToneGenerator::SampleRate);
    const auto* samples = reinterpret_cast<const qint16*>(second.constData());
    int crossings = 0;
    for (int i = 1; i < ui::ToneGenerator::SampleRate; ++i) {
        if ((samples[i - 1] < 0) != (samples[i] < 0)) {
            ++crossings;
        }
    }
    QVERIFY2(std::abs(crossings - 2000) < 20, qPrintable(QString::number(crossings)));

    // Silenced, it fades out to nothing.
    generator.setPitch(0.0);
    readSamples(ui::ToneGenerator::SampleRate / 2);
    const auto quiet = readSamples(1000);
    const auto* tail = reinterpret_cast<const qint16*>(quiet.constData());
    QVERIFY(std::all_of(tail, tail + 1000, [](qint16 sample) { return std::abs(sample) < 10; }));
#else
    QSKIP("Built without Qt Multimedia");
#endif
}

QTEST_MAIN(AnalysisTest)
#include "AnalysisTest.moc"
