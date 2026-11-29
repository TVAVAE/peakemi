#pragma once

#include <peakemi/core/MeasurementPoint.h>

#include <optional>
#include <vector>

/// Before and after a fix: the verified points of two runs, matched peak by
/// peak, with how much each one changed.
namespace peakemi {

struct ComparedPoint
{
    Hertz frequency{}; ///< the later run's, or the earlier one's when it is gone
    Detector detector{Detector::QuasiPeak};
    std::optional<MeasurementPoint> before;
    std::optional<MeasurementPoint> after;

    /// After less before, in dB: negative is better. None when the peak is in
    /// one run only.
    [[nodiscard]] std::optional<double> changeDb() const;
};

/// Matches each point of @p after with the nearest of @p before measured with
/// the same detector, within two resolution bandwidths (or 0.1 % of the
/// frequency, whichever is wider): a peak that drifted a little is still the
/// same peak. Unmatched points of either run are listed on their own. In
/// frequency order.
[[nodiscard]] std::vector<ComparedPoint> compareResults(const std::vector<MeasurementPoint>& before,
                                                        const std::vector<MeasurementPoint>& after);

/// The worst case of several runs of one equipment -- horizontal and
/// vertical, or table positions: per frequency and detector, the point with
/// the smallest margin (the highest level where none was judged), each keeping
/// the position it was measured at. Points within two bandwidths of each other
/// are taken for one peak. In frequency order.
[[nodiscard]] std::vector<MeasurementPoint>
worstCaseOf(const std::vector<std::vector<MeasurementPoint>>& runs);

} // namespace peakemi
