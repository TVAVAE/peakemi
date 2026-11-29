#include <peakemi/core/EmcCalculator.h>

#include <cmath>
#include <limits>

namespace peakemi::calc {
namespace {

[[nodiscard]] double db20(double ratio)
{
    return ratio > 0.0 ? 20.0 * std::log10(ratio) : -std::numeric_limits<double>::infinity();
}

[[nodiscard]] double db10(double ratio)
{
    return ratio > 0.0 ? 10.0 * std::log10(ratio) : -std::numeric_limits<double>::infinity();
}

} // namespace

std::string_view levelUnitName(LevelUnit unit)
{
    switch (unit) {
        case LevelUnit::dBm:
            return "dBm";
        case LevelUnit::dBuV:
            return "dBµV";
        case LevelUnit::dBuA:
            return "dBµA";
        case LevelUnit::Watt:
            return "W";
        case LevelUnit::Milliwatt:
            return "mW";
        case LevelUnit::Volt:
            return "V";
        case LevelUnit::Millivolt:
            return "mV";
        case LevelUnit::Microvolt:
            return "µV";
    }
    return {};
}

double toDbuV(double value, LevelUnit unit, double ohms)
{
    // P = V² / R, so dBµV = dBm + 90 + 10·log10(R): 107 dB at 50 Ω.
    const double powerOffset = 90.0 + db10(ohms);
    switch (unit) {
        case LevelUnit::dBm:
            return value + powerOffset;
        case LevelUnit::dBuV:
            return value;
        case LevelUnit::dBuA:
            return value + db20(ohms);
        case LevelUnit::Watt:
            return db10(value * 1e3) + powerOffset;
        case LevelUnit::Milliwatt:
            return db10(value) + powerOffset;
        case LevelUnit::Volt:
            return db20(value * 1e6);
        case LevelUnit::Millivolt:
            return db20(value * 1e3);
        case LevelUnit::Microvolt:
            return db20(value);
    }
    return std::numeric_limits<double>::quiet_NaN();
}

double fromDbuV(double dbuV, LevelUnit unit, double ohms)
{
    const double powerOffset = 90.0 + db10(ohms);
    switch (unit) {
        case LevelUnit::dBm:
            return dbuV - powerOffset;
        case LevelUnit::dBuV:
            return dbuV;
        case LevelUnit::dBuA:
            return dbuV - db20(ohms);
        case LevelUnit::Watt:
            return std::pow(10.0, (dbuV - powerOffset) / 10.0) / 1e3;
        case LevelUnit::Milliwatt:
            return std::pow(10.0, (dbuV - powerOffset) / 10.0);
        case LevelUnit::Volt:
            return std::pow(10.0, dbuV / 20.0) / 1e6;
        case LevelUnit::Millivolt:
            return std::pow(10.0, dbuV / 20.0) / 1e3;
        case LevelUnit::Microvolt:
            return std::pow(10.0, dbuV / 20.0);
    }
    return std::numeric_limits<double>::quiet_NaN();
}

double convert(double value, LevelUnit from, LevelUnit to, double ohms)
{
    return fromDbuV(toDbuV(value, from, ohms), to, ohms);
}

double scaleDistance(double level, double fromMetres, double toMetres, double dbPerDecade)
{
    if (fromMetres <= 0.0 || toMetres <= 0.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return level + dbPerDecade * std::log10(fromMetres / toMetres);
}

double fieldStrength(double readingDbuV, double antennaFactor, double cableLossDb)
{
    return readingDbuV + antennaFactor + cableLossDb;
}

double probeCurrent(double readingDbuV, double transferImpedanceDbOhm, double cableLossDb)
{
    return readingDbuV + cableLossDb - transferImpedanceDbOhm;
}

} // namespace peakemi::calc
