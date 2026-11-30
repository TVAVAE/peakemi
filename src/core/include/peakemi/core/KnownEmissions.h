#pragma once

#include <peakemi/core/Error.h>
#include <peakemi/core/MeasurementPoint.h>
#include <peakemi/core/Units.h>

#include <QString>

#include <optional>
#include <string>
#include <vector>

/// Emissions named once and recognised from then on: "DC-DC 450 kHz",
/// "USB 480 MHz", "CPU clock 25 MHz and its harmonics". Kept in a file beside
/// the set-up library, so a team that shares one shares the names too.
namespace peakemi {

struct KnownEmission
{
    std::string name;
    /// Where it is, or with `harmonics`, the fundamental.
    Hertz frequency{};
    /// Every harmonic of `frequency` is this emission too.
    bool harmonics{false};
    /// How far a peak may be and still be this; 0 for the run's own.
    Hertz tolerance{};
    std::string note;

    friend bool operator==(const KnownEmission&, const KnownEmission&) = default;
};

struct EmissionMatch
{
    std::string name;
    int harmonic{1}; ///< 1 for the emission itself
    Hertz distance{};

    /// "USB 480 MHz", or "CPU clock 25 MHz ×4" for the fourth harmonic.
    [[nodiscard]] std::string label() const;
};

/// The known emission @p frequency is, if any: within its tolerance, or
/// @p defaultTolerance where it has none, of the emission or -- for a family
/// of harmonics -- of n times its fundamental, allowing the fundamental a
/// clock's 100 ppm as well. The nearest one wins.
[[nodiscard]] std::optional<EmissionMatch>
identifyEmission(Hertz frequency, const std::vector<KnownEmission>& known, Hertz defaultTolerance);

/// Sets each point's knownAs from @p known, clearing it where none matches.
/// Returns how many are named.
int nameKnownEmissions(std::vector<MeasurementPoint>& points,
                       const std::vector<KnownEmission>& known,
                       Hertz defaultTolerance);

/// The library in @p path; empty when there is no file yet.
[[nodiscard]] Result<std::vector<KnownEmission>> loadKnownEmissions(const QString& path);
[[nodiscard]] Status saveKnownEmissions(const QString& path,
                                        const std::vector<KnownEmission>& known);

} // namespace peakemi
