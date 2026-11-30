#include <peakemi/core/BenchCheck.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace peakemi {
namespace {

/// The peaks of @p trace standing @p prominenceDb above the lowest point
/// between them and a higher one, as (index, level).
[[nodiscard]] std::vector<std::pair<int, double>> peaksOf(const Trace& trace, double prominenceDb)
{
    std::vector<std::pair<int, double>> peaks;
    const auto& levels = trace.amplitudes;
    const auto count = static_cast<int>(levels.size());
    for (int i = 0; i < count; ++i) {
        const double level = levels[static_cast<std::size_t>(i)];
        if (!std::isfinite(level) || (i > 0 && levels[static_cast<std::size_t>(i) - 1] > level) ||
            (i + 1 < count && levels[static_cast<std::size_t>(i) + 1] >= level))
        {
            continue;
        }
        double left = level;
        for (int j = i - 1; j >= 0 && levels[static_cast<std::size_t>(j)] <= level; --j) {
            left = std::min(left, levels[static_cast<std::size_t>(j)]);
        }
        double right = level;
        for (int j = i + 1; j < count && levels[static_cast<std::size_t>(j)] <= level; ++j) {
            right = std::min(right, levels[static_cast<std::size_t>(j)]);
        }
        if (level - std::max(left, right) >= prominenceDb) {
            peaks.emplace_back(i, level);
        }
    }
    return peaks;
}

} // namespace

bool BenchCheckResult::passed() const
{
    return !lines.empty() && std::ranges::all_of(lines, [this](const BenchLine& line) {
        return std::abs(line.deviationDb()) <= toleranceDb;
    });
}

const BenchLine* BenchCheckResult::worst() const
{
    const auto found = std::ranges::max_element(lines, [](const BenchLine& a, const BenchLine& b) {
        return std::abs(a.deviationDb()) < std::abs(b.deviationDb());
    });
    return found == lines.end() ? nullptr : &*found;
}

BenchCheckResult checkBench(const BenchReference& reference, const Trace& now)
{
    constexpr double LineProminenceDb = 6.0;
    constexpr std::size_t MaximumLines = 100;
    BenchCheckResult result;
    result.checkedAt = std::chrono::system_clock::now();
    result.toleranceDb = reference.toleranceDb;

    auto peaks = peaksOf(reference.trace, LineProminenceDb);
    std::ranges::sort(peaks, [](const auto& a, const auto& b) { return a.second > b.second; });
    if (peaks.size() > MaximumLines) {
        peaks.resize(MaximumLines);
    }
    if (now.amplitudes.empty()) {
        return result;
    }
    // A couple of the reference's bins either side, in hertz.
    const auto count = reference.trace.size();
    const auto span =
        count > 1
            ? (reference.trace.axis.frequencyAt(count - 1) - reference.trace.axis.frequencyAt(0))
                      .value() /
                  (count - 1)
            : std::int64_t{0};
    const std::int64_t window = 2 * span;
    for (const auto& [index, level] : peaks) {
        const Hertz frequency = reference.trace.axis.frequencyAt(index);
        double best = -1e300;
        for (int i = 0; i < now.size(); ++i) {
            const auto distance = std::llabs(now.axis.frequencyAt(i).value() - frequency.value());
            if (distance <= window && now.amplitudes[static_cast<std::size_t>(i)] > best) {
                best = now.amplitudes[static_cast<std::size_t>(i)];
            }
        }
        if (best > -1e299) {
            result.lines.push_back(
                BenchLine{.frequency = frequency, .referenceLevel = level, .level = best});
        }
    }
    std::ranges::sort(result.lines, [](const BenchLine& a, const BenchLine& b) {
        return a.frequency < b.frequency;
    });
    return result;
}

} // namespace peakemi
