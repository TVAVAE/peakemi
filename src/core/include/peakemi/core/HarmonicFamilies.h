#pragma once

#include <peakemi/core/Units.h>

#include <vector>

/// Which emissions are harmonics of one fundamental: a clock, a switching
/// converter, a data line. Most of the peaks of a failing scan come from a
/// handful of such sources, and the fundamental says where on the board to
/// look.
namespace peakemi {

/// One emission to sort: where it is, and how it was judged.
struct EmissionPeak
{
    Hertz frequency{};
    Verdict verdict{Verdict::Unknown};
};

struct HarmonicMember
{
    int harmonic{0}; ///< n: the peak is the n-th harmonic, n x fundamental
    EmissionPeak peak;
};

/// Peaks that are harmonics of one fundamental.
struct HarmonicFamily
{
    /// Fitted to the members, so better than any one peak's frequency.
    Hertz fundamental{};
    std::vector<HarmonicMember> members; ///< by harmonic number
    /// Harmonics from the lowest member's to the highest's, present or not.
    int expected{0};

    /// Members judged Fail or Marginal.
    [[nodiscard]] int failingOrMarginal() const;
};

struct HarmonicSearch
{
    /// How far a peak may lie from n x the fundamental and still count, at
    /// least: about the frequency step of the scan the peaks come from.
    Hertz tolerance{};
    /// Fundamentals below this are not considered: every peak is a harmonic of
    /// something small enough.
    Hertz minimumFundamental{hertz(100'000)};
    int minimumMembers{3};
    /// Members as a share of the harmonics between the first and the last:
    /// below it, a fundamental explains too little to be believed.
    double minimumShare{0.2};
    int maximumFamilies{3};
};

/// The families among @p peaks, the most convincing first, each peak in one
/// family at most. A family needs minimumMembers peaks that are harmonics of
/// its fundamental. Among fundamentals explaining the same peaks the one with
/// the fewest missing harmonics wins: half of a clock explains all its
/// harmonics too, but leaves every other one empty.
[[nodiscard]] std::vector<HarmonicFamily> findHarmonicFamilies(std::vector<EmissionPeak> peaks,
                                                               const HarmonicSearch& search);

} // namespace peakemi
