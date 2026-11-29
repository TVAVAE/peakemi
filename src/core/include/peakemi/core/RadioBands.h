#pragma once

#include <peakemi/core/Units.h>

#include <span>
#include <string_view>

/// Where transmitters are: the broadcast, mobile, amateur, aviation and ISM
/// bands an unshielded bench picks up, to tell an ambient carrier from the
/// equipment's own emission at a glance.
///
/// European allocations (CEPT, ERC/REC 70-03 for the short-range devices);
/// edges rounded to what shows on a plot. Elsewhere some differ -- FM, TV and
/// the mobile bands most -- so take them as a guide, not a frequency plan.
namespace peakemi {

enum class RadioService : std::uint8_t
{
    Broadcast,
    Mobile,
    Amateur,
    Aviation,
    Ism, ///< industrial, scientific and medical, and short-range devices
};

struct RadioBand
{
    std::string_view name;
    FrequencyRange range;
    RadioService service;
};

[[nodiscard]] std::span<const RadioBand> radioBands();

/// The band @p frequency lies in, or none.
[[nodiscard]] const RadioBand* radioBandAt(Hertz frequency);

} // namespace peakemi
