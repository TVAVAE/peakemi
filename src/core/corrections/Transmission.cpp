#include <peakemi/core/Transmission.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace peakemi {

Result<CorrectionTable> lossFromTransmission(
    const Trace& through, const Trace& withPart, std::string name, CorrectionKind kind, int points)
{
    const int count = through.size();
    if (count < 2 || withPart.size() != count ||
        through.axis.frequencyAt(0) != withPart.axis.frequencyAt(0) ||
        through.axis.frequencyAt(count - 1) != withPart.axis.frequencyAt(count - 1))
    {
        return fail(ErrorCode::InvalidConfiguration,
                    "the through and the part were not measured over the same frequencies");
    }
    // Log frequency needs a start above zero.
    const double first = std::max(static_cast<double>(through.axis.frequencyAt(0).value()), 1.0);
    const double last = static_cast<double>(through.axis.frequencyAt(count - 1).value());
    const int steps = std::clamp(points, 2, count);
    const double ratio = std::pow(last / first, 1.0 / (steps - 1));

    CorrectionTable table;
    table.name = std::move(name);
    table.kind = kind;
    table.enabled = true;
    table.points.reserve(static_cast<std::size_t>(steps));
    for (int step = 0; step < steps; ++step) {
        const double centre = first * std::pow(ratio, step);
        // Half a step either side, in log frequency.
        const double low = centre / std::sqrt(ratio);
        const double high = centre * std::sqrt(ratio);
        double sum = 0.0;
        int used = 0;
        int nearest = 0;
        double nearestDistance = 1e300;
        for (int i = 0; i < count; ++i) {
            const auto frequency = static_cast<double>(through.axis.frequencyAt(i).value());
            const double loss = through.amplitudes[static_cast<std::size_t>(i)] -
                                withPart.amplitudes[static_cast<std::size_t>(i)];
            if (std::abs(frequency - centre) < nearestDistance) {
                nearestDistance = std::abs(frequency - centre);
                nearest = i;
            }
            if (frequency >= low && frequency < high && std::isfinite(loss)) {
                sum += loss;
                ++used;
            }
        }
        const double value = used > 0 ? sum / used
                                      : through.amplitudes[static_cast<std::size_t>(nearest)] -
                                            withPart.amplitudes[static_cast<std::size_t>(nearest)];
        const auto frequency = Hertz{static_cast<std::int64_t>(std::llround(centre))};
        if (!table.points.empty() && table.points.back().first >= frequency) {
            continue;
        }
        table.points.emplace_back(frequency, value);
    }
    if (auto status = table.validate(); !status) {
        return std::unexpected(status.error());
    }
    return table;
}

} // namespace peakemi
