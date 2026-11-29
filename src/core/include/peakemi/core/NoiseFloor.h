#pragma once

#include <peakemi/core/LimitLine.h>
#include <peakemi/core/Trace.h>

#include <string>
#include <vector>

/// Whether the bench can see what it is to judge: a scan of the noise floor --
/// the analyzer's input terminated, or the bench as it measures with the
/// equipment off and unpowered -- held against the limit lines.
namespace peakemi {

/// How far under a limit the noise floor should stay: with less, a reading
/// near the limit is as much noise as emission, and a pass says little.
inline constexpr double RequiredNoiseMarginDb = 6.0;

struct NoiseFloorCheck
{
    bool valid{false}; ///< false where no limit covers the scan
    double worstMarginDb{};
    Hertz worstFrequency{};
    std::string limitName;
    /// The bands where the floor comes closer to a limit than required.
    std::vector<FrequencyRange> tooClose;

    [[nodiscard]] bool sufficient() const { return valid && tooClose.empty(); }
};

/// The smallest margin of @p floor under @p limits, each point against every
/// limit covering it, and the bands closer than @p requiredDb.
[[nodiscard]] NoiseFloorCheck checkNoiseFloor(const Trace& floor,
                                              const std::vector<LimitLine>& limits,
                                              double requiredDb = RequiredNoiseMarginDb);

} // namespace peakemi
