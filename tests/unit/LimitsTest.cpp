#include "TestSupport.h"

#include <peakemi/core/LimitCatalogue.h>
#include <peakemi/core/LimitEvaluator.h>
#include <peakemi/core/LimitLine.h>
#include <peakemi/core/LimitLineIo.h>
#include <peakemi/core/MeasurementUncertainty.h>
#include <peakemi/core/NoiseFloor.h>
#include <peakemi/core/RadioBands.h>
#include <peakemi/core/RunConfiguration.h>

#include <QTest>

#include <cmath>
#include <cstdint>
#include <set>

using namespace peakemi;

namespace {

[[nodiscard]] LimitLine makeLine()
{
    LimitLine line;
    line.name = "test";
    line.unit = AmplitudeUnit::dBuV;
    line.points = {
        LimitPoint{kilohertz(150), 66.0, Interpolation::LogFrequency},
        LimitPoint{kilohertz(500), 56.0, Interpolation::Step},
        LimitPoint{megahertz(5), 60.0, Interpolation::Step},
        LimitPoint{megahertz(30), 60.0, Interpolation::Step},
    };
    return line;
}

} // namespace

class LimitsTest : public QObject
{
    Q_OBJECT

private slots:
    void undefinedOutsideCoverage();
    void logarithmicInterpolationFollowsCispr();
    void stepSegmentsHoldTheirValue();
    void linearInterpolationIsLinear();
    void validationCatchesBadInput();
    void catalogueIsSelfConsistent();
    void evaluatorPicksTheWorstLimit();
    void evaluatorClassifiesVerdicts();
    void eachDetectorIsJudgedAgainstItsOwnLimit();
    void theCatalogueCoversMoreStandards();
    void theNoiseFloorIsHeldAgainstTheLimit();
    void aLessCertainBenchJudgesItsReadingsRaised();
    void radioBandsNameTheTransmitters();
    void bothDetectorsAreVerifiedForAPairOfLimits();
    void worstCasePerBand();
    void csvRoundTrip();
    void jsonRoundTrip();
    void csvRejectsGarbage();
    void csvRejectsUnrepresentableFrequencies();
};

void LimitsTest::undefinedOutsideCoverage()
{
    const auto line = makeLine();
    QVERIFY(std::isnan(line.evaluateAt(kilohertz(100))));
    QVERIFY(std::isnan(line.evaluateAt(megahertz(31))));
    QVERIFY(line.covers(megahertz(1)));
    QCOMPARE(line.coverage().start.value(), 150'000);
    QCOMPARE(line.coverage().stop.value(), 30'000'000);
}

void LimitsTest::logarithmicInterpolationFollowsCispr()
{
    const auto line = makeLine();
    QCOMPARE(line.evaluateAt(kilohertz(150)), 66.0);
    QCOMPARE(line.evaluateAt(kilohertz(500)), 56.0);

    // At the geometric mean of 150 kHz and 500 kHz the limit is exactly halfway
    // between 66 and 56 dBuV, which is what "linear over log f" means.
    const auto geometricMean = hertz(static_cast<std::int64_t>(std::sqrt(150e3 * 500e3)));
    QVERIFY(std::abs(line.evaluateAt(geometricMean) - 61.0) < 0.01);
}

void LimitsTest::stepSegmentsHoldTheirValue()
{
    const auto line = makeLine();
    QCOMPARE(line.evaluateAt(megahertz(1)), 56.0);
    QCOMPARE(line.evaluateAt(megahertz(4)), 56.0);
    QCOMPARE(line.evaluateAt(hertz(4'999'999)), 56.0);

    // The band edge at 5 MHz is a genuine discontinuity, not a ramp: the CISPR
    // conducted limit steps from 56 to 60 dBuV and stays there to 30 MHz.
    QCOMPARE(line.evaluateAt(megahertz(5)), 60.0);
    QCOMPARE(line.evaluateAt(megahertz(20)), 60.0);
    QCOMPARE(line.evaluateAt(megahertz(30)), 60.0);
}

void LimitsTest::linearInterpolationIsLinear()
{
    LimitLine line;
    line.points = {LimitPoint{megahertz(30), 30.0, Interpolation::Linear},
                   LimitPoint{megahertz(230), 50.0, Interpolation::Linear}};
    QCOMPARE(line.evaluateAt(megahertz(130)), 40.0);
}

void LimitsTest::validationCatchesBadInput()
{
    LimitLine tooShort;
    tooShort.points = {LimitPoint{megahertz(30), 30.0}};
    QCOMPARE(tooShort.validate().error().code, ErrorCode::InvalidConfiguration);

    LimitLine unordered;
    unordered.points = {LimitPoint{megahertz(230), 30.0}, LimitPoint{megahertz(30), 40.0}};
    QVERIFY(!unordered.validate().has_value());
    unordered.sortPoints();
    QVERIFY(unordered.validate().has_value());

    QVERIFY(makeLine().validate().has_value());
}

void LimitsTest::catalogueIsSelfConsistent()
{
    const auto catalogue = builtInLimitLines();
    QVERIFY(catalogue.size() >= 8);
    for (const auto& line : catalogue) {
        QVERIFY2(line.validate().has_value(), line.name.c_str());
        QVERIFY2(!line.standard.empty(), line.name.c_str());
        QVERIFY(line.builtIn);
    }

    const auto conducted = builtInLimitLine("CISPR 32 Class B conducted (QP)");
    QVERIFY(conducted.has_value());
    QCOMPARE(conducted->evaluateAt(kilohertz(150)), 66.0);
    QCOMPARE(conducted->evaluateAt(megahertz(1)), 56.0);
    QCOMPARE(conducted->evaluateAt(megahertz(10)), 60.0);
    QCOMPARE(conducted->unit, AmplitudeUnit::dBuV);

    const auto classB = builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)");
    QVERIFY(classB.has_value());
    QCOMPARE(classB->evaluateAt(megahertz(100)), 30.0);
    QCOMPARE(classB->evaluateAt(megahertz(500)), 37.0);
    QCOMPARE(classB->unit, AmplitudeUnit::dBuV_per_m);
    QCOMPARE(classB->measurementDistanceMetres, 10.0);

    QVERIFY(!builtInLimitLine("does not exist").has_value());
    QCOMPARE(builtInLimitLineNames().size(), catalogue.size());
}

void LimitsTest::evaluatorPicksTheWorstLimit()
{
    LimitLine strict;
    strict.name = "strict";
    strict.points = {LimitPoint{megahertz(30), 30.0, Interpolation::Step},
                     LimitPoint{gigahertz(1.0), 30.0}};
    LimitLine relaxed;
    relaxed.name = "relaxed";
    relaxed.points = {LimitPoint{megahertz(30), 40.0, Interpolation::Step},
                      LimitPoint{gigahertz(1.0), 40.0}};

    const LimitEvaluator evaluator{{relaxed, strict}, 6.0};
    const auto result = evaluator.evaluate(megahertz(100), 28.0);
    QCOMPARE(result.limit, 30.0);
    QCOMPARE(result.marginDb, 2.0);
    QCOMPARE(result.limitIndex, 1); // the strict line, not the first one
    QCOMPARE(result.verdict, Verdict::Marginal);
}

void LimitsTest::evaluatorClassifiesVerdicts()
{
    LimitLine line;
    line.points = {LimitPoint{megahertz(30), 40.0, Interpolation::Step},
                   LimitPoint{gigahertz(1.0), 40.0}};
    const LimitEvaluator evaluator{{line}, 6.0};

    QCOMPARE(evaluator.evaluate(megahertz(100), 30.0).verdict, Verdict::Pass);
    QCOMPARE(evaluator.evaluate(megahertz(100), 36.0).verdict, Verdict::Marginal);
    QCOMPARE(evaluator.evaluate(megahertz(100), 41.0).verdict, Verdict::Fail);
    QCOMPARE(evaluator.evaluate(megahertz(10), 41.0).verdict, Verdict::Unknown);
}

void LimitsTest::radioBandsNameTheTransmitters()
{
    const auto name = [](Hertz frequency) {
        const auto* band = radioBandAt(frequency);
        return band != nullptr ? std::string{band->name} : std::string{};
    };
    QCOMPARE(name(megahertz(98)), std::string{"FM broadcast"});
    QCOMPARE(name(megahertz(940)), std::string{"GSM / LTE 900"});
    QCOMPARE(name(Hertz{13'560'000}), std::string{"ISM 13.56 MHz"});
    QCOMPARE(name(megahertz(50)), std::string{});
    // In frequency order, none overlapping the next.
    const auto bands = radioBands();
    for (std::size_t i = 1; i < bands.size(); ++i) {
        QVERIFY(bands[i - 1].range.stop <= bands[i].range.start);
        QVERIFY(bands[i].range.isValid());
    }
}

void LimitsTest::aLessCertainBenchJudgesItsReadingsRaised()
{
    using enum EmissionKind;
    QCOMPARE(cisprUncertainty(kilohertz(100), Conducted), std::optional<double>{3.8});
    QCOMPARE(cisprUncertainty(megahertz(1), Conducted), std::optional<double>{3.4});
    QCOMPARE(cisprUncertainty(megahertz(100), Radiated), std::optional<double>{6.3});
    QCOMPARE(cisprUncertainty(gigahertz(3.0), Radiated), std::optional<double>{5.2});
    QVERIFY(!cisprUncertainty(megahertz(100), Conducted).has_value());

    // 5 dB on a conducted bench is 1.6 dB more than U_cispr; on a radiated
    // one it is within it.
    QVERIFY(std::abs(uncertaintyAllowance(5.0, megahertz(1), Conducted) - 1.6) < 1e-9);
    QCOMPARE(uncertaintyAllowance(5.0, megahertz(100), Radiated), 0.0);
    QCOMPARE(uncertaintyAllowance(std::nullopt, megahertz(1), Conducted), 0.0);

    // 1 dB under the 56 dBuV quasi-peak limit at 1 MHz: a pass as measured, a
    // fail on a bench 1.6 dB less certain than the standard allows.
    const LimitEvaluator evaluator{{*builtInLimitLine("CISPR 32 Class B conducted (QP)")}, 6.0};
    const auto asMeasured =
        judgeWithUncertainty(evaluator, megahertz(1), 55.0, Detector::QuasiPeak, std::nullopt);
    QCOMPARE(asMeasured.marginDb, 1.0);
    QVERIFY(asMeasured.verdict != Verdict::Fail);
    double allowance = 0.0;
    const auto raised =
        judgeWithUncertainty(evaluator, megahertz(1), 55.0, Detector::QuasiPeak, 5.0, &allowance);
    QVERIFY(std::abs(allowance - 1.6) < 1e-9);
    QVERIFY(std::abs(raised.marginDb + 0.6) < 1e-9);
    QCOMPARE(raised.verdict, Verdict::Fail);
    QCOMPARE(raised.amplitude, 55.0); // the reading itself as measured
}

void LimitsTest::theNoiseFloorIsHeldAgainstTheLimit()
{
    const std::vector<LimitLine> limits{*builtInLimitLine("CISPR 32 Class B radiated 10 m (QP)")};
    // A floor of 20 dBuV/m, rising to 27 over 100 - 120 MHz: 3 dB under the
    // 30 dBuV/m limit there.
    Trace floor;
    floor.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(230)}, 201);
    floor.amplitudes.assign(201, 20.0);
    for (int i = 70; i <= 90; ++i) {
        floor.amplitudes[static_cast<std::size_t>(i)] = 27.0;
    }
    const auto check = checkNoiseFloor(floor, limits);
    QVERIFY(check.valid);
    QCOMPARE(check.worstMarginDb, 3.0);
    QCOMPARE(check.worstFrequency, megahertz(100));
    QCOMPARE(check.limitName, limits.front().name);
    QVERIFY(!check.sufficient());
    QCOMPARE(check.tooClose.size(), std::size_t{1});
    QCOMPARE(check.tooClose.front().start, megahertz(100));
    QCOMPARE(check.tooClose.front().stop, megahertz(120));

    floor.amplitudes.assign(201, 20.0);
    QVERIFY(checkNoiseFloor(floor, limits).sufficient());
    // No limit above 1 GHz covers a scan to 230 MHz.
    QVERIFY(!checkNoiseFloor(floor, {*builtInLimitLine("CISPR 32 Class B above 1 GHz 3 m (AV)")})
                 .valid);
}

void LimitsTest::theCatalogueCoversMoreStandards()
{
    // Every entry can be used, and none shares a name.
    std::set<std::string> names;
    for (const auto& line : builtInLimitLines()) {
        QVERIFY2(line.validate().has_value(), line.name.c_str());
        QVERIFY2(names.insert(line.name).second, line.name.c_str());
    }
    const auto at = [](const char* name, Hertz frequency) {
        const auto line = builtInLimitLine(name);
        return line ? line->evaluateAt(frequency) : -1.0;
    };
    // Spot values from the standards' tables.
    QCOMPARE(at("CISPR 14-1 conducted (AV)", kilohertz(150)), 59.0);
    QCOMPARE(at("CISPR 14-1 conducted (QP)", megahertz(10)), 60.0);
    QCOMPARE(at("CISPR 15 conducted (QP)", kilohertz(20)), 110.0);
    QCOMPARE(at("CISPR 15 conducted (QP)", kilohertz(50)), 90.0);
    QVERIFY(std::abs(at("CISPR 15 conducted (QP)", kilohertz(149)) - 80.0) < 0.1);
    QCOMPARE(at("CISPR 15 conducted (QP)", kilohertz(150)), 66.0);
    QCOMPARE(at("CISPR 11 Class A conducted (AV)", megahertz(1)), 60.0);
    QCOMPARE(at("CISPR 11 Class B radiated 10 m (QP)", megahertz(300)), 37.0);
    QCOMPARE(at("CISPR 32 Class B radiated 3 m (QP)", megahertz(100)), 40.0);
    QCOMPARE(at("CISPR 32 Class B above 1 GHz 3 m (PK)", gigahertz(4.0)), 74.0);
    QCOMPARE(at("FCC Part 15B Class B conducted (AV)", megahertz(10)), 50.0);
    QCOMPARE(at("EN 61000-6-4 radiated 10 m (QP)", megahertz(100)), 40.0);
    QCOMPARE(at("MIL-STD-461G CE102 28 V (PK)", kilohertz(10)), 94.0);
    QCOMPARE(at("MIL-STD-461G CE102 28 V (PK)", megahertz(5)), 60.0);
    // Log-frequency interpolation: halfway in log f is halfway in dB.
    const double middle = std::sqrt(10e3 * 500e3);
    QVERIFY(std::abs(at("MIL-STD-461G CE102 28 V (PK)", Hertz{static_cast<std::int64_t>(middle)}) -
                     77.0) < 0.01);
}

void LimitsTest::eachDetectorIsJudgedAgainstItsOwnLimit()
{
    LimitLine quasiPeak;
    quasiPeak.name = "QP";
    quasiPeak.detector = Detector::QuasiPeak;
    quasiPeak.points = {LimitPoint{kilohertz(150), 66.0, Interpolation::Step},
                        LimitPoint{megahertz(30), 66.0}};
    LimitLine average = quasiPeak;
    average.name = "AV";
    average.detector = Detector::Average;
    average.points = {LimitPoint{kilohertz(150), 56.0, Interpolation::Step},
                      LimitPoint{megahertz(30), 56.0}};
    const LimitEvaluator evaluator{{quasiPeak, average}, 6.0};

    // A quasi-peak reading of 60 dB passes its 66 dB limit, though it is
    // above the average one; an average reading of 58 dB fails 56 dB.
    const auto qp = evaluator.evaluate(megahertz(1), 60.0, Detector::QuasiPeak);
    QCOMPARE(qp.limitIndex, 0);
    QCOMPARE(qp.marginDb, 6.0);
    QCOMPARE(qp.verdict, Verdict::Pass);
    const auto av = evaluator.evaluate(megahertz(1), 58.0, Detector::Average);
    QCOMPARE(av.limitIndex, 1);
    QCOMPARE(av.verdict, Verdict::Fail);

    // A peak reading has no limit of its own: the strictest one judges it.
    const auto peak = evaluator.evaluate(megahertz(1), 60.0, Detector::Peak);
    QCOMPARE(peak.limitIndex, 1);
    QCOMPARE(peak.verdict, Verdict::Fail);
}

void LimitsTest::bothDetectorsAreVerifiedForAPairOfLimits()
{
    RunConfiguration config;
    config.verificationDetector = Detector::QuasiPeak;
    QCOMPARE(config.verificationDetectors(), std::vector<Detector>{Detector::QuasiPeak});

    LimitLine average;
    average.detector = Detector::Average;
    LimitLine peak;
    peak.detector = Detector::Peak;
    config.limits = {peak, average};
    QCOMPARE(config.verificationDetectors(),
             (std::vector<Detector>{Detector::QuasiPeak, Detector::Average}));
    QCOMPARE(config.phase2SweepParams(megahertz(1), Detector::Average).detector, Detector::Average);
}

void LimitsTest::worstCasePerBand()
{
    LimitLine line;
    line.points = {LimitPoint{megahertz(30), 40.0, Interpolation::Step},
                   LimitPoint{gigahertz(1.0), 40.0}};
    const LimitEvaluator evaluator{{line}, 6.0};

    Trace trace;
    trace.axis = FrequencyAxis::linear(FrequencyRange{megahertz(30), megahertz(1030)}, 101);
    trace.amplitudes.assign(101, 10.0);
    trace.amplitudes[10] = 39.0; // small margin, low band
    trace.amplitudes[90] = 45.0; // failing, high band

    const auto margins = evaluator.evaluateTrace(trace);
    const auto worst = worstCase(margins);
    QVERIFY(worst.valid);
    QCOMPARE(worst.result.marginDb, -5.0);

    const auto lowBand = worstCaseInBand(margins, FrequencyRange{megahertz(30), megahertz(300)});
    QVERIFY(lowBand.valid);
    QCOMPARE(lowBand.result.marginDb, 1.0);
}

void LimitsTest::csvRoundTrip()
{
    const auto original = makeLine();
    const auto text = limit_io::toCsvText(original);
    const auto parsed = limit_io::fromCsvText(text);
    const auto reason = test::errorText(parsed);
    QVERIFY2(parsed.has_value(), reason.constData());
    QCOMPARE(parsed->points.size(), original.points.size());
    QCOMPARE(parsed->unit, original.unit);
    QCOMPARE(parsed->evaluateAt(megahertz(1)), original.evaluateAt(megahertz(1)));
    QCOMPARE(parsed->points[1].interpolationToNext, Interpolation::Step);
}

void LimitsTest::jsonRoundTrip()
{
    const auto original = *builtInLimitLine("FCC Part 15B Class B radiated 3 m (QP)");
    const auto parsed = limit_io::fromJsonText(limit_io::toJsonText(original));
    QVERIFY(parsed.has_value());
    QCOMPARE(parsed->name, original.name);
    QCOMPARE(parsed->standard, original.standard);
    QCOMPARE(parsed->points, original.points);
    QCOMPARE(parsed->evaluateAt(megahertz(100)), 43.5);
}

void LimitsTest::csvRejectsGarbage()
{
    QVERIFY(!limit_io::fromCsvText("# name: nothing here\n").has_value());
    QVERIFY(!limit_io::fromCsvText("1000000,not-a-number\n2000000,30\n").has_value());
    QVERIFY(!limit_io::fromJsonText("{not json").has_value());
}

void LimitsTest::csvRejectsUnrepresentableFrequencies()
{
    // 1e30 used to become INT64_MAX, and a breakpoint at 9.2 EHz passes both
    // the positivity and the ordering check in validate(), so the limit line
    // was accepted and written into the session as if it meant something.
    const auto huge = limit_io::fromCsvText("# name: too far\n"
                                            "1e30,34.0\n"
                                            "230000000,41.0\n");
    QVERIFY(!huge.has_value());
    QCOMPARE(huge.error().code, ErrorCode::ParseFailure);

    // looksNumeric() lets a signed infinity through to the conversion, where
    // an unsigned one is skipped as stray text well before it.
    QVERIFY(!limit_io::fromCsvText("# name: infinite\n"
                                   "+inf,34.0\n"
                                   "230000000,41.0\n")
                 .has_value());
}

QTEST_APPLESS_MAIN(LimitsTest)
#include "LimitsTest.moc"
