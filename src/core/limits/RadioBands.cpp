#include <peakemi/core/RadioBands.h>

#include <array>

namespace peakemi {
namespace {

using enum RadioService;

constexpr FrequencyRange band(std::int64_t startHz, std::int64_t stopHz)
{
    return FrequencyRange{Hertz{startHz}, Hertz{stopHz}};
}

// In frequency order.
constexpr std::array Bands{
    RadioBand{"LW broadcast", band(148'500, 283'500), Broadcast},
    RadioBand{"MW broadcast", band(526'500, 1'606'500), Broadcast},
    RadioBand{"49 m broadcast", band(5'900'000, 6'200'000), Broadcast},
    RadioBand{"41 m broadcast", band(7'200'000, 7'450'000), Broadcast},
    RadioBand{"31 m broadcast", band(9'400'000, 9'900'000), Broadcast},
    RadioBand{"ISM 13.56 MHz", band(13'553'000, 13'567'000), Ism},
    RadioBand{"ISM 27 MHz / CB", band(26'957'000, 27'405'000), Ism},
    RadioBand{"ISM 40.68 MHz", band(40'660'000, 40'700'000), Ism},
    RadioBand{"FM broadcast", band(87'500'000, 108'000'000), Broadcast},
    RadioBand{"Airband", band(108'000'000, 137'000'000), Aviation},
    RadioBand{"2 m amateur", band(144'000'000, 146'000'000), Amateur},
    RadioBand{"DAB (band III)", band(174'000'000, 240'000'000), Broadcast},
    RadioBand{"TETRA", band(380'000'000, 400'000'000), Mobile},
    RadioBand{"ISM 433 MHz", band(433'050'000, 434'790'000), Ism},
    RadioBand{"DVB-T (UHF)", band(470'000'000, 694'000'000), Broadcast},
    RadioBand{"LTE 800", band(791'000'000, 862'000'000), Mobile},
    RadioBand{"SRD 868 MHz", band(863'000'000, 870'000'000), Ism},
    RadioBand{"GSM / LTE 900", band(880'000'000, 960'000'000), Mobile},
    RadioBand{"GSM / LTE 1800", band(1'710'000'000, 1'880'000'000), Mobile},
    RadioBand{"UMTS / LTE 2100", band(1'920'000'000, 2'170'000'000), Mobile},
    RadioBand{"Wi-Fi / ISM 2.4 GHz", band(2'400'000'000, 2'483'500'000), Ism},
    RadioBand{"LTE 2600", band(2'500'000'000, 2'690'000'000), Mobile},
    RadioBand{"5G 3.5 GHz", band(3'400'000'000, 3'800'000'000), Mobile},
    RadioBand{"Wi-Fi 5 GHz", band(5'150'000'000, 5'875'000'000), Ism},
};

} // namespace

std::span<const RadioBand> radioBands()
{
    return Bands;
}

const RadioBand* radioBandAt(Hertz frequency)
{
    for (const auto& entry : Bands) {
        if (entry.range.contains(frequency)) {
            return &entry;
        }
    }
    return nullptr;
}

} // namespace peakemi
