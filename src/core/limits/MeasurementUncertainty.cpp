#include <peakemi/core/MeasurementUncertainty.h>

#include <algorithm>

namespace peakemi {

std::optional<double> cisprUncertainty(Hertz frequency, EmissionKind kind)
{
    if (kind == EmissionKind::Conducted) {
        // Mains port, with an artificial mains network.
        if (frequency >= kilohertz(9) && frequency < kilohertz(150)) {
            return 3.8;
        }
        if (frequency >= kilohertz(150) && frequency <= megahertz(30)) {
            return 3.4;
        }
        return std::nullopt;
    }
    if (frequency >= megahertz(30) && frequency <= gigahertz(1.0)) {
        return 6.3;
    }
    if (frequency > gigahertz(1.0) && frequency <= gigahertz(6.0)) {
        return 5.2;
    }
    if (frequency > gigahertz(6.0) && frequency <= gigahertz(18.0)) {
        return 5.5;
    }
    return std::nullopt;
}

double
uncertaintyAllowance(std::optional<double> labUncertaintyDb, Hertz frequency, EmissionKind kind)
{
    if (!labUncertaintyDb) {
        return 0.0;
    }
    const auto reference = cisprUncertainty(frequency, kind);
    if (!reference) {
        return 0.0;
    }
    return std::max(0.0, *labUncertaintyDb - *reference);
}

MarginResult judgeWithUncertainty(const LimitEvaluator& evaluator,
                                  Hertz frequency,
                                  double level,
                                  Detector detector,
                                  std::optional<double> labUncertaintyDb,
                                  double* allowanceDb)
{
    auto judged = evaluator.evaluate(frequency, level, detector);
    double allowance = 0.0;
    if (judged.limitIndex >= 0) {
        const auto& limit = evaluator.limitLines()[static_cast<std::size_t>(judged.limitIndex)];
        allowance = uncertaintyAllowance(labUncertaintyDb, frequency, limit.kind);
        if (allowance > 0.0) {
            judged.marginDb -= allowance;
            judged.verdict = evaluator.classify(judged.marginDb, true);
        }
    }
    if (allowanceDb != nullptr) {
        *allowanceDb = allowance;
    }
    return judged;
}

} // namespace peakemi
