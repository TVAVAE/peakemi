#pragma once

#include <peakemi/core/MeasurementPoint.h>
#include <peakemi/core/Time.h>
#include <peakemi/core/Units.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

/// What was tried to make an equipment pass, and what each try gained: a
/// ferrite, a shorter ground, a capacitor. Kept with the measurement, so the
/// report can say which fix did it and which made no difference.
namespace peakemi {

/// The state of the measurement at one moment.
struct FixOutcome
{
    double worstMarginDb{0.0}; ///< the smallest margin; negative fails
    Hertz worstFrequency{};
    int failing{0};
    int marginal{0};

    friend bool operator==(const FixOutcome&, const FixOutcome&) = default;
};

/// The outcome of @p results, or none when nothing in them was judged.
[[nodiscard]] std::optional<FixOutcome> outcomeOf(const std::vector<MeasurementPoint>& results);

struct FixAttempt
{
    std::string what; ///< "Ferrite on the USB cable"
    std::string note;
    TimePoint loggedAt{};
    std::vector<std::byte> photo; ///< JPEG, or empty
    /// The measurement when the fix was logged, and after the next run.
    std::optional<FixOutcome> before;
    std::optional<FixOutcome> after;

    /// Still waiting for a run to say what it did.
    [[nodiscard]] bool awaitingRun() const { return !after.has_value(); }

    /// How many dB the worst margin went up: positive is better. None until
    /// both ends are known.
    [[nodiscard]] std::optional<double> gainDb() const;

    friend bool operator==(const FixAttempt&, const FixAttempt&) = default;
};

/// After a run: every attempt still waiting gets @p results as its outcome
/// -- fixes logged together were measured together. Returns how many.
int recordFixOutcome(std::vector<FixAttempt>& fixes, const std::vector<MeasurementPoint>& results);

} // namespace peakemi
