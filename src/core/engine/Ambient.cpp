#include <peakemi/core/Ambient.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace peakemi {

double ambientLevelAt(const Trace& ambient, Hertz frequency, Hertz bandwidth)
{
    const int count = ambient.size();
    if (count == 0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const Hertz first = ambient.axis.frequencyAt(0);
    const Hertz last = ambient.axis.frequencyAt(count - 1);
    // A bin either side at least, so a point between two samples sees both.
    const Hertz spacing = count > 1 ? Hertz{(last - first).value() / (count - 1)} : Hertz{0};
    const Hertz half = std::max(bandwidth / 2, spacing);
    if (frequency + half < first || frequency - half > last) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    double level = -std::numeric_limits<double>::infinity();
    for (int i = 0; i < count; ++i) {
        const Hertz at = ambient.axis.frequencyAt(i);
        if (at < frequency - half) {
            continue;
        }
        if (at > frequency + half) {
            break;
        }
        level = std::max(level, ambient.amplitudes[static_cast<std::size_t>(i)]);
    }
    return std::isfinite(level) ? level : std::numeric_limits<double>::quiet_NaN();
}

void markAmbient(std::vector<MeasurementPoint>& points, const Trace& ambient, double marginDb)
{
    for (auto& point : points) {
        const double level = ambientLevelAt(ambient, point.frequency, point.rbw);
        point.ambient = std::isfinite(level) && level >= point.correctedAmplitude - marginDb;
    }
}

} // namespace peakemi
