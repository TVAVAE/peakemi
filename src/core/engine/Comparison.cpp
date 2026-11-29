#include <peakemi/core/Comparison.h>

#include <algorithm>
#include <cstdlib>

namespace peakemi {

std::optional<double> ComparedPoint::changeDb() const
{
    if (!before || !after) {
        return std::nullopt;
    }
    return after->correctedAmplitude - before->correctedAmplitude;
}

std::vector<ComparedPoint> compareResults(const std::vector<MeasurementPoint>& before,
                                          const std::vector<MeasurementPoint>& after)
{
    std::vector<ComparedPoint> compared;
    compared.reserve(before.size() + after.size());
    std::vector<bool> used(before.size(), false);

    for (const auto& point : after) {
        int best = -1;
        std::int64_t bestDistance = 0;
        for (std::size_t i = 0; i < before.size(); ++i) {
            const auto& candidate = before[i];
            if (used[i] || candidate.detector != point.detector) {
                continue;
            }
            const std::int64_t distance =
                std::llabs(candidate.frequency.value() - point.frequency.value());
            const std::int64_t tolerance =
                std::max({2 * std::max(candidate.rbw.value(), point.rbw.value()),
                          point.frequency.value() / 1000,
                          std::int64_t{1}});
            if (distance <= tolerance && (best < 0 || distance < bestDistance)) {
                best = static_cast<int>(i);
                bestDistance = distance;
            }
        }
        ComparedPoint entry{.frequency = point.frequency, .detector = point.detector};
        entry.after = point;
        if (best >= 0) {
            used[static_cast<std::size_t>(best)] = true;
            entry.before = before[static_cast<std::size_t>(best)];
        }
        compared.push_back(std::move(entry));
    }
    for (std::size_t i = 0; i < before.size(); ++i) {
        if (!used[i]) {
            ComparedPoint entry{.frequency = before[i].frequency, .detector = before[i].detector};
            entry.before = before[i];
            compared.push_back(std::move(entry));
        }
    }
    std::ranges::sort(compared, [](const ComparedPoint& a, const ComparedPoint& b) {
        return a.frequency < b.frequency;
    });
    return compared;
}

} // namespace peakemi
