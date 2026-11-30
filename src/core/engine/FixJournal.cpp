#include <peakemi/core/FixJournal.h>

namespace peakemi {

std::optional<FixOutcome> outcomeOf(const std::vector<MeasurementPoint>& results)
{
    FixOutcome outcome;
    bool judged = false;
    for (const auto& point : results) {
        if (point.verdict == Verdict::Unknown) {
            continue; // not under a limit: no margin to speak of
        }
        if (!judged || point.marginDb < outcome.worstMarginDb) {
            outcome.worstMarginDb = point.marginDb;
            outcome.worstFrequency = point.frequency;
        }
        judged = true;
        if (point.verdict == Verdict::Fail) {
            ++outcome.failing;
        } else if (point.verdict == Verdict::Marginal) {
            ++outcome.marginal;
        }
    }
    if (!judged) {
        return std::nullopt;
    }
    return outcome;
}

std::optional<double> FixAttempt::gainDb() const
{
    if (!before || !after) {
        return std::nullopt;
    }
    return after->worstMarginDb - before->worstMarginDb;
}

int recordFixOutcome(std::vector<FixAttempt>& fixes, const std::vector<MeasurementPoint>& results)
{
    const auto outcome = outcomeOf(results);
    if (!outcome) {
        return 0;
    }
    int recorded = 0;
    for (auto& fix : fixes) {
        if (fix.awaitingRun()) {
            fix.after = outcome;
            ++recorded;
        }
    }
    return recorded;
}

} // namespace peakemi
