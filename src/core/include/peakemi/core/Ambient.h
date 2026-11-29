#pragma once

#include <peakemi/core/MeasurementPoint.h>
#include <peakemi/core/Trace.h>

#include <vector>

/// Telling the equipment's emissions from the ambient: a scan with the
/// equipment switched off, compared with what was verified with it on.
namespace peakemi {

/// How close to a verified level the ambient may come before the point is
/// taken as possibly ambient: within 6 dB, the two cannot be told apart.
inline constexpr double AmbientMarginDb = 6.0;

/// The highest ambient level within the resolution bandwidth of @p frequency
/// (at least the scan's own bin spacing either side); NaN where the ambient
/// scan does not reach.
[[nodiscard]] double ambientLevelAt(const Trace& ambient, Hertz frequency, Hertz bandwidth);

/// Marks each point whose ambient comes within @p marginDb of its level,
/// and clears the mark on the others. The verdict is left as it is: an
/// ambient signal is noted for the operator to judge, not excused.
void markAmbient(std::vector<MeasurementPoint>& points,
                 const Trace& ambient,
                 double marginDb = AmbientMarginDb);

} // namespace peakemi
