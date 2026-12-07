#include <peakemi/core/CisprBands.h>
#include <peakemi/core/CorrectionTable.h>
#include <peakemi/core/Logging.h>
#include <peakemi/core/MeasurementEngine.h>
#include <peakemi/core/MeasurementUncertainty.h>
#include <peakemi/core/SessionSerializer.h>

#include <QElapsedTimer>
#include <QMetaType>

#include <algorithm>
#include <cmath>
#include <utility>

namespace peakemi {
namespace {

/// How close to the reference level counts as reaching it.
constexpr double OverloadMarginDb = 0.5;

/// Stitch segment traces into one logical trace with an explicit axis, so a
/// segmented scan behaves exactly like a single wide sweep downstream.
[[nodiscard]] Trace stitch(const std::vector<Trace>& segments)
{
    Trace stitched;
    if (segments.empty()) {
        return stitched;
    }
    stitched = segments.front();
    stitched.axis.explicitPoints.clear();
    stitched.amplitudes.clear();

    for (const auto& segment : segments) {
        for (int i = 0; i < segment.size(); ++i) {
            const Hertz frequency = segment.axis.frequencyAt(i);
            // Segments share their edge frequency; keep the higher reading.
            if (!stitched.axis.explicitPoints.empty() &&
                stitched.axis.explicitPoints.back() == frequency)
            {
                stitched.amplitudes.back() = std::max(
                    stitched.amplitudes.back(), segment.amplitudes[static_cast<std::size_t>(i)]);
                continue;
            }
            stitched.axis.explicitPoints.push_back(frequency);
            stitched.amplitudes.push_back(segment.amplitudes[static_cast<std::size_t>(i)]);
        }
    }
    stitched.axis.start = stitched.axis.explicitPoints.front();
    stitched.axis.stop = stitched.axis.explicitPoints.back();
    stitched.axis.points = static_cast<int>(stitched.axis.explicitPoints.size());
    stitched.params.span = FrequencyRange{stitched.axis.start, stitched.axis.stop};
    return stitched;
}

[[nodiscard]] QString describe(const Error& error)
{
    return QString::fromStdString(error.message());
}

} // namespace

void registerMetaTypes()
{
    qRegisterMetaType<TracePtr>("peakemi::TracePtr");
    qRegisterMetaType<MeasurementPoint>("peakemi::MeasurementPoint");
    qRegisterMetaType<Session>("peakemi::Session");
    qRegisterMetaType<Error>("peakemi::Error");
    qRegisterMetaType<std::vector<PeakCandidate>>("std::vector<peakemi::PeakCandidate>");
    qRegisterMetaType<MeasurementEngine::Phase>("peakemi::MeasurementEngine::Phase");
    qRegisterMetaType<SweepParams>("peakemi::SweepParams");
}

MeasurementEngine::MeasurementEngine(QObject* parent) : QObject{parent} {}

MeasurementEngine::~MeasurementEngine()
{
    requestAbort();
}

void MeasurementEngine::setDriver(DriverPtr driver)
{
    m_driver = std::move(driver);
}

void MeasurementEngine::setCommandSender(CommandSender sender)
{
    m_commandSender = std::move(sender);
}

Status MeasurementEngine::enterSegment(int index)
{
    if (index == m_activeSegment) {
        return {};
    }
    const auto& segments = m_config.sweepSegments;
    const auto valid = [&segments](int i) {
        return i >= 0 && static_cast<std::size_t>(i) < segments.size();
    };
    if (valid(m_activeSegment)) {
        const auto& after = segments[static_cast<std::size_t>(m_activeSegment)].commandAfter;
        m_activeSegment = -1;
        if (auto status = sendCommands({after}, "band end"); !status) {
            return status;
        }
    }
    m_activeSegment = index;
    if (valid(index)) {
        if (auto status =
                sendCommands({segments[static_cast<std::size_t>(index)].commandBefore}, "band");
            !status)
        {
            return status;
        }
    }
    return {};
}

Status MeasurementEngine::sendCommands(const std::vector<std::string>& commands,
                                       std::string_view phase)
{
    if (std::ranges::all_of(commands, [](const std::string& command) { return command.empty(); })) {
        return {};
    }
    if (!m_commandSender) {
        return fail(ErrorCode::NotConnected,
                    "the run carries " + std::string{phase} +
                        " commands but nothing can send them");
    }

    for (const auto& command : commands) {
        if (command.empty()) {
            continue;
        }
        emitLog(tr("%1 command: %2")
                    .arg(QString::fromUtf8(phase.data(), static_cast<qsizetype>(phase.size())),
                         QString::fromStdString(command)));
        if (auto status = m_commandSender(command); !status) {
            return status;
        }
    }
    return {};
}

void MeasurementEngine::setConfiguration(RunConfiguration config)
{
    m_config = std::move(config);
    m_evaluator = LimitEvaluator{m_config.limits, m_config.marginalThresholdDb};
    setPhase(Phase::Configured);
}

void MeasurementEngine::setSessionMeta(SessionMeta meta)
{
    m_meta = std::move(meta);
}

bool MeasurementEngine::isRunning() const
{
    return m_running.load();
}

void MeasurementEngine::requestPause()
{
    if (!m_running.load()) {
        return;
    }
    m_pauseRequested.store(true);
}

void MeasurementEngine::requestResume()
{
    {
        const std::lock_guard<std::mutex> lock{m_pauseMutex};
        m_pauseRequested.store(false);
    }
    m_pauseCondition.notify_all();
}

void MeasurementEngine::requestLiveSpan(FrequencyRange span)
{
    const std::lock_guard<std::mutex> lock{m_liveSpanMutex};
    m_pendingLiveSpan = span;
    m_liveSpanPending.store(true);
}

void MeasurementEngine::requestLiveSettings(const RunConfiguration& config)
{
    const std::lock_guard<std::mutex> lock{m_liveSpanMutex};
    m_pendingLiveSettings = config;
    m_liveSpanPending.store(true);
}

std::optional<FrequencyRange> MeasurementEngine::takeLiveSpan()
{
    const std::lock_guard<std::mutex> lock{m_liveSpanMutex};
    m_liveSpanPending.store(false);
    return std::exchange(m_pendingLiveSpan, std::nullopt);
}

void MeasurementEngine::requestAbort()
{
    m_abortRequested.store(true);
    m_cancel.cancel();
    if (m_driver) {
        m_driver->abort();
    }
    {
        const std::lock_guard<std::mutex> lock{m_pauseMutex};
        m_pauseRequested.store(false);
    }
    m_pauseCondition.notify_all();
}

void MeasurementEngine::setPhase(Phase phase)
{
    const Phase previous = m_phase.exchange(phase);
    if (previous != phase) {
        emit phaseChanged(phase);
    }
}

void MeasurementEngine::emitLog(const QString& message)
{
    qCInfo(lcEngine).noquote() << message;
    emit logMessage(message);
}

bool MeasurementEngine::shouldStop() const
{
    return m_abortRequested.load();
}

bool MeasurementEngine::waitWhilePaused()
{
    if (!m_pauseRequested.load() || m_abortRequested.load()) {
        return !m_abortRequested.load();
    }

    const Phase resumePhase = m_phase.load();
    setPhase(Phase::Paused);
    emitLog(tr("Run paused."));
    {
        std::unique_lock<std::mutex> lock{m_pauseMutex};
        m_pauseCondition.wait(
            lock, [this] { return !m_pauseRequested.load() || m_abortRequested.load(); });
    }
    if (m_abortRequested.load()) {
        return false;
    }
    setPhase(resumePhase);
    emitLog(tr("Run resumed."));
    return true;
}

Result<Trace> MeasurementEngine::acquireSegment(const SweepParams& requested)
{
    const SweepParams params = m_capabilities.coerce(requested);
    if (auto status = m_capabilities.validate(params); !status) {
        return std::unexpected(status.error());
    }

    Error lastError{ErrorCode::None, {}};
    for (int attempt = 0; attempt <= m_config.maxRetries; ++attempt) {
        if (shouldStop()) {
            return fail(ErrorCode::Cancelled, "run aborted");
        }
        if (attempt > 0) {
            emitLog(tr("Retrying sweep (attempt %1 of %2): %3")
                        .arg(attempt + 1)
                        .arg(m_config.maxRetries + 1)
                        .arg(describe(lastError)));
        }

        auto configured = m_driver->configureSweep(params);
        if (!configured) {
            lastError = configured.error();
            continue;
        }
        // Once per choice of settings: what the analyzer made of them.
        if (m_readBackPending.exchange(false)) {
            if (auto applied = m_driver->readBackSettings()) {
                emit settingsReadBack(params, *applied);
            }
        }
        auto armed = m_driver->armAndTrigger(m_cancel);
        if (!armed) {
            lastError = armed.error();
            if (lastError.code == ErrorCode::Cancelled) {
                return std::unexpected(lastError);
            }
            continue;
        }
        auto trace = m_driver->fetchTrace(m_cancel);
        if (trace) {
            // At the reference level the reading may be clipped, and a
            // signal that strong may be more than the input should take.
            const auto top = std::max_element(trace->amplitudes.begin(), trace->amplitudes.end());
            if (top != trace->amplitudes.end() &&
                *top >= params.refLevel.value() - OverloadMarginDb)
            {
                const auto index = static_cast<int>(top - trace->amplitudes.begin());
                const auto unit = amplitudeUnitKey(trace->unit);
                const auto message =
                    tr("The signal reached the reference level (%1 %2) at %3 MHz: readings "
                       "there may be clipped. Raise the reference level or the attenuation, "
                       "or add an external attenuator.")
                        .arg(params.refLevel.value(), 0, 'f', 1)
                        .arg(QString::fromUtf8(unit.data(), static_cast<qsizetype>(unit.size())))
                        .arg(toMegahertz(trace->axis.frequencyAt(index)), 0, 'f', 3);
                if (!m_overloadReported) {
                    m_overloadReported = true;
                    emitLog(message);
                    emit overloadDetected(message);
                }
                if (m_config.stopOnOverload) {
                    return fail(ErrorCode::InstrumentError, message.toStdString());
                }
            }
            return trace;
        }
        lastError = trace.error();
        if (lastError.code == ErrorCode::Cancelled) {
            return std::unexpected(lastError);
        }
    }
    return std::unexpected(lastError);
}

Result<Trace> MeasurementEngine::runPhase1(bool announce)
{
    setPhase(Phase::Phase1Sweep);

    // Live sweeps the quick look when asked for one; a scan never does.
    const auto segments = m_config.live ? m_config.livePlan() : m_config.phase1Plan();
    if (announce) {
        emitLog(tr("Phase 1: scanning %1 MHz to %2 MHz in %3 segment(s).")
                    .arg(toMegahertz(m_config.span.start), 0, 'f', 3)
                    .arg(toMegahertz(m_config.span.stop), 0, 'f', 3)
                    .arg(segments.size()));
    }

    std::vector<Trace> acquired;
    acquired.reserve(segments.size());
    for (std::size_t i = 0; i < segments.size(); ++i) {
        if (!waitWhilePaused()) {
            return fail(ErrorCode::Cancelled, "run aborted");
        }
        // Live, zoomed: the rest of this sweep is of a span no longer wanted.
        if (m_config.live && m_liveSpanPending.load()) {
            return fail(ErrorCode::Cancelled, "the live span changed");
        }
        if (auto status = enterSegment(segments[i].segment); !status) {
            return std::unexpected(status.error());
        }
        auto trace = acquireSegment(segments[i].params);
        if (!trace) {
            return trace;
        }
        acquired.push_back(std::move(*trace));
        emit progress(static_cast<int>(i + 1), static_cast<int>(segments.size()), -1);
        if (m_config.live && i + 1 < segments.size()) {
            Trace partial = applyCorrections(stitch(acquired), m_config.corrections);
            partial.label = tr("Live").toStdString();
            emit liveSweepProgress(makeTracePtr(std::move(partial)));
        }
    }

    Trace stitched = stitch(acquired);
    stitched.label = tr("Phase 1 peak scan").toStdString();
    return stitched;
}

Result<MeasurementPoint>
MeasurementEngine::verifyPeak(const PeakCandidate& candidate, int pass, Detector detector)
{
    // Its band's relays switched, as when the band was scanned.
    if (auto status = enterSegment(m_config.segmentIndexAt(candidate.frequency)); !status) {
        return std::unexpected(status.error());
    }
    const SweepParams params = m_config.phase2SweepParams(candidate.frequency, detector);
    auto trace = acquireSegment(params);
    if (!trace) {
        return std::unexpected(trace.error());
    }

    const double rawAmplitude = trace->maximumAmplitude();
    const auto applied = correctionsAt(candidate.frequency, m_config.corrections);
    const double correction = totalCorrectionAt(candidate.frequency, m_config.corrections);
    const double corrected = rawAmplitude + correction;
    // Judged against the limits for the detector it was measured with.
    const SweepParams measured = m_capabilities.coerce(params);
    // With the lab's uncertainty, where it exceeds the standard's.
    double allowance = 0.0;
    const auto margin = judgeWithUncertainty(m_evaluator,
                                             candidate.frequency,
                                             corrected,
                                             measured.detector,
                                             m_config.labUncertaintyDb,
                                             &allowance);

    MeasurementPoint point;
    point.frequency = candidate.frequency;
    point.rawAmplitude = rawAmplitude;
    point.correctedAmplitude = corrected;
    point.limitValue = margin.limit;
    point.marginDb = margin.marginDb;
    point.rawUnit = trace->unit;
    point.unit = resultingUnit(trace->unit, m_config.corrections);
    // Record what was measured, not what was asked for. acquireSegment() coerces
    // the request to what the instrument can do before sending it, so on one
    // lacking a quasi-peak detector or a CISPR bandwidth the two differ -- and a
    // point labelled with a detector the instrument never used would be wrong
    // about the one thing the report exists to record. The bandwidth was already
    // taken from here; the detector and video bandwidth were not.
    point.detector = measured.detector;
    point.rbw = measured.rbw;
    point.vbw = measured.vbw;
    point.dwell = m_config.dwellTime;
    point.corrections = applied;
    point.limitName =
        margin.limitIndex >= 0
            ? m_evaluator.limitLines()[static_cast<std::size_t>(margin.limitIndex)].name
            : std::string{};
    point.verdict = margin.verdict;
    point.measuredAt = std::chrono::system_clock::now();
    point.pass = pass;
    point.position = m_meta.position;
    point.uncertaintyAllowanceDb = allowance;

    auto identity = m_driver->identify();
    if (identity) {
        point.instrument = *identity;
    }
    return point;
}

void MeasurementEngine::autosave(const Session& session)
{
    if (!m_config.autosave || m_config.autosavePath.empty()) {
        return;
    }
    const auto path = QString::fromStdString(m_config.autosavePath);
    if (auto status = SessionSerializer::save(session, path); !status) {
        emitLog(tr("Autosave to %1 failed: %2").arg(path, describe(status.error())));
    }
}

void MeasurementEngine::start()
{
    if (m_running.exchange(true)) {
        return; // already running
    }
    m_abortRequested.store(false);
    // The settings of a scan are read back from its first segment; a run of
    // chosen peaks only has no scan to read them from.
    m_readBackPending.store(m_config.verifyOnly.empty());
    {
        const std::lock_guard<std::mutex> lock{m_liveSpanMutex};
        m_pendingLiveSettings.reset();
    }
    // A span asked for after the last live run ended is not this run's.
    [[maybe_unused]] const auto stale = takeLiveSpan();
    m_pauseRequested.store(false);
    m_activeSegment = -1;
    m_overloadReported = false;
    m_cancel.reset();

    const auto finish = [this](Phase phase) {
        setPhase(phase);
        m_running.store(false);
        emit runEnded();
    };

    if (!m_driver) {
        emit runFailed(Error{ErrorCode::NotConnected, "no instrument driver is connected"});
        finish(Phase::Failed);
        return;
    }
    if (auto status = m_config.validate(); !status) {
        emit runFailed(status.error());
        finish(Phase::Failed);
        return;
    }

    m_capabilities = m_driver->capabilities();
    m_driver->setTimeout(m_config.operationTimeout);
    m_evaluator = LimitEvaluator{m_config.limits, m_config.marginalThresholdDb};

    Session session = Session::createNew(m_meta.applicationVersion);
    // A run id supplied by the caller wins: the UI derives the autosave path
    // from it, and every export has to name the same run (FR-DAT-6).
    const std::string runId = m_meta.runId.empty() ? session.meta.runId : m_meta.runId;
    session.meta = m_meta;
    session.meta.runId = runId;
    session.meta.createdAt = std::chrono::system_clock::now();
    session.config = m_config;

    QElapsedTimer timer;
    timer.start();

    // Whatever happens from here on, the stop commands run: a LISN left
    // switched to the wrong line after a failed run is worse than the failure.
    const auto runStopCommands = [this] {
        // The last band left first, so its relays are released before the
        // run's own end commands.
        if (auto status = enterSegment(-1); !status) {
            emitLog(tr("A band's end command failed: %1").arg(describe(status.error())));
        }
        if (auto status = sendCommands(m_config.stopCommands, "stop"); !status) {
            emitLog(tr("Stop command failed: %1").arg(describe(status.error())));
        }
    };

    if (auto status = sendCommands(m_config.startCommands, "start"); !status) {
        emitLog(tr("Start command failed: %1").arg(describe(status.error())));
        runStopCommands();
        emit runFailed(status.error());
        emit runFinished(session);
        finish(Phase::Failed);
        return;
    }

    // Live: the span swept until stopped, each sweep shown and none kept
    // beyond the last; no peaks, no Phase 2.
    if (m_config.live) {
        emitLog(tr("Live: sweeping %1 MHz to %2 MHz until stopped.")
                    .arg(toMegahertz(m_config.span.start), 0, 'f', 3)
                    .arg(toMegahertz(m_config.span.stop), 0, 'f', 3));
        if (m_config.livePreview) {
            const auto plan = m_config.livePlan();
            emitLog(tr("Live: fast preview, %n sweep(s) at %1 kHz resolution bandwidth and the "
                       "peak detector. A scan measures with the full settings.",
                       nullptr,
                       static_cast<int>(plan.size()))
                        .arg(plan.empty()
                                 ? 0.0
                                 : static_cast<double>(plan.front().params.rbw.value()) / 1000.0,
                             0,
                             'f',
                             0));
        }
        int sweeps = 0;
        while (waitWhilePaused()) {
            std::optional<RunConfiguration> settings;
            {
                const std::lock_guard<std::mutex> lock{m_liveSpanMutex};
                settings = std::exchange(m_pendingLiveSettings, std::nullopt);
            }
            if (settings) {
                // New settings, a new look: an overload still there with them
                // is said again.
                m_overloadReported = false;
                m_config.span = settings->span;
                m_config.phase1Points = settings->phase1Points;
                m_config.phase1Detector = settings->phase1Detector;
                m_config.phase1Rbw = settings->phase1Rbw;
                m_config.phase1Vbw = settings->phase1Vbw;
                m_config.phase1SweepTime = settings->phase1SweepTime;
                m_config.refLevel = settings->refLevel;
                m_config.attenuation = settings->attenuation;
                m_config.automaticAttenuation = settings->automaticAttenuation;
                m_config.preamp = settings->preamp;
                m_config.maximumPointsPerSweep = settings->maximumPointsPerSweep;
                m_config.livePreview = settings->livePreview;
                m_readBackPending.store(true);
                emitLog(tr("Live: new analyzer settings from this sweep on."));
            }
            if (const auto span = takeLiveSpan()) {
                m_config.span = *span;
                const auto segments = static_cast<int>(m_config.livePlan().size());
                emitLog(
                    tr("Live: now sweeping %1 MHz to %2 MHz, in %n segment(s).", nullptr, segments)
                        .arg(toMegahertz(span->start), 0, 'f', 3)
                        .arg(toMegahertz(span->stop), 0, 'f', 3));
                emit liveSpanApplied(static_cast<double>(span->start.value()),
                                     static_cast<double>(span->stop.value()),
                                     segments);
            }
            auto scan = runPhase1(sweeps == 0);
            if (!scan) {
                if (scan.error().code == ErrorCode::Cancelled) {
                    if (m_liveSpanPending.load() && !shouldStop()) {
                        continue; // the next sweep is of the new span
                    }
                    break;
                }
                runStopCommands();
                emit runFailed(scan.error());
                emit runFinished(session);
                finish(Phase::Failed);
                return;
            }
            Trace corrected = applyCorrections(*scan, m_config.corrections);
            corrected.label = tr("Live").toStdString();
            session.traces = {corrected};
            emit traceAcquired(makeTracePtr(corrected));
            ++sweeps;
        }
        runStopCommands();
        emitLog(tr("Live stopped after %n sweep(s).", nullptr, sweeps));
        emit runFinished(session);
        finish(Phase::Aborted);
        return;
    }

    // Re-measuring chosen frequencies is one pass over them and no scan.
    const bool verifyOnly = !m_config.verifyOnly.empty();
    const int passes = verifyOnly ? 1 : m_config.passes;
    for (int pass = 1; pass <= passes; ++pass) {
        if (passes > 1) {
            emitLog(tr("Pass %1 of %2.").arg(pass).arg(passes));
        }

        std::vector<PeakCandidate> candidates;
        if (verifyOnly) {
            for (const auto frequency : m_config.verifyOnly) {
                PeakCandidate candidate;
                candidate.frequency = frequency;
                candidates.push_back(candidate);
            }
            emitLog(tr("Re-measuring %1 selected peak(s) without a scan.").arg(candidates.size()));
        } else {
            auto scan = runPhase1();
            if (!scan) {
                const Error& error = scan.error();
                runStopCommands();
                if (error.code == ErrorCode::Cancelled) {
                    emit runFinished(session);
                    finish(Phase::Aborted);
                    return;
                }
                emit runFailed(error);
                emit runFinished(session);
                finish(Phase::Failed);
                return;
            }

            Trace corrected = applyCorrections(*scan, m_config.corrections);
            corrected.label = tr("Phase 1 corrected (pass %1)").arg(pass).toStdString();
            session.traces.push_back(corrected);
            emit traceAcquired(makeTracePtr(corrected));

            setPhase(Phase::PeakAnalysis);
            auto peakSettings = m_config.peaks;
            peakSettings.marginThresholdDb = m_config.peaks.marginThresholdDb;
            candidates = detectPeaks(corrected, m_evaluator, peakSettings);
            emit peaksFlagged(candidates);
            emitLog(tr("Phase 1 complete: %1 peak(s) flagged for verification.")
                        .arg(candidates.size()));
        }

        if (candidates.empty()) {
            continue;
        }

        setPhase(Phase::Phase2Dwell);
        // Every peak with every detector the limits ask for: quasi-peak and
        // average for a CISPR pair, in one run.
        const auto detectors = m_config.verificationDetectors();
        if (detectors.size() > 1 && pass == 1) {
            QStringList names;
            for (const auto detector : detectors) {
                names << QString::fromUtf8(detectorKey(detector).data(),
                                           static_cast<qsizetype>(detectorKey(detector).size()));
            }
            const auto last = names.takeLast();
            emitLog(tr("Each peak is verified with the %1 and %2 detectors.")
                        .arg(names.join(u", "), last));
        }
        const int total = static_cast<int>(candidates.size() * detectors.size());
        for (int i = 0; i < total; ++i) {
            if (!waitWhilePaused()) {
                autosave(session);
                runStopCommands();
                emit runFinished(session);
                finish(Phase::Aborted);
                return;
            }
            const auto step = static_cast<std::size_t>(i);
            const auto& candidate = candidates[step / detectors.size()];
            auto point = verifyPeak(candidate, pass, detectors[step % detectors.size()]);
            if (!point) {
                const Error& error = point.error();
                autosave(session);
                runStopCommands();
                if (error.code == ErrorCode::Cancelled) {
                    emit runFinished(session);
                    finish(Phase::Aborted);
                    return;
                }
                emit runFailed(error);
                emit runFinished(session);
                finish(Phase::Failed);
                return;
            }

            // Multi-pass keeps the worst case per frequency and detector (FR-RUN-8).
            const auto existing = std::find_if(session.results.begin(),
                                               session.results.end(),
                                               [&](const MeasurementPoint& stored) {
                                                   return stored.frequency == point->frequency &&
                                                          stored.detector == point->detector;
                                               });
            if (existing != session.results.end()) {
                if (point->correctedAmplitude > existing->correctedAmplitude) {
                    *existing = *point;
                }
            } else {
                session.results.push_back(*point);
            }

            emit pointMeasured(*point);
            const auto detectorText = detectorKey(point->detector);
            emitLog(tr("%1 MHz, %4: %2 dB margin (%3)")
                        .arg(toMegahertz(point->frequency), 0, 'f', 4)
                        .arg(point->marginDb, 0, 'f', 1)
                        .arg(QString::fromUtf8(
                                 verdictKey(point->verdict).data(),
                                 static_cast<qsizetype>(verdictKey(point->verdict).size())),
                             QString::fromUtf8(detectorText.data(),
                                               static_cast<qsizetype>(detectorText.size()))));

            const qint64 elapsed = timer.elapsed();
            const qint64 remaining = i + 1 > 0 ? (elapsed / (i + 1)) * (total - i - 1) : -1;
            emit progress(i + 1, total, remaining);

            // Every Phase 2 point is a crash-safe checkpoint (FR-APP-4).
            autosave(session);
        }
    }

    session.meta.modifiedAt = std::chrono::system_clock::now();
    autosave(session);
    runStopCommands();
    emitLog(tr("Run finished: %1 verified point(s) in %2 s.")
                .arg(session.results.size())
                .arg(static_cast<double>(timer.elapsed()) / 1000.0, 0, 'f', 1));
    emit runFinished(session);
    finish(Phase::Finished);
}

} // namespace peakemi
