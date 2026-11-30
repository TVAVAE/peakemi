#pragma once

#include <peakemi/core/CorrectionTable.h>
#include <peakemi/core/InstrumentId.h>
#include <peakemi/core/Time.h>
#include <peakemi/core/Units.h>

#include <chrono>
#include <string>
#include <vector>

namespace peakemi {

/// One Phase 2 verified result, stored with full provenance so the number can
/// be defended months later (FR-RUN-4).
struct MeasurementPoint
{
    Hertz frequency{};
    double rawAmplitude{};       ///< as read from the instrument, in `rawUnit`
    double correctedAmplitude{}; ///< after corrections, in `unit`
    double limitValue{};         ///< NaN when no limit covers the frequency
    double marginDb{};
    AmplitudeUnit rawUnit{AmplitudeUnit::dBuV};
    AmplitudeUnit unit{AmplitudeUnit::dBuV};
    Detector detector{Detector::QuasiPeak};
    Hertz rbw{};
    Hertz vbw{};
    std::chrono::milliseconds dwell{0};
    std::vector<AppliedCorrection> corrections;
    std::string limitName;
    Verdict verdict{Verdict::Unknown};
    InstrumentId instrument;
    TimePoint measuredAt{};
    int pass{1}; ///< index of the max-hold pass this value came from (FR-RUN-8)
    /// The ambient comes within a few dB of this level: it may not be the
    /// equipment's own (see markAmbient()).
    bool ambient{false};
    /// The antenna polarisation or table position it was measured at, as the
    /// run's session named it; empty when none was.
    std::string position;
    /// What the lab's measurement uncertainty added before the point was
    /// judged: its margin and verdict include it, its level does not.
    double uncertaintyAllowanceDb{0.0};
    /// The known emission it was taken for when it was measured -- "USB
    /// 480 MHz", "CPU clock 25 MHz ×4" -- or empty.
    std::string knownAs;

    friend bool operator==(const MeasurementPoint&, const MeasurementPoint&) = default;
};

} // namespace peakemi
