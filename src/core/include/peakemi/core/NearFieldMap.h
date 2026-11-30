#pragma once

#include <peakemi/core/Units.h>

#include <cstddef>
#include <string>
#include <vector>

/// A near-field scan of a board: a photo of it, and the level a probe read at
/// each spot it was held over, to see where on the board it radiates.
namespace peakemi {

struct NearFieldSpot
{
    double x{}; ///< 0 at the photo's left edge, 1 at its right
    double y{}; ///< 0 at the top, 1 at the bottom
    double level{};

    friend bool operator==(const NearFieldSpot&, const NearFieldSpot&) = default;
};

struct NearFieldMap
{
    std::string title;
    std::vector<std::byte> photo; ///< PNG or JPEG, as loaded
    std::vector<NearFieldSpot> spots;
    FrequencyRange band; ///< the levels are the highest in this band
    AmplitudeUnit unit{AmplitudeUnit::dBuV};

    friend bool operator==(const NearFieldMap&, const NearFieldMap&) = default;
};

} // namespace peakemi
