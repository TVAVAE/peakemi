#pragma once

#include <peakemi/core/CorrectionTable.h>
#include <peakemi/core/Error.h>
#include <peakemi/core/Trace.h>

#include <string>

/// A part of the measurement chain measured with the tracking generator: a
/// sweep with the generator connected straight to the input, a sweep with
/// the part -- a cable, an attenuator, a limiter -- in between, and the
/// difference is what the part loses.
namespace peakemi {

/// The loss of the part as a correction table of @p kind, at most @p points
/// frequencies spread evenly over log frequency, each the average of the
/// sweep points around it so the sweep's noise does not become the table's.
/// Both sweeps must have been made over the same frequencies.
[[nodiscard]] Result<CorrectionTable> lossFromTransmission(const Trace& through,
                                                           const Trace& withPart,
                                                           std::string name,
                                                           CorrectionKind kind,
                                                           int points = 101);

} // namespace peakemi
