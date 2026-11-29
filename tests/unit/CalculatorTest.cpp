#include <peakemi/core/EmcCalculator.h>

#include <QTest>

#include <cmath>

using namespace peakemi;

namespace {

[[nodiscard]] bool near(double actual, double expected, double tolerance = 0.01)
{
    return std::abs(actual - expected) <= tolerance;
}

} // namespace

class CalculatorTest : public QObject
{
    Q_OBJECT

private slots:
    void levelsConvertAcrossFiftyOhms();
    void distanceFallsOffTwentyDbADecade();
    void transducersTurnAReadingIntoWhatIsMeasured();
    void aCableCurrentIsEstimatedAsAField();
};

void CalculatorTest::levelsConvertAcrossFiftyOhms()
{
    using calc::LevelUnit;
    // 0 dBm into 50 Ω is 107 dBµV, 0.2236 V and 1 mW.
    QVERIFY(near(calc::convert(0.0, LevelUnit::dBm, LevelUnit::dBuV), 106.99));
    QVERIFY(near(calc::convert(0.0, LevelUnit::dBm, LevelUnit::Volt), 0.2236, 1e-4));
    QVERIFY(near(calc::convert(0.0, LevelUnit::dBm, LevelUnit::Milliwatt), 1.0, 1e-9));
    // 1 µV is 0 dBµV; 60 dBµV across 50 Ω drives 26 dBµA.
    QVERIFY(near(calc::convert(1.0, LevelUnit::Microvolt, LevelUnit::dBuV), 0.0, 1e-9));
    QVERIFY(near(calc::convert(60.0, LevelUnit::dBuV, LevelUnit::dBuA), 26.02));
    // And back again, across another impedance too.
    QVERIFY(near(calc::convert(calc::convert(-30.0, LevelUnit::dBm, LevelUnit::Millivolt, 75.0),
                               LevelUnit::Millivolt,
                               LevelUnit::dBm,
                               75.0),
                 -30.0,
                 1e-9));
    QVERIFY(!std::isfinite(calc::convert(0.0, LevelUnit::Volt, LevelUnit::dBuV)));
}

void CalculatorTest::distanceFallsOffTwentyDbADecade()
{
    // A 10 m limit of 30 dBµV/m is 40.46 dBµV/m at 3 m.
    QVERIFY(near(calc::scaleDistance(30.0, 10.0, 3.0), 40.46));
    QVERIFY(near(calc::scaleDistance(40.0, 3.0, 30.0), 20.0, 1e-9));
    QVERIFY(!std::isfinite(calc::scaleDistance(40.0, 0.0, 3.0)));
}

void CalculatorTest::transducersTurnAReadingIntoWhatIsMeasured()
{
    QVERIFY(near(calc::fieldStrength(40.0, 15.0, 1.5), 56.5, 1e-9));
    // A probe of 10 dBΩ: 50 dBµV read through 1 dB of cable is 41 dBµA.
    QVERIFY(near(calc::probeCurrent(50.0, 10.0, 1.0), 41.0, 1e-9));
}

void CalculatorTest::aCableCurrentIsEstimatedAsAField()
{
    // 10 uA (20 dBuA) at 100 MHz on 1 m of cable: 1.257e-6 x 1e8 x 1e-5 x 1 / 3
    // = 419 uV/m at 3 m, 52.44 dBuV/m.
    QVERIFY(near(calc::commonModeField(20.0, 100e6, 1.0, 3.0), 52.44));
    QVERIFY(near(calc::commonModeField(20.0, 100e6, 1.0, 3.0, true), 58.44));
    // Twice the frequency, twice the field: 6 dB.
    QVERIFY(near(calc::commonModeField(20.0, 50e6, 1.0, 3.0), 52.44 - 6.02));
    // 10 m of cable at 100 MHz counts as half a wavelength, 1.5 m.
    QVERIFY(near(calc::commonModeField(20.0, 100e6, 10.0, 3.0),
                 calc::commonModeField(20.0, 100e6, 299792458.0 / 100e6 / 2.0, 3.0),
                 1e-9));
    QVERIFY(!std::isfinite(calc::commonModeField(20.0, 100e6, 1.0, 0.0)));

    Trace current;
    current.axis = FrequencyAxis::linear(FrequencyRange{megahertz(50), megahertz(100)}, 2);
    current.amplitudes = {20.0, 20.0};
    current.unit = AmplitudeUnit::dBuA;
    const auto field = calc::commonModeFieldTrace(current, 1.0, 3.0);
    QCOMPARE(field.unit, AmplitudeUnit::dBuV_per_m);
    QVERIFY(near(field.amplitudes.back(), 52.44));
    QVERIFY(near(field.amplitudes.front(), 52.44 - 6.02));
}

QTEST_APPLESS_MAIN(CalculatorTest)
#include "CalculatorTest.moc"
