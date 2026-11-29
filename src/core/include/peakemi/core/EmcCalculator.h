#pragma once

#include <cstdint>
#include <string_view>

/// The arithmetic of an EMC bench: levels in the units an analyzer, a limit
/// line and a datasheet use, a limit taken from one measurement distance to
/// another, and a reading turned into a field strength or a current.
namespace peakemi::calc {

/// The units a level is given in. The dB units are relative to 1 mW, 1 µV
/// and 1 µA; the others are linear.
enum class LevelUnit : std::uint8_t
{
    dBm,
    dBuV,
    dBuA,
    Watt,
    Milliwatt,
    Volt,
    Millivolt,
    Microvolt,
};

[[nodiscard]] std::string_view levelUnitName(LevelUnit unit);

/// @p value in @p unit as dBµV across @p ohms (50 Ω on an analyzer input).
[[nodiscard]] double toDbuV(double value, LevelUnit unit, double ohms = 50.0);
/// A level of @p dbuV across @p ohms in @p unit; NaN for a linear unit of a
/// level that is not finite.
[[nodiscard]] double fromDbuV(double dbuV, LevelUnit unit, double ohms = 50.0);
[[nodiscard]] double convert(double value, LevelUnit from, LevelUnit to, double ohms = 50.0);

/// A field strength measured, or a limit set, at @p fromMetres, at
/// @p toMetres instead: falling off with distance at @p dbPerDecade, 20 dB a
/// decade in the far field as CISPR takes it.
[[nodiscard]] double
scaleDistance(double level, double fromMetres, double toMetres, double dbPerDecade = 20.0);

/// The field strength in dBµV/m from a reading in dBµV, the antenna factor in
/// dB/m and the loss between the antenna and the analyzer in dB.
[[nodiscard]] double fieldStrength(double readingDbuV, double antennaFactor, double cableLossDb);

/// The current in dBµA from a reading in dBµV through a current probe with a
/// transfer impedance of @p transferImpedanceDbOhm, and the loss after it.
[[nodiscard]] double
probeCurrent(double readingDbuV, double transferImpedanceDbOhm, double cableLossDb);

} // namespace peakemi::calc
