#pragma once

#include <peakemi/core/CorrectionTable.h>
#include <peakemi/core/ITransport.h>
#include <peakemi/core/LimitLine.h>
#include <peakemi/core/PeakDetector.h>
#include <peakemi/core/SweepParams.h>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace peakemi {

/// One sweep of the Phase 1 scan, and the sweep segment it belongs to.
struct PlannedSweep
{
    SweepParams params;
    int segment{-1}; ///< index into `sweepSegments`; -1 for the run's own settings
};

/// One band of a scan with its own receiver settings.
struct SweepSegment
{
    FrequencyRange range;
    Hertz rbw{0};                           ///< 0: the bandwidth CISPR 16 sets for the band
    std::chrono::milliseconds sweepTime{0}; ///< 0: the instrument chooses
    std::optional<double> attenuationDb;    ///< none: the run's attenuation
    bool preamp{false};
    Detector detector{Detector::Peak}; ///< for the scan over this band
    /// Sent before the band is scanned or a peak in it verified -- a relay
    /// switched to its antenna or attenuator -- and after: empty for none.
    std::string commandBefore;
    std::string commandAfter;

    [[nodiscard]] Status validate() const;

    friend bool operator==(const SweepSegment&, const SweepSegment&) = default;
};

/// Everything needed to reproduce a run (FR-RUN-6). Stored inside the session,
/// so re-running a saved configuration needs no manual reconfiguration.
struct RunConfiguration
{
    // --- Phase 1: rapid peak profile ---------------------------------------
    FrequencyRange span{megahertz(30), gigahertz(1.0)};
    int phase1Points{1001};
    Detector phase1Detector{Detector::Peak};
    Hertz phase1Rbw{0}; ///< 0 = mandated RBW of the band being swept
    Hertz phase1Vbw{0};
    /// The scan's sweep time; 0 leaves it to the analyzer.
    std::chrono::milliseconds phase1SweepTime{0};
    Decibel refLevel{80.0};
    Decibel attenuation{10.0};
    bool automaticAttenuation{true};
    bool preamp{false};
    /// Maximum points the instrument delivers per sweep; wider spans are split
    /// into that many segments and stitched (architecture.md 5.2).
    int maximumPointsPerSweep{1001};

    /// Bands of the scan with settings of their own, as a receiver is set up
    /// for a standard: 9 kHz bandwidth from 150 kHz to 30 MHz, 120 kHz above.
    /// The scan steps through them in order; any part of the span they leave
    /// out is scanned with the settings above. Empty: one set of settings.
    std::vector<SweepSegment> sweepSegments;

    // --- Peak selection -----------------------------------------------------
    PeakDetectionSettings peaks{};

    // --- Phase 2: dwell verification ---------------------------------------
    Detector verificationDetector{Detector::QuasiPeak};
    std::chrono::milliseconds dwellTime{1000};
    /// Span centred on the peak for the dwell; 0 selects zero span.
    Hertz verificationSpan{kilohertz(200)};
    int verificationPoints{101};
    /// Override the CISPR-mandated RBW; 0 keeps the mandated value.
    Hertz verificationRbw{0};
    /// Frequencies to verify without a Phase 1 scan. When not empty, the run
    /// skips the scan and dwells on these, which is how selected peaks are
    /// re-measured after a change to the equipment under test. Not part of a
    /// saved configuration: it describes one run, not a set-up.
    std::vector<Hertz> verifyOnly;
    /// Sweep the span again and again until stopped, with no peak selection
    /// and no Phase 2: watching an emission change while a probe is moved or
    /// a fix tried. Like `verifyOnly`, it describes one run and is not saved.
    bool live{false};
    /// Live only: a quick look rather than a measurement. Each band is swept
    /// with the coarsest standard bandwidth that takes it in one sweep (not
    /// below what CISPR 16 sets), the peak detector and the analyzer's own
    /// sweep time, so a change on the bench shows in seconds. Not saved.
    bool livePreview{false};

    // --- Commands around the run (FR-RUN-9) ---------------------------------
    /// Sent, in order, once the instrument is ready and before the first sweep.
    /// This is how a LISN, a relay box or a mast that already speaks SCPI is
    /// put into the state a run needs: PeakEmi drives no relays itself, it
    /// forwards what the operator wrote.
    std::vector<std::string> startCommands;
    /// Sent when the run ends -- finished, aborted or failed alike -- so the
    /// setup returns to a safe state even when the run did not get there.
    std::vector<std::string> stopCommands;
    /// How long to wait for each of those commands.
    std::chrono::milliseconds commandTimeout{5000};

    /// Where the commands go -- at the run's start and end and around each
    /// sweep segment: a relay box on a COM port, say. None: over the
    /// instrument's own connection.
    std::optional<TransportDescriptor> commandDevice;

    // --- Run policy ---------------------------------------------------------
    int passes{1};     ///< max-hold passes over the whole loop (FR-RUN-8)
    int maxRetries{2}; ///< bounded retry on instrument errors (FR-RUN-7)
    std::chrono::milliseconds operationTimeout{15000};
    double marginalThresholdDb{6.0};
    /// The lab's expanded measurement uncertainty, k = 2, in dB; where it is
    /// larger than CISPR 16-4-2's U_cispr the difference is added to every
    /// reading before it is judged. None: readings judged as measured.
    std::optional<double> labUncertaintyDb;
    /// Stop the run when a sweep reaches the reference level, rather than
    /// warn and go on: a reading there may be clipped, and a strong signal
    /// may be more than the input should take.
    bool stopOnOverload{false};
    bool autosave{true};
    std::string autosavePath;

    // --- Evaluation inputs --------------------------------------------------
    std::vector<LimitLine> limits;
    std::vector<CorrectionTable> corrections;

    /// Sweep parameters for the Phase 1 scan over @p segment.
    [[nodiscard]] SweepParams phase1SweepParams(FrequencyRange segment) const;

    /// Sweep parameters for the dwell on @p frequency, with the CISPR band's
    /// mandated RBW unless `verificationRbw` overrides it.
    [[nodiscard]] SweepParams phase2SweepParams(Hertz frequency) const;
    /// The same, measured with @p detector.
    [[nodiscard]] SweepParams phase2SweepParams(Hertz frequency, Detector detector) const;

    /// The detectors each peak is verified with: `verificationDetector`, and
    /// every other one a limit line asks for -- quasi-peak and average for a
    /// CISPR pair of limits, both measured in the one run.
    [[nodiscard]] std::vector<Detector> verificationDetectors() const;

    /// Split `span` into segments no wider than the instrument's point budget
    /// can resolve at the required RBW.
    [[nodiscard]] std::vector<FrequencyRange> planSegments() const;

    /// Every sweep of the Phase 1 scan, in order, with its settings: the span
    /// band by band as `sweepSegments` set it out, each split to what the
    /// instrument's point budget resolves at that band's bandwidth.
    [[nodiscard]] std::vector<PlannedSweep> phase1Plan() const;

    /// This configuration made a quick look, as `livePreview` describes.
    [[nodiscard]] RunConfiguration previewed() const;

    /// The sweeps a Live sweep is made of: `phase1Plan()`, or that of
    /// `previewed()` for a quick look.
    [[nodiscard]] std::vector<PlannedSweep> livePlan() const;

    /// The sweep segment that covers @p frequency, or none.
    [[nodiscard]] const SweepSegment* segmentAt(Hertz frequency) const;
    /// Its index in `sweepSegments`, or -1.
    [[nodiscard]] int segmentIndexAt(Hertz frequency) const;

    [[nodiscard]] Status validate() const;

    friend bool operator==(const RunConfiguration&, const RunConfiguration&) = default;
};

} // namespace peakemi
