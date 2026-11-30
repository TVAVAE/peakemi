#pragma once

#include <peakemi/core/RunConfiguration.h>
#include <peakemi/core/SweepParams.h>

#include <chrono>
#include <functional>
#include <optional>

/// How long a run will take, worked out before it starts, so a plan that
/// would take an hour is seen as one.
namespace peakemi {

struct RunEstimate
{
    std::chrono::milliseconds scan{0};   ///< Phase 1, all its segments
    std::chrono::milliseconds verify{0}; ///< Phase 2, at most every peak it may flag
    int segments{0};
    int peaks{0};     ///< the most peaks Phase 2 verifies
    int detectors{0}; ///< per peak
    /// Every segment's sweep time came from the analyzer; otherwise some are
    /// the rough rule of thumb and the total is only a guide.
    bool fromAnalyzer{false};

    [[nodiscard]] std::chrono::milliseconds total() const { return scan + verify; }
};

/// A sweep time an analyzer gives for @p params, or none when it cannot say.
using SweepTimeSource = std::function<std::optional<std::chrono::milliseconds>(const SweepParams&)>;

/// The rule of thumb for an analyzer's automatic sweep time when there is none
/// to ask: k x span / RBW² for a swept analyzer -- k of 2.5 with the usual
/// Gaussian filters -- and at least 10 ms. With quasi-peak or average, or the
/// CISPR filters, a real analyzer is much slower; the estimate says it is rough.
[[nodiscard]] std::chrono::milliseconds roughSweepTime(const SweepParams& params);

/// What @p config will take, asking @p sweepTime for each segment and falling
/// back on roughSweepTime. Each sweep is allowed a fixed amount more for the
/// commands and the trace transfer.
[[nodiscard]] RunEstimate estimateRun(const RunConfiguration& config,
                                      const SweepTimeSource& sweepTime);

} // namespace peakemi
