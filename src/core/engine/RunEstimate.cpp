#include <peakemi/core/RunEstimate.h>

#include <algorithm>
#include <cmath>

namespace peakemi {
namespace {

/// Commands, the trace transfer and the analyzer settling, per sweep.
constexpr std::chrono::milliseconds SweepOverhead{300};
/// Commands and the reading, per dwell in Phase 2.
constexpr std::chrono::milliseconds DwellOverhead{500};
constexpr std::chrono::milliseconds MinimumSweep{10};

/// k of span / RBW² for the usual Gaussian filters.
constexpr double GaussianFactor = 2.5;
/// The same for the CISPR bandwidths, which analyzers sweep with their EMI
/// filters: an R&S FSL took 4.5 s for 108 MHz at 120 kHz.
constexpr double EmiFilterFactor = 600.0;

[[nodiscard]] bool isCisprBandwidth(Hertz rbw)
{
    return rbw == hertz(200) || rbw == kilohertz(9) || rbw == kilohertz(120) || rbw == megahertz(1);
}

} // namespace

std::chrono::milliseconds roughSweepTime(const SweepParams& params)
{
    if (params.sweepTime.count() > 0) {
        return params.sweepTime;
    }
    // No bandwidth set: the CISPR one for the band, as the run would choose.
    Hertz rbw = params.rbw;
    if (rbw <= Hertz{0}) {
        rbw = params.span.start < megahertz(30) ? kilohertz(9) : kilohertz(120);
    }
    const double factor = isCisprBandwidth(rbw) ? EmiFilterFactor : GaussianFactor;
    const auto span = static_cast<double>(params.span.width().value());
    const auto bandwidth = static_cast<double>(rbw.value());
    const double seconds = factor * span / (bandwidth * bandwidth);
    return std::max(
        MinimumSweep,
        std::chrono::milliseconds{static_cast<std::int64_t>(std::ceil(seconds * 1000.0))});
}

RunEstimate estimateRun(const RunConfiguration& config, const SweepTimeSource& sweepTime)
{
    RunEstimate estimate;
    estimate.fromAnalyzer = true;
    const int passes = std::max(1, config.passes);

    // Phase 1, unless only chosen peaks are re-measured.
    if (config.verifyOnly.empty()) {
        for (const auto& planned : config.phase1Plan()) {
            std::optional<std::chrono::milliseconds> time;
            if (sweepTime) {
                time = sweepTime(planned.params);
            }
            if (!time) {
                estimate.fromAnalyzer = false;
                time = roughSweepTime(planned.params);
            }
            estimate.scan += *time + SweepOverhead;
            ++estimate.segments;
        }
        estimate.scan *= passes;
    }

    // Phase 2: the most peaks it may verify, with each detector.
    estimate.peaks = config.verifyOnly.empty() ? config.peaks.maximumCount
                                               : static_cast<int>(config.verifyOnly.size());
    estimate.detectors = static_cast<int>(config.verificationDetectors().size());
    estimate.verify =
        (config.dwellTime + DwellOverhead) * estimate.peaks * estimate.detectors * passes;
    return estimate;
}

} // namespace peakemi
