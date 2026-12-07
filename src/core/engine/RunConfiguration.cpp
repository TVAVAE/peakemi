#include <peakemi/core/CisprBands.h>
#include <peakemi/core/RunConfiguration.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace peakemi {
namespace {

/// @p range split into pieces no wider than @p points bins at @p rbw: a
/// sweep may not step further than the resolution bandwidth between bins,
/// otherwise narrowband emissions fall between the samples.
[[nodiscard]] std::vector<FrequencyRange> splitToBudget(FrequencyRange range, Hertz rbw, int points)
{
    std::vector<FrequencyRange> pieces;
    if (!range.isValid()) {
        return pieces;
    }
    const auto binBudget = static_cast<double>(std::max(points, 2) - 1);
    const auto maximumWidth =
        Hertz{static_cast<std::int64_t>(binBudget * static_cast<double>(rbw.value()))};
    if (maximumWidth <= Hertz{0} || range.width() <= maximumWidth) {
        pieces.push_back(range);
        return pieces;
    }
    const auto count = static_cast<int>(std::ceil(static_cast<double>(range.width().value()) /
                                                  static_cast<double>(maximumWidth.value())));
    pieces.reserve(static_cast<std::size_t>(count));
    const Hertz step = range.width() / count;
    Hertz start = range.start;
    for (int i = 0; i < count; ++i) {
        const Hertz stop = (i == count - 1) ? range.stop : start + step;
        pieces.push_back(FrequencyRange{start, stop});
        start = stop;
    }
    return pieces;
}

} // namespace

Status SweepSegment::validate() const
{
    if (!range.isValid()) {
        return fail(ErrorCode::InvalidConfiguration, "a sweep segment's band is empty or inverted");
    }
    if (rbw < Hertz{0} || sweepTime.count() < 0) {
        return fail(ErrorCode::InvalidConfiguration,
                    "a sweep segment's bandwidth and sweep time cannot be negative");
    }
    return {};
}

SweepParams RunConfiguration::phase1SweepParams(FrequencyRange segment) const
{
    const Hertz rbw =
        phase1Rbw > Hertz{0} ? phase1Rbw : mandatedResolutionBandwidth(segment.centre());
    return SweepParams{.span = segment,
                       .rbw = rbw,
                       .vbw = phase1Vbw,
                       .detector = phase1Detector,
                       .points = phase1Points,
                       .refLevel = refLevel,
                       .attenuation = attenuation,
                       .automaticAttenuation = automaticAttenuation,
                       .preamp = preamp,
                       .sweepTime = phase1SweepTime};
}

SweepParams RunConfiguration::phase2SweepParams(Hertz frequency) const
{
    return phase2SweepParams(frequency, verificationDetector);
}

std::vector<Detector> RunConfiguration::verificationDetectors() const
{
    std::vector<Detector> detectors{verificationDetector};
    for (const auto& limit : limits) {
        // A peak limit is judged on the scan's peak values already; the
        // detectors that need a dwell are the ones measured again.
        if (limit.detector == Detector::Peak || limit.detector == Detector::Sample) {
            continue;
        }
        if (std::ranges::find(detectors, limit.detector) == detectors.end()) {
            detectors.push_back(limit.detector);
        }
    }
    return detectors;
}

SweepParams RunConfiguration::phase2SweepParams(Hertz frequency, Detector detector) const
{
    // A peak is verified as its band was scanned: with that band's
    // bandwidth, attenuation and preamp, unless the verification overrides
    // the bandwidth.
    const auto* segment = segmentAt(frequency);
    const Hertz rbw = verificationRbw > Hertz{0} ? verificationRbw
                      : segment != nullptr && segment->rbw > Hertz{0}
                          ? segment->rbw
                          : mandatedResolutionBandwidth(frequency);
    const Hertz half = verificationSpan / 2;
    SweepParams params{.span = FrequencyRange{frequency - half, frequency + half},
                       .rbw = rbw,
                       .vbw = Hertz{0},
                       .detector = detector,
                       .points = verificationPoints,
                       .refLevel = refLevel,
                       .attenuation = attenuation,
                       .automaticAttenuation = automaticAttenuation,
                       .preamp = preamp,
                       .sweepTime = dwellTime};
    if (segment != nullptr) {
        params.preamp = segment->preamp;
        if (segment->attenuationDb) {
            params.automaticAttenuation = false;
            params.attenuation = Decibel{*segment->attenuationDb};
        }
    }
    return params;
}

std::vector<FrequencyRange> RunConfiguration::planSegments() const
{
    const Hertz rbw = phase1Rbw > Hertz{0} ? phase1Rbw : mandatedResolutionBandwidth(span.centre());
    return splitToBudget(span, rbw, phase1Points);
}

namespace {

/// The coarsest step a quick look needs to take @p range in one sweep of
/// @p points, from the bandwidths every analyzer has; never finer than
/// @p floor.
[[nodiscard]] Hertz previewBandwidth(FrequencyRange range, int points, Hertz floor)
{
    constexpr std::array<std::int64_t, 6> Standard{
        10'000, 30'000, 100'000, 300'000, 1'000'000, 3'000'000};
    const auto bins = static_cast<double>(std::max(points, 2) - 1);
    const auto needed = static_cast<double>(range.width().value()) / bins;
    for (const auto bandwidth : Standard) {
        if (static_cast<double>(bandwidth) >= needed) {
            return std::max(Hertz{bandwidth}, floor);
        }
    }
    return std::max(Hertz{Standard.back()}, floor);
}

} // namespace

RunConfiguration RunConfiguration::previewed() const
{
    RunConfiguration quick = *this;
    quick.phase1Rbw =
        previewBandwidth(span, phase1Points, mandatedResolutionBandwidth(span.centre()));
    quick.phase1Vbw = Hertz{0};
    quick.phase1SweepTime = std::chrono::milliseconds{0};
    quick.phase1Detector = Detector::Peak;
    for (auto& segment : quick.sweepSegments) {
        const FrequencyRange band{std::max(segment.range.start, span.start),
                                  std::min(segment.range.stop, span.stop)};
        const Hertz floor =
            segment.rbw > Hertz{0} ? segment.rbw : mandatedResolutionBandwidth(band.centre());
        segment.rbw = band.isValid() ? previewBandwidth(band, phase1Points, floor) : floor;
        segment.sweepTime = std::chrono::milliseconds{0};
        segment.detector = Detector::Peak;
    }
    return quick;
}

std::vector<PlannedSweep> RunConfiguration::livePlan() const
{
    return livePreview ? previewed().phase1Plan() : phase1Plan();
}

int RunConfiguration::segmentIndexAt(Hertz frequency) const
{
    for (std::size_t i = 0; i < sweepSegments.size(); ++i) {
        if (sweepSegments[i].range.contains(frequency)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

const SweepSegment* RunConfiguration::segmentAt(Hertz frequency) const
{
    const int index = segmentIndexAt(frequency);
    return index < 0 ? nullptr : &sweepSegments[static_cast<std::size_t>(index)];
}

std::vector<PlannedSweep> RunConfiguration::phase1Plan() const
{
    std::vector<PlannedSweep> plan;
    if (!span.isValid()) {
        return plan;
    }
    const auto addPlain = [this, &plan](FrequencyRange range) {
        const Hertz rbw =
            phase1Rbw > Hertz{0} ? phase1Rbw : mandatedResolutionBandwidth(range.centre());
        const auto pieces = splitToBudget(range, rbw, phase1Points);
        plan.reserve(plan.size() + pieces.size());
        for (const auto& piece : pieces) {
            plan.push_back(PlannedSweep{.params = phase1SweepParams(piece), .segment = -1});
        }
    };
    if (sweepSegments.empty()) {
        addPlain(span);
        return plan;
    }

    // Band by band from the start of the span: a band that overlaps the one
    // before starts where that one ends, a gap is scanned plainly.
    std::vector<std::size_t> order(sweepSegments.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::ranges::sort(order, [this](std::size_t a, std::size_t b) {
        return sweepSegments[a].range.start < sweepSegments[b].range.start;
    });
    Hertz cursor = span.start;
    for (const auto index : order) {
        const auto& segment = sweepSegments[index];
        const Hertz start = std::max(segment.range.start, cursor);
        const Hertz stop = std::min(segment.range.stop, span.stop);
        if (stop <= start) {
            continue;
        }
        if (start > cursor) {
            addPlain(FrequencyRange{cursor, start});
        }
        const FrequencyRange band{start, stop};
        const Hertz rbw = segment.rbw > Hertz{0} ? segment.rbw
                          : phase1Rbw > Hertz{0} ? phase1Rbw
                                                 : mandatedResolutionBandwidth(band.centre());
        const auto pieces = splitToBudget(band, rbw, phase1Points);
        plan.reserve(plan.size() + pieces.size());
        for (const auto& piece : pieces) {
            auto params = phase1SweepParams(piece);
            params.rbw = rbw;
            params.detector = segment.detector;
            params.preamp = segment.preamp;
            params.sweepTime = segment.sweepTime;
            if (segment.attenuationDb) {
                params.automaticAttenuation = false;
                params.attenuation = Decibel{*segment.attenuationDb};
            }
            plan.push_back(PlannedSweep{.params = params, .segment = static_cast<int>(index)});
        }
        cursor = stop;
        if (cursor >= span.stop) {
            break;
        }
    }
    if (cursor < span.stop) {
        addPlain(FrequencyRange{cursor, span.stop});
    }
    return plan;
}

Status RunConfiguration::validate() const
{
    if (!span.isValid()) {
        return fail(ErrorCode::InvalidConfiguration, "the scan span is empty or inverted");
    }
    if (phase1Points < 2) {
        return fail(ErrorCode::InvalidConfiguration, "phase 1 needs at least two trace points");
    }
    if (passes < 1) {
        return fail(ErrorCode::InvalidConfiguration, "a run needs at least one pass");
    }
    if (maxRetries < 0) {
        return fail(ErrorCode::InvalidConfiguration, "the retry count cannot be negative");
    }
    if (dwellTime.count() <= 0) {
        return fail(ErrorCode::InvalidConfiguration, "the dwell time must be positive");
    }
    if (peaks.maximumCount <= 0) {
        return fail(ErrorCode::InvalidConfiguration, "the maximum peak count must be positive");
    }
    for (const auto& limit : limits) {
        if (auto status = limit.validate(); !status) {
            return status;
        }
    }
    for (const auto& segment : sweepSegments) {
        if (auto status = segment.validate(); !status) {
            return status;
        }
    }
    return {};
}

} // namespace peakemi
