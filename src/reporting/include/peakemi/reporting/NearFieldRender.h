#pragma once

#include <peakemi/core/NearFieldMap.h>

#include <QColor>
#include <QImage>

namespace peakemi::reporting {

/// The colour of @p level between @p low (dark blue) and @p high (red).
[[nodiscard]] QColor heatColour(double level, double low, double high);

/// The board's photo @p width pixels wide, the levels between the spots
/// laid over it as a translucent colour map, the spots themselves marked
/// with their level, and the colour scale beside it. Without a photo, the
/// map on a plain ground.
[[nodiscard]] QImage renderNearFieldMap(const NearFieldMap& map, int width);

} // namespace peakemi::reporting
