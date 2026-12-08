#pragma once

#include <peakemi/core/BenchCheck.h>
#include <peakemi/core/FixJournal.h>
#include <peakemi/core/IntermittentCatcher.h>
#include <peakemi/core/MeasurementPoint.h>
#include <peakemi/core/NearFieldMap.h>
#include <peakemi/core/RunConfiguration.h>
#include <peakemi/core/TestSetup.h>
#include <peakemi/core/Trace.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace peakemi {

/// Everything about the device under test and the people who measured it.
struct SessionMeta
{
    std::string eutName;
    std::string eutSerial;
    std::string eutOperatingMode;
    std::string testSetup;
    std::string operatorName;
    std::string company;
    std::string notes;
    /// Where the run was made from: "Horizontal", "Vertical", "Table 90°"; the
    /// verified points carry it, so a worst case of several runs says which.
    std::string position;
    std::string applicationVersion;
    std::string runId; ///< opaque identifier repeated in every export (FR-DAT-6)
    TimePoint createdAt{};
    TimePoint modifiedAt{};

    friend bool operator==(const SessionMeta&, const SessionMeta&) = default;
};

/// A note written on the graph -- "Fan on", "DC-DC 2nd harmonic" -- placed at a
/// frequency and level, kept with the session and printed in its report.
/// A line across the graph, as an analyzer's display and frequency lines:
/// at a level ("internal limit, 6 dB under") or at a frequency ("clock 48 MHz").
struct ReferenceLine
{
    enum class Kind : std::uint8_t
    {
        Level,     ///< horizontal, at `value` in the trace's unit
        Frequency, ///< vertical, at `value` in hertz
    };
    Kind kind{Kind::Level};
    double value{};
    std::string name;

    friend bool operator==(const ReferenceLine&, const ReferenceLine&) = default;
};

struct GraphLabel
{
    Hertz frequency{};
    double level{};
    std::string text;

    friend bool operator==(const GraphLabel&, const GraphLabel&) = default;
};

/// A marker put on the graph by hand, M1 to M6: where it is, what the
/// measurement read there when the session was saved, and a note.
struct GraphMarker
{
    int number{1};
    Hertz frequency{};
    double level{std::numeric_limits<double>::quiet_NaN()}; ///< NaN: nothing measured there
    std::string note;
    std::string colour; ///< "#rrggbb" as drawn; empty for the theme's marker colour
    /// The trace it reads, by name: a reference, an earlier sweep; empty for
    /// the measurement.
    std::string trace;

    friend bool operator==(const GraphMarker& a, const GraphMarker& b)
    {
        const bool sameLevel = a.level == b.level || (std::isnan(a.level) && std::isnan(b.level));
        return a.number == b.number && a.frequency == b.frequency && sameLevel &&
               a.note == b.note && a.colour == b.colour && a.trace == b.trace;
    }
};

/// A complete measurement session: configuration, traces and results (FR-DAT-1).
/// An earlier run's verified points, kept to compare this one with: before
/// a fix, say.
struct Baseline
{
    std::string name; ///< what it is called in the comparison and the report
    std::vector<MeasurementPoint> results;

    friend bool operator==(const Baseline&, const Baseline&) = default;
};

/// The instrument's own screen, as it showed it, kept with the session.
struct AnalyzerScreen
{
    std::string title;
    TimePoint takenAt{};
    std::vector<std::byte> image; ///< PNG, or what the instrument writes

    friend bool operator==(const AnalyzerScreen&, const AnalyzerScreen&) = default;
};

/// A moment of Live kept with a comment -- "cable moved to the left",
/// "with the ferrite" -- the sweep as it was, the markers on it and the graph
/// as it showed, for the report's Live observations.
struct LiveSnapshot
{
    TimePoint takenAt{};
    std::string comment;
    Trace sweep;
    std::vector<GraphMarker> markers;
    std::vector<std::byte> image; ///< the graph, PNG; empty if none was kept

    friend bool operator==(const LiveSnapshot&, const LiveSnapshot&) = default;
};

/// A trace kept beside the measurement to compare with: an earlier session, a
/// trace loaded from CSV, the max hold before a fix, the result of trace math.
/// Its name is the trace's label.
struct ReferenceTrace
{
    Trace trace;
    std::string source; ///< where it came from, as the Traces panel says
    std::string colour; ///< "#rrggbb", as drawn; empty picks one
    bool visible{true}; ///< ticked in the Traces panel

    friend bool operator==(const ReferenceTrace&, const ReferenceTrace&) = default;
};

struct Session
{
    SessionMeta meta;
    RunConfiguration config;
    std::vector<Trace> traces;
    /// The Traces panel's references, in its order: saved with the session so
    /// that everything on the graph is in the file.
    std::vector<ReferenceTrace> references;
    std::vector<MeasurementPoint> results;
    std::vector<GraphLabel> labels;
    /// The markers on the graph, by number.
    std::vector<GraphMarker> markers;
    /// Display and frequency lines drawn on the graph and in the report.
    std::vector<ReferenceLine> referenceLines;
    /// A scan with the equipment switched off, to tell its emissions from
    /// the ambient.
    std::optional<Trace> ambient;
    /// A scan of the bench's own noise floor, to show it sees what it judges.
    std::optional<Trace> noiseFloor;
    /// The run this one is compared with.
    std::optional<Baseline> before;
    std::vector<AnalyzerScreen> screens;
    /// What the run warned of -- a sweep at the reference level, say -- kept
    /// with the measurement it bears on.
    std::vector<std::string> warnings;
    /// The bench check made before the measurement, if one was.
    std::optional<BenchCheckResult> benchCheck;
    /// A near-field scan of the board, if one was made.
    std::optional<NearFieldMap> nearField;
    /// The fixes tried on the equipment, in the order they were logged.
    std::vector<FixAttempt> fixes;
    /// Live sweeps that caught an emission coming and going, oldest first.
    std::vector<Catch> catches;
    /// Moments of Live kept with a comment, oldest first.
    std::vector<LiveSnapshot> snapshots;
    /// The bench it was measured on, as it was when chosen: a copy, so the
    /// session documents the set-up even after the library's entry changes.
    std::optional<TestSetup> setup;

    [[nodiscard]] bool isEmpty() const
    {
        return traces.empty() && results.empty() && snapshots.empty();
    }

    /// Worst (smallest) margin over all Phase 2 results.
    [[nodiscard]] std::optional<MeasurementPoint> worstResult() const;

    /// Overall verdict: Fail if any point fails, Marginal if any is marginal.
    [[nodiscard]] Verdict overallVerdict() const;

    /// Fresh session with a generated run id and the current timestamps.
    [[nodiscard]] static Session createNew(std::string applicationVersion);

    friend bool operator==(const Session&, const Session&) = default;
};

} // namespace peakemi
