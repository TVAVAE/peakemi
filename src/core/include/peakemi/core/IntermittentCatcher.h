#pragma once

#include <peakemi/core/LimitEvaluator.h>
#include <peakemi/core/Time.h>
#include <peakemi/core/Trace.h>

#include <optional>
#include <string>
#include <vector>

/// Emissions that come and go: a relay, a radio burst, a motor starting. A
/// sweep that catches one is kept with when it was taken, before the next
/// sweep overwrites it.
namespace peakemi {

enum class CatchReason : std::uint8_t
{
    OverLimit,  ///< above a limit line
    AboveUsual, ///< well above what that frequency usually reads
};

struct Catch
{
    TimePoint at{};
    CatchReason reason{CatchReason::AboveUsual};
    Hertz frequency{}; ///< where it was worst
    double level{};    ///< the level there
    /// Below the limit there, negative when over; none where no limit covers it.
    std::optional<double> marginDb;
    /// How far above the usual level it was, in dB.
    double riseDb{};
    Trace sweep; ///< the whole sweep that caught it

    friend bool operator==(const Catch&, const Catch&) = default;
};

/// Watches Live sweeps one by one. The usual level of each frequency is an
/// average of the sweeps before -- in dB, each new sweep weighing a fifth --
/// so a level that rises for one sweep stands out, and one that stays high
/// becomes the usual after a while.
class IntermittentCatcher
{
public:
    explicit IntermittentCatcher(double riseThresholdDb = 6.0);

    void setLimits(std::vector<LimitLine> limits, double marginalThresholdDb = 6.0);

    [[nodiscard]] double riseThreshold() const { return m_riseThresholdDb; }

    /// The sweeps a new usual level needs before a rise above it counts.
    static constexpr int LearningSweeps = 5;

    /// The next sweep: a catch if it holds one. A sweep of another span or
    /// length starts the usual level again.
    [[nodiscard]] std::optional<Catch> feed(const Trace& sweep, TimePoint at);

    void reset();

private:
    double m_riseThresholdDb;
    std::optional<LimitEvaluator> m_evaluator;
    std::vector<double> m_usual;
    /// How much each frequency usually wobbles: a running mean square, in dB².
    std::vector<double> m_spread;
    FrequencyAxis m_axis;
    int m_sweeps{0};
};

} // namespace peakemi
