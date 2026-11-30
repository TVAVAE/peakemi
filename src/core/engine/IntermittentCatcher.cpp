#include <peakemi/core/IntermittentCatcher.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace peakemi {
namespace {

/// The weight of each new sweep in the usual level and its spread.
constexpr double NewSweepWeight = 0.2;
/// A rise counts once it is this many times the frequency's own spread, if
/// that is more than the threshold: noise wobbles, an emission that steps up
/// does not.
constexpr double SpreadsForARise = 5.0;

} // namespace

IntermittentCatcher::IntermittentCatcher(double riseThresholdDb)
    : m_riseThresholdDb{riseThresholdDb}
{}

void IntermittentCatcher::setLimits(std::vector<LimitLine> limits, double marginalThresholdDb)
{
    if (limits.empty()) {
        m_evaluator.reset();
    } else {
        m_evaluator.emplace(std::move(limits), marginalThresholdDb);
    }
}

void IntermittentCatcher::reset()
{
    m_usual.clear();
    m_spread.clear();
    m_axis = FrequencyAxis{};
    m_sweeps = 0;
}

std::optional<Catch> IntermittentCatcher::feed(const Trace& sweep, TimePoint at)
{
    if (sweep.amplitudes.empty()) {
        return std::nullopt;
    }
    if (sweep.axis != m_axis || sweep.amplitudes.size() != m_usual.size()) {
        reset();
        m_axis = sweep.axis;
        m_usual = sweep.amplitudes;
        m_spread.assign(sweep.amplitudes.size(), 0.0);
        m_sweeps = 0;
        // A first sweep can still be over the limit.
    }

    // Over a limit where it usually is not: the worst such point. A level
    // that is always over is a failure to fix, not one to catch, and before the
    // usual is learnt nothing counts.
    const bool learnt = m_sweeps >= LearningSweeps;
    std::optional<Catch> found;
    if (m_evaluator && learnt) {
        const auto margins = m_evaluator->evaluateTrace(sweep);
        std::optional<std::size_t> worst;
        for (std::size_t i = 0; i < margins.size() && i < m_usual.size(); ++i) {
            const auto& margin = margins[i];
            if (std::isnan(margin.limit) || margin.marginDb >= 0.0 || m_usual[i] > margin.limit) {
                continue;
            }
            if (!worst || margin.marginDb < margins[*worst].marginDb) {
                worst = i;
            }
        }
        if (worst) {
            const auto& margin = margins[*worst];
            found = Catch{.at = at,
                          .reason = CatchReason::OverLimit,
                          .frequency = margin.frequency,
                          .level = margin.amplitude,
                          .marginDb = margin.marginDb,
                          .riseDb = margin.amplitude - m_usual[*worst],
                          .sweep = sweep};
        }
    }

    // Well above the usual: the point that rose most, once the usual is known.
    double biggestRise = -std::numeric_limits<double>::infinity();
    std::size_t risen = 0;
    bool risenEnough = false;
    for (std::size_t i = 0; i < sweep.amplitudes.size(); ++i) {
        const double rise = sweep.amplitudes[i] - m_usual[i];
        const double needed = std::max(m_riseThresholdDb, SpreadsForARise * std::sqrt(m_spread[i]));
        if (rise >= needed && rise > biggestRise) {
            biggestRise = rise;
            risen = i;
            risenEnough = true;
        }
    }
    if (learnt && risenEnough) {
        const auto frequency = sweep.axis.frequencyAt(static_cast<int>(risen));
        if (!found) {
            std::optional<double> margin;
            if (m_evaluator) {
                const auto judged = m_evaluator->evaluate(frequency, sweep.amplitudes[risen]);
                if (!std::isnan(judged.limit)) {
                    margin = judged.marginDb;
                }
            }
            found = Catch{.at = at,
                          .reason = CatchReason::AboveUsual,
                          .frequency = frequency,
                          .level = sweep.amplitudes[risen],
                          .marginDb = margin,
                          .riseDb = biggestRise,
                          .sweep = sweep};
        }
    }

    // The usual level learns from every sweep, a catch too: what stays up
    // becomes the usual after a while.
    for (std::size_t i = 0; i < sweep.amplitudes.size(); ++i) {
        const double deviation = sweep.amplitudes[i] - m_usual[i];
        m_spread[i] += (deviation * deviation - m_spread[i]) * NewSweepWeight;
        m_usual[i] += deviation * NewSweepWeight;
    }
    ++m_sweeps;
    return found;
}

} // namespace peakemi
