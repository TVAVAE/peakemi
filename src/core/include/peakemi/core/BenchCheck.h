#pragma once

#include <peakemi/core/Time.h>
#include <peakemi/core/Trace.h>

#include <vector>

/// The daily check of a bench: a reference source -- a comb generator in
/// place of the equipment under test -- measured once as the bench's
/// reference, and on later days measured again and held against it. A cable,
/// attenuator or LISN gone bad, or a setting changed, shows as lines that no
/// longer read what they did.
namespace peakemi {

/// The source as the bench measured it when it was known to be right.
struct BenchReference
{
    Trace trace;
    TimePoint measuredAt{};
    double toleranceDb{2.0};

    friend bool operator==(const BenchReference&, const BenchReference&) = default;
};

/// One line of the reference, as it read then and now.
struct BenchLine
{
    Hertz frequency{};
    double referenceLevel{};
    double level{};

    [[nodiscard]] double deviationDb() const { return level - referenceLevel; }

    friend bool operator==(const BenchLine&, const BenchLine&) = default;
};

/// A check against the reference: passed when every line is within the
/// tolerance.
struct BenchCheckResult
{
    TimePoint checkedAt{};
    double toleranceDb{};
    std::vector<BenchLine> lines;

    [[nodiscard]] bool passed() const;
    /// The line furthest off, or none when there is none.
    [[nodiscard]] const BenchLine* worst() const;

    friend bool operator==(const BenchCheckResult&, const BenchCheckResult&) = default;
};

/// The lines of @p reference -- peaks standing at least 6 dB above the
/// trace around them, the strongest 100 -- each read in @p now at the highest
/// point within a couple of bins of it.
[[nodiscard]] BenchCheckResult checkBench(const BenchReference& reference, const Trace& now);

} // namespace peakemi
