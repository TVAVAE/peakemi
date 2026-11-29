#pragma once

#include <peakemi/core/LimitEvaluator.h>
#include <peakemi/core/LimitLine.h>

#include <optional>

/// Measurement uncertainty the way CISPR 16-4-2 brings it into a verdict.
///
/// The standard gives U_cispr, the expanded uncertainty (k = 2) a measurement
/// of each kind may have. A lab whose own U_lab is no larger judges its
/// readings as measured; one whose U_lab is larger judges each reading raised
/// by U_lab - U_cispr. PeakEmi takes U_lab from the run settings and applies
/// that allowance to every verified point, so a bench with a less certain
/// set-up does not pass what a better one would fail.
///
/// The values are CISPR 16-4-2:2011+A1:2014's for mains-port conducted and
/// for radiated emission measurements; check them against the edition you
/// test to.
namespace peakemi {

/// U_cispr in dB for a measurement of @p kind at @p frequency; none outside
/// the bands the standard gives a value for.
[[nodiscard]] std::optional<double> cisprUncertainty(Hertz frequency, EmissionKind kind);

/// How much a reading is raised before it is judged: U_lab - U_cispr where
/// the lab's is larger, else nothing. Nothing either without a U_lab or
/// where the standard gives no U_cispr.
[[nodiscard]] double
uncertaintyAllowance(std::optional<double> labUncertaintyDb, Hertz frequency, EmissionKind kind);

/// A reading judged as LimitEvaluator::evaluate() judges it, the allowance
/// added for the kind of limit that judges it. The result's amplitude is the
/// reading as measured; its margin and verdict include the allowance, which
/// is handed back in @p allowanceDb.
[[nodiscard]] MarginResult judgeWithUncertainty(const LimitEvaluator& evaluator,
                                                Hertz frequency,
                                                double level,
                                                Detector detector,
                                                std::optional<double> labUncertaintyDb,
                                                double* allowanceDb = nullptr);

} // namespace peakemi
