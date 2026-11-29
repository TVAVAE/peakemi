#include <peakemi/core/LimitCatalogue.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace peakemi {
namespace {

[[nodiscard]] LimitPoint breakpoint(Hertz frequency,
                                    double amplitude,
                                    Interpolation interpolation = Interpolation::LogFrequency)
{
    return LimitPoint{
        .frequency = frequency, .amplitude = amplitude, .interpolationToNext = interpolation};
}

/// A catalogue entry: everything but the name, standard, note and points
/// follows from its kind, class and detector.
[[nodiscard]] LimitLine entry(std::string name,
                              std::string standard,
                              std::string note,
                              EmissionKind kind,
                              EquipmentClass equipmentClass,
                              Detector detector,
                              double distanceMetres,
                              std::vector<LimitPoint> points)
{
    return LimitLine{.name = std::move(name),
                     .standard = std::move(standard),
                     .note = std::move(note),
                     .kind = kind,
                     .equipmentClass = equipmentClass,
                     .detector = detector,
                     .unit = kind == EmissionKind::Radiated ? AmplitudeUnit::dBuV_per_m
                                                            : AmplitudeUnit::dBuV,
                     .measurementDistanceMetres = distanceMetres,
                     .builtIn = true,
                     .points = std::move(points)};
}

/// The mains-port limits CISPR 11, 14-1, 15, 32 and EN 61000-6-3 share for
/// class B: falling with log frequency over 150 - 500 kHz, then flat to 5 MHz
/// and a step up to 30 MHz. @p averageAt150k is 56 dBuV in most, 59 dBuV in
/// CISPR 14-1.
[[nodiscard]] std::vector<LimitPoint> classBMains(Detector detector, double averageAt150k = 56.0)
{
    if (detector == Detector::QuasiPeak) {
        return {breakpoint(kilohertz(150), 66.0),
                breakpoint(kilohertz(500), 56.0, Interpolation::Step),
                breakpoint(megahertz(5), 60.0, Interpolation::Step),
                breakpoint(megahertz(30), 60.0, Interpolation::Step)};
    }
    return {breakpoint(kilohertz(150), averageAt150k),
            breakpoint(kilohertz(500), 46.0, Interpolation::Step),
            breakpoint(megahertz(5), 50.0, Interpolation::Step),
            breakpoint(megahertz(30), 50.0, Interpolation::Step)};
}

/// The class A mains-port limits: 79/66 dBuV to 500 kHz, 73/60 dBuV above.
[[nodiscard]] std::vector<LimitPoint> classAMains(Detector detector)
{
    const bool quasiPeak = detector == Detector::QuasiPeak;
    return {breakpoint(kilohertz(150), quasiPeak ? 79.0 : 66.0, Interpolation::Step),
            breakpoint(kilohertz(500), quasiPeak ? 73.0 : 60.0, Interpolation::Step),
            breakpoint(megahertz(30), quasiPeak ? 73.0 : 60.0, Interpolation::Step)};
}

/// Two radiated levels, below and above 230 MHz, to 1 GHz.
[[nodiscard]] std::vector<LimitPoint> radiated(double below230, double above230)
{
    return {breakpoint(megahertz(30), below230, Interpolation::Step),
            breakpoint(megahertz(230), above230, Interpolation::Step),
            breakpoint(gigahertz(1.0), above230, Interpolation::Step)};
}

/// Two levels above 1 GHz, 1 - 3 GHz and 3 - 6 GHz.
[[nodiscard]] std::vector<LimitPoint> aboveOneGigahertz(double below3, double above3)
{
    return {breakpoint(gigahertz(1.0), below3, Interpolation::Step),
            breakpoint(gigahertz(3.0), above3, Interpolation::Step),
            breakpoint(gigahertz(6.0), above3, Interpolation::Step)};
}

[[nodiscard]] std::vector<LimitLine> makeCatalogue()
{
    std::vector<LimitLine> catalogue;

    // --- CISPR 32 / EN 55032 conducted, mains port, 150 kHz - 30 MHz ---------
    catalogue.push_back(
        LimitLine{.name = "CISPR 32 Class B conducted (QP)",
                  .standard = "CISPR 32:2015 / EN 55032:2015, Table A.3",
                  .note = "Mains port, quasi-peak. 66 dBuV falling to 56 dBuV over 150-500 kHz, "
                          "then 56 dBuV to 5 MHz and 60 dBuV to 30 MHz.",
                  .kind = EmissionKind::Conducted,
                  .equipmentClass = EquipmentClass::ClassB,
                  .detector = Detector::QuasiPeak,
                  .unit = AmplitudeUnit::dBuV,
                  .measurementDistanceMetres = 0.0,
                  .builtIn = true,
                  .points = {breakpoint(kilohertz(150), 66.0),
                             breakpoint(kilohertz(500), 56.0, Interpolation::Step),
                             breakpoint(megahertz(5), 60.0, Interpolation::Step),
                             breakpoint(megahertz(30), 60.0, Interpolation::Step)}});

    catalogue.push_back(
        LimitLine{.name = "CISPR 32 Class B conducted (AV)",
                  .standard = "CISPR 32:2015 / EN 55032:2015, Table A.3",
                  .note = "Mains port, average detector.",
                  .kind = EmissionKind::Conducted,
                  .equipmentClass = EquipmentClass::ClassB,
                  .detector = Detector::Average,
                  .unit = AmplitudeUnit::dBuV,
                  .measurementDistanceMetres = 0.0,
                  .builtIn = true,
                  .points = {breakpoint(kilohertz(150), 56.0),
                             breakpoint(kilohertz(500), 46.0, Interpolation::Step),
                             breakpoint(megahertz(5), 50.0, Interpolation::Step),
                             breakpoint(megahertz(30), 50.0, Interpolation::Step)}});

    catalogue.push_back(
        LimitLine{.name = "CISPR 32 Class A conducted (QP)",
                  .standard = "CISPR 32:2015 / EN 55032:2015, Table A.6",
                  .note = "Mains port, quasi-peak.",
                  .kind = EmissionKind::Conducted,
                  .equipmentClass = EquipmentClass::ClassA,
                  .detector = Detector::QuasiPeak,
                  .unit = AmplitudeUnit::dBuV,
                  .measurementDistanceMetres = 0.0,
                  .builtIn = true,
                  .points = {breakpoint(kilohertz(150), 79.0, Interpolation::Step),
                             breakpoint(kilohertz(500), 73.0, Interpolation::Step),
                             breakpoint(megahertz(30), 73.0, Interpolation::Step)}});

    catalogue.push_back(
        LimitLine{.name = "CISPR 32 Class A conducted (AV)",
                  .standard = "CISPR 32:2015 / EN 55032:2015, Table A.6",
                  .note = "Mains port, average detector.",
                  .kind = EmissionKind::Conducted,
                  .equipmentClass = EquipmentClass::ClassA,
                  .detector = Detector::Average,
                  .unit = AmplitudeUnit::dBuV,
                  .measurementDistanceMetres = 0.0,
                  .builtIn = true,
                  .points = {breakpoint(kilohertz(150), 66.0, Interpolation::Step),
                             breakpoint(kilohertz(500), 60.0, Interpolation::Step),
                             breakpoint(megahertz(30), 60.0, Interpolation::Step)}});

    // --- CISPR 32 / EN 55032 radiated, 30 MHz - 1 GHz ------------------------
    catalogue.push_back(
        LimitLine{.name = "CISPR 32 Class B radiated 10 m (QP)",
                  .standard = "CISPR 32:2015 / EN 55032:2015, Table A.4",
                  .note = "Measurement distance 10 m, quasi-peak.",
                  .kind = EmissionKind::Radiated,
                  .equipmentClass = EquipmentClass::ClassB,
                  .detector = Detector::QuasiPeak,
                  .unit = AmplitudeUnit::dBuV_per_m,
                  .measurementDistanceMetres = 10.0,
                  .builtIn = true,
                  .points = {breakpoint(megahertz(30), 30.0, Interpolation::Step),
                             breakpoint(megahertz(230), 37.0, Interpolation::Step),
                             breakpoint(gigahertz(1.0), 37.0, Interpolation::Step)}});

    catalogue.push_back(
        LimitLine{.name = "CISPR 32 Class A radiated 10 m (QP)",
                  .standard = "CISPR 32:2015 / EN 55032:2015, Table A.7",
                  .note = "Measurement distance 10 m, quasi-peak.",
                  .kind = EmissionKind::Radiated,
                  .equipmentClass = EquipmentClass::ClassA,
                  .detector = Detector::QuasiPeak,
                  .unit = AmplitudeUnit::dBuV_per_m,
                  .measurementDistanceMetres = 10.0,
                  .builtIn = true,
                  .points = {breakpoint(megahertz(30), 40.0, Interpolation::Step),
                             breakpoint(megahertz(230), 47.0, Interpolation::Step),
                             breakpoint(gigahertz(1.0), 47.0, Interpolation::Step)}});

    // --- FCC 47 CFR Part 15 subpart B ---------------------------------------
    catalogue.push_back(
        LimitLine{.name = "FCC Part 15B Class B conducted (QP)",
                  .standard = "47 CFR 15.107(a)",
                  .note = "AC power line conducted, quasi-peak.",
                  .kind = EmissionKind::Conducted,
                  .equipmentClass = EquipmentClass::ClassB,
                  .detector = Detector::QuasiPeak,
                  .unit = AmplitudeUnit::dBuV,
                  .measurementDistanceMetres = 0.0,
                  .builtIn = true,
                  .points = {breakpoint(kilohertz(150), 66.0),
                             breakpoint(kilohertz(500), 56.0, Interpolation::Step),
                             breakpoint(megahertz(5), 60.0, Interpolation::Step),
                             breakpoint(megahertz(30), 60.0, Interpolation::Step)}});

    catalogue.push_back(
        LimitLine{.name = "FCC Part 15B Class A conducted (QP)",
                  .standard = "47 CFR 15.107(b)",
                  .note = "AC power line conducted, quasi-peak.",
                  .kind = EmissionKind::Conducted,
                  .equipmentClass = EquipmentClass::ClassA,
                  .detector = Detector::QuasiPeak,
                  .unit = AmplitudeUnit::dBuV,
                  .measurementDistanceMetres = 0.0,
                  .builtIn = true,
                  .points = {breakpoint(kilohertz(150), 79.0, Interpolation::Step),
                             breakpoint(kilohertz(500), 73.0, Interpolation::Step),
                             breakpoint(megahertz(30), 73.0, Interpolation::Step)}});

    catalogue.push_back(
        LimitLine{.name = "FCC Part 15B Class B radiated 3 m (QP)",
                  .standard = "47 CFR 15.109(a)",
                  .note = "Measurement distance 3 m; field strength limits converted to dBuV/m.",
                  .kind = EmissionKind::Radiated,
                  .equipmentClass = EquipmentClass::ClassB,
                  .detector = Detector::QuasiPeak,
                  .unit = AmplitudeUnit::dBuV_per_m,
                  .measurementDistanceMetres = 3.0,
                  .builtIn = true,
                  .points = {breakpoint(megahertz(30), 40.0, Interpolation::Step),
                             breakpoint(megahertz(88), 43.5, Interpolation::Step),
                             breakpoint(megahertz(216), 46.0, Interpolation::Step),
                             breakpoint(megahertz(960), 54.0, Interpolation::Step),
                             breakpoint(gigahertz(1.0), 54.0, Interpolation::Step)}});

    catalogue.push_back(
        LimitLine{.name = "FCC Part 15B Class A radiated 10 m (QP)",
                  .standard = "47 CFR 15.109(b)",
                  .note = "Measurement distance 10 m; field strength limits converted to dBuV/m.",
                  .kind = EmissionKind::Radiated,
                  .equipmentClass = EquipmentClass::ClassA,
                  .detector = Detector::QuasiPeak,
                  .unit = AmplitudeUnit::dBuV_per_m,
                  .measurementDistanceMetres = 10.0,
                  .builtIn = true,
                  .points = {breakpoint(megahertz(30), 39.0, Interpolation::Step),
                             breakpoint(megahertz(88), 43.5, Interpolation::Step),
                             breakpoint(megahertz(216), 46.4, Interpolation::Step),
                             breakpoint(megahertz(960), 49.5, Interpolation::Step),
                             breakpoint(gigahertz(1.0), 49.5, Interpolation::Step)}});

    // --- More of the same standards ------------------------------------------
    using enum EmissionKind;
    using enum EquipmentClass;
    constexpr auto QP = Detector::QuasiPeak;
    constexpr auto AV = Detector::Average;
    constexpr auto PK = Detector::Peak;

    catalogue.push_back(entry("FCC Part 15B Class B conducted (AV)",
                              "47 CFR 15.107(a)",
                              "AC power line conducted, average detector.",
                              Conducted,
                              ClassB,
                              AV,
                              0.0,
                              classBMains(AV)));
    catalogue.push_back(entry("FCC Part 15B Class A conducted (AV)",
                              "47 CFR 15.107(b)",
                              "AC power line conducted, average detector.",
                              Conducted,
                              ClassA,
                              AV,
                              0.0,
                              classAMains(AV)));

    catalogue.push_back(entry("CISPR 32 Class B radiated 3 m (QP)",
                              "CISPR 32:2015 / EN 55032:2015, Table A.4",
                              "Measurement distance 3 m, quasi-peak.",
                              Radiated,
                              ClassB,
                              QP,
                              3.0,
                              radiated(40.0, 47.0)));
    catalogue.push_back(entry("CISPR 32 Class A radiated 3 m (QP)",
                              "CISPR 32:2015 / EN 55032:2015, Table A.2",
                              "Measurement distance 3 m, quasi-peak.",
                              Radiated,
                              ClassA,
                              QP,
                              3.0,
                              radiated(50.0, 57.0)));
    catalogue.push_back(entry("CISPR 32 Class B above 1 GHz 3 m (AV)",
                              "CISPR 32:2015 / EN 55032:2015, Table A.5",
                              "1 - 6 GHz at 3 m, average detector, 1 MHz bandwidth.",
                              Radiated,
                              ClassB,
                              AV,
                              3.0,
                              aboveOneGigahertz(50.0, 54.0)));
    catalogue.push_back(entry("CISPR 32 Class B above 1 GHz 3 m (PK)",
                              "CISPR 32:2015 / EN 55032:2015, Table A.5",
                              "1 - 6 GHz at 3 m, peak detector, 1 MHz bandwidth.",
                              Radiated,
                              ClassB,
                              PK,
                              3.0,
                              aboveOneGigahertz(70.0, 74.0)));
    catalogue.push_back(entry("CISPR 32 Class A above 1 GHz 3 m (AV)",
                              "CISPR 32:2015 / EN 55032:2015, Table A.3",
                              "1 - 6 GHz at 3 m, average detector, 1 MHz bandwidth.",
                              Radiated,
                              ClassA,
                              AV,
                              3.0,
                              aboveOneGigahertz(56.0, 60.0)));
    catalogue.push_back(entry("CISPR 32 Class A above 1 GHz 3 m (PK)",
                              "CISPR 32:2015 / EN 55032:2015, Table A.3",
                              "1 - 6 GHz at 3 m, peak detector, 1 MHz bandwidth.",
                              Radiated,
                              ClassA,
                              PK,
                              3.0,
                              aboveOneGigahertz(76.0, 80.0)));

    // --- CISPR 11 / EN 55011, group 1 ------------------------------------------
    for (const auto detector : {QP, AV}) {
        const std::string suffix = detector == QP ? " (QP)" : " (AV)";
        catalogue.push_back(entry("CISPR 11 Class B conducted" + suffix,
                                  "CISPR 11:2015 / EN 55011:2016, group 1, Table 2",
                                  "Mains port, group 1 equipment.",
                                  Conducted,
                                  ClassB,
                                  detector,
                                  0.0,
                                  classBMains(detector)));
        catalogue.push_back(entry("CISPR 11 Class A conducted" + suffix,
                                  "CISPR 11:2015 / EN 55011:2016, group 1, Table 1",
                                  "Mains port, group 1 equipment of up to 20 kVA rated input.",
                                  Conducted,
                                  ClassA,
                                  detector,
                                  0.0,
                                  classAMains(detector)));
    }
    catalogue.push_back(entry("CISPR 11 Class B radiated 10 m (QP)",
                              "CISPR 11:2015 / EN 55011:2016, group 1, Table 5",
                              "Measurement distance 10 m, group 1 equipment.",
                              Radiated,
                              ClassB,
                              QP,
                              10.0,
                              radiated(30.0, 37.0)));
    catalogue.push_back(entry("CISPR 11 Class A radiated 10 m (QP)",
                              "CISPR 11:2015 / EN 55011:2016, group 1, Table 4",
                              "Measurement distance 10 m, group 1 equipment.",
                              Radiated,
                              ClassA,
                              QP,
                              10.0,
                              radiated(40.0, 47.0)));

    // --- CISPR 14-1 / EN 55014-1, household appliances --------------------------
    catalogue.push_back(entry("CISPR 14-1 conducted (QP)",
                              "CISPR 14-1:2020 / EN IEC 55014-1:2021, Table 1",
                              "Mains terminals of household appliances and tools.",
                              Conducted,
                              Unspecified,
                              QP,
                              0.0,
                              classBMains(QP)));
    catalogue.push_back(entry("CISPR 14-1 conducted (AV)",
                              "CISPR 14-1:2020 / EN IEC 55014-1:2021, Table 1",
                              "Mains terminals; 59 dBuV falling to 46 dBuV over 150-500 kHz.",
                              Conducted,
                              Unspecified,
                              AV,
                              0.0,
                              classBMains(AV, 59.0)));

    // --- CISPR 15 / EN 55015, lighting -----------------------------------------
    catalogue.push_back(
        entry("CISPR 15 conducted (QP)",
              "CISPR 15:2018 / EN IEC 55015:2019, Table 1",
              "Mains terminals of lighting equipment: 110 dBuV from 9 kHz, 90 falling to 80 "
              "dBuV over 50-150 kHz, then the class B mains limit.",
              Conducted,
              Unspecified,
              QP,
              0.0,
              {breakpoint(kilohertz(9), 110.0, Interpolation::Step),
               breakpoint(kilohertz(50), 90.0),
               breakpoint(kilohertz(150), 80.0),
               breakpoint(kilohertz(150), 66.0),
               breakpoint(kilohertz(500), 56.0, Interpolation::Step),
               breakpoint(megahertz(5), 60.0, Interpolation::Step),
               breakpoint(megahertz(30), 60.0, Interpolation::Step)}));
    catalogue.push_back(entry("CISPR 15 conducted (AV)",
                              "CISPR 15:2018 / EN IEC 55015:2019, Table 1",
                              "Mains terminals of lighting equipment; no average limit below "
                              "150 kHz.",
                              Conducted,
                              Unspecified,
                              AV,
                              0.0,
                              classBMains(AV)));

    // --- Generic standards -----------------------------------------------------
    for (const auto detector : {QP, AV}) {
        const std::string suffix = detector == QP ? " (QP)" : " (AV)";
        catalogue.push_back(entry("EN 61000-6-3 conducted" + suffix,
                                  "EN 61000-6-3:2007+A1:2011, Table 1",
                                  "Residential, commercial and light industry; AC mains port.",
                                  Conducted,
                                  ClassB,
                                  detector,
                                  0.0,
                                  classBMains(detector)));
        catalogue.push_back(entry("EN 61000-6-4 conducted" + suffix,
                                  "EN 61000-6-4:2007+A1:2011, Table 1",
                                  "Industrial environments; AC mains port.",
                                  Conducted,
                                  ClassA,
                                  detector,
                                  0.0,
                                  classAMains(detector)));
    }
    catalogue.push_back(entry("EN 61000-6-3 radiated 10 m (QP)",
                              "EN 61000-6-3:2007+A1:2011, Table 1",
                              "Residential, commercial and light industry; 10 m.",
                              Radiated,
                              ClassB,
                              QP,
                              10.0,
                              radiated(30.0, 37.0)));
    catalogue.push_back(entry("EN 61000-6-4 radiated 10 m (QP)",
                              "EN 61000-6-4:2007+A1:2011, Table 1",
                              "Industrial environments; 10 m.",
                              Radiated,
                              ClassA,
                              QP,
                              10.0,
                              radiated(40.0, 47.0)));

    // --- MIL-STD-461G ----------------------------------------------------------
    catalogue.push_back(entry("MIL-STD-461G CE102 28 V (PK)",
                              "MIL-STD-461G, Figure CE102-1",
                              "Power leads, basic curve for 28 V and below: 94 dBuV at 10 kHz "
                              "falling to 60 dBuV at 500 kHz, then 60 dBuV to 10 MHz.",
                              Conducted,
                              Unspecified,
                              PK,
                              0.0,
                              {breakpoint(kilohertz(10), 94.0),
                               breakpoint(kilohertz(500), 60.0, Interpolation::Step),
                               breakpoint(megahertz(10), 60.0, Interpolation::Step)}));

    return catalogue;
}

} // namespace

std::span<const LimitLine> builtInLimitLines()
{
    static const std::vector<LimitLine> catalogue = makeCatalogue();
    return catalogue;
}

std::optional<LimitLine> builtInLimitLine(std::string_view name)
{
    const auto catalogue = builtInLimitLines();
    const auto found = std::find_if(catalogue.begin(),
                                    catalogue.end(),
                                    [name](const LimitLine& line) { return line.name == name; });
    if (found == catalogue.end()) {
        return std::nullopt;
    }
    return *found;
}

std::vector<std::string> builtInLimitLineNames()
{
    std::vector<std::string> names;
    for (const auto& line : builtInLimitLines()) {
        names.push_back(line.name);
    }
    return names;
}

} // namespace peakemi
