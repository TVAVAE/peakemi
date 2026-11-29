#include <peakemi/core/LimitEvaluator.h>
#include <peakemi/core/NoiseFloor.h>

#include <cmath>
#include <optional>

namespace peakemi {

NoiseFloorCheck
checkNoiseFloor(const Trace& floor, const std::vector<LimitLine>& limits, double requiredDb)
{
    NoiseFloorCheck check;
    const LimitEvaluator evaluator{limits};
    std::optional<Hertz> closeFrom;
    Hertz previous{};
    for (int i = 0; i < floor.size(); ++i) {
        const Hertz frequency = floor.axis.frequencyAt(i);
        const auto judged =
            evaluator.evaluate(frequency, floor.amplitudes[static_cast<std::size_t>(i)]);
        const bool covered = judged.limitIndex >= 0 && std::isfinite(judged.marginDb);
        if (covered && (!check.valid || judged.marginDb < check.worstMarginDb)) {
            check.valid = true;
            check.worstMarginDb = judged.marginDb;
            check.worstFrequency = frequency;
            check.limitName = limits[static_cast<std::size_t>(judged.limitIndex)].name;
        }
        // Consecutive points too close make one band.
        const bool close = covered && judged.marginDb < requiredDb;
        if (close && !closeFrom) {
            closeFrom = frequency;
        } else if (!close && closeFrom) {
            check.tooClose.push_back(FrequencyRange{*closeFrom, previous});
            closeFrom.reset();
        }
        previous = frequency;
    }
    if (closeFrom) {
        check.tooClose.push_back(FrequencyRange{*closeFrom, previous});
    }
    return check;
}

} // namespace peakemi
