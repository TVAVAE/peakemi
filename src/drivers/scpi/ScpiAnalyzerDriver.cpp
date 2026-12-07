#include <peakemi/core/Logging.h>
#include <peakemi/drivers/InstrumentProfiles.h>
#include <peakemi/drivers/ScpiAnalyzerDriver.h>
#include <peakemi/hal/Scpi.h>
#include <peakemi/hal/Vxi11Transport.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace peakemi::drivers {
namespace {

[[nodiscard]] std::string seconds(std::chrono::milliseconds duration)
{
    return std::to_string(static_cast<double>(duration.count()) / 1000.0);
}

} // namespace

ScpiAnalyzerDriver::ScpiAnalyzerDriver(DriverInfo info,
                                       Capabilities capabilities,
                                       ScpiDialect dialect)
    : m_dialect{std::move(dialect)}
    , m_info{std::move(info)}
    , m_capabilities{std::move(capabilities)}
{}

ScpiAnalyzerDriver::~ScpiAnalyzerDriver()
{
    ScpiAnalyzerDriver::abort();
    ScpiAnalyzerDriver::close();
}

Status ScpiAnalyzerDriver::open(TransportPtr transport)
{
    if (!transport) {
        return fail(ErrorCode::InvalidConfiguration, "no transport supplied");
    }
    m_transport = std::move(transport);
    if (!m_transport->isOpen()) {
        if (auto status = m_transport->open(); !status) {
            return status;
        }
    }
    m_abortRequested.store(false);
    m_abortToken.reset();

    // A session cut off half-way can leave the analyzer's remote interface
    // waiting for the rest of a command: it takes the connection and answers
    // nothing. A device clear empties its buffers before anything is sent.
    m_transport->clear();
    if (auto status = send(m_dialect.clearStatus); !status) {
        return status;
    }
    if (auto status = checkItAnswers(); !status) {
        return status;
    }
    return prepareForRemote();
}

Status ScpiAnalyzerDriver::preset()
{
    if (!m_transport || !m_transport->isOpen()) {
        return fail(ErrorCode::NotConnected, "no analyzer is connected");
    }
    if (auto status = send("*RST"); !status) {
        return status;
    }
    // A reset takes the analyzer a few seconds; *OPC? answers when it is done.
    constexpr std::chrono::milliseconds PresetTimeout{20000};
    if (auto done = m_transport->query("*OPC?", std::max(m_timeout, PresetTimeout), m_abortToken);
        !done)
    {
        return std::unexpected(done.error());
    }
    if (auto status = send(m_dialect.clearStatus); !status) {
        return status;
    }
    qCInfo(lcScpi) << "analyzer reset to its defaults";
    return prepareForRemote();
}

Status ScpiAnalyzerDriver::prepareForRemote()
{
    // Whatever was left on the front panel: one sweep per sweep, each one
    // written over the last.
    if (!m_dialect.sweepCount.empty()) {
        if (auto status = sendValue(m_dialect.sweepCount, "1"); !status) {
            return status;
        }
    }
    if (!m_dialect.traceMode.empty()) {
        if (auto status = sendValue(m_dialect.traceMode, m_dialect.traceModeWrite); !status) {
            return status;
        }
    }
    if (!m_dialect.traceMath.empty()) {
        if (auto status = sendValue(m_dialect.traceMath, "OFF"); !status) {
            return status;
        }
    }
    return sendValue(m_dialect.continuousSweep, "OFF");
}

Status ScpiAnalyzerDriver::checkItAnswers()
{
    constexpr std::chrono::milliseconds AnswerTimeout{3000};
    const auto answers = [this, AnswerTimeout] {
        return m_transport->query("*IDN?", std::min(m_timeout, AnswerTimeout), m_abortToken)
            .has_value();
    };
    if (answers()) {
        return {};
    }
    // Clearing a busy analyzer means aborting what it is stuck on, which
    // can take longer than an answer.
    constexpr std::chrono::milliseconds ClearTimeout{10000};
    const auto descriptor = m_transport->descriptor();
    const auto name = QString::fromStdString(descriptor.displayName());
    bool cleared = false;
    if (descriptor.kind == TransportKind::Tcp) {
        // A raw socket has no device clear, but the same instrument's VXI-11
        // channel has, and it frees the remote interface for both.
        qCInfo(lcScpi) << "no answer from" << name << "- trying a VXI-11 device clear";
        cleared = hal::Vxi11Transport::clearDevice(descriptor.address, ClearTimeout);
        if (cleared) {
            m_transport->close();
            if (auto status = m_transport->open(); !status) {
                return status;
            }
        }
    } else if (descriptor.kind == TransportKind::Vxi11) {
        // The link has a device clear of its own.
        qCInfo(lcScpi) << "no answer from" << name << "- sending a device clear";
        m_transport->clear();
        cleared = true;
    }
    if (cleared) {
        // The first answer after a clear can still be lost to what was
        // cleared; a second try is cheap next to a power cycle.
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (answers()) {
                qCInfo(lcScpi) << "the device clear freed" << name;
                return {};
            }
        }
        qCInfo(lcScpi) << name << "still does not answer after a device clear";
    }
    return fail(ErrorCode::Timeout,
                descriptor.displayName() +
                    " takes the connection but does not answer. Its remote interface may be "
                    "stuck: press LOCAL on the analyzer, or switch it off and on, and connect "
                    "again.");
}

bool ScpiAnalyzerDriver::isOpen() const
{
    return m_transport && m_transport->isOpen();
}

void ScpiAnalyzerDriver::close()
{
    if (m_transport) {
        // Leave the instrument sweeping on its own rather than frozen in a
        // single-sweep state the user cannot see (FR-RUN-5, NFR-UX-2). A
        // failure here is worth a log line but must not stop the disconnect:
        // the transport is going away either way.
        if (auto status = sendValue(m_dialect.continuousSweep, "ON"); !status) {
            qCDebug(lcDriver) << "could not restore continuous sweep:"
                              << QString::fromStdString(status.error().message());
        }
        m_transport->close();
        m_transport.reset();
    }
}

Status ScpiAnalyzerDriver::send(const std::string& command)
{
    if (!isOpen()) {
        return fail(ErrorCode::NotConnected, m_info.name);
    }
    clearAfterAbort();
    return m_transport->write(command);
}

Status ScpiAnalyzerDriver::sendValue(const std::string& command, const std::string& value)
{
    return send(command + ' ' + value);
}

Result<std::string> ScpiAnalyzerDriver::query(const std::string& command, const CancelToken& cancel)
{
    if (!isOpen()) {
        return fail(ErrorCode::NotConnected, m_info.name);
    }
    clearAfterAbort();
    return m_transport->query(command, m_timeout, cancel);
}

Result<std::vector<std::byte>> ScpiAnalyzerDriver::queryBinary(const std::string& command,
                                                               const CancelToken& cancel)
{
    if (!isOpen()) {
        return fail(ErrorCode::NotConnected, m_info.name);
    }
    clearAfterAbort();
    if (auto status = m_transport->write(command); !status) {
        return std::unexpected(status.error());
    }
    return m_transport->readBinaryBlock(m_timeout, cancel);
}

std::string ScpiAnalyzerDriver::detectorKeyword(Detector detector) const
{
    switch (detector) {
        case Detector::Peak:
            return m_dialect.peakDetector;
        case Detector::QuasiPeak:
            return m_dialect.quasiPeakDetector;
        case Detector::Average:
            return m_dialect.averageDetector;
        case Detector::Rms:
            return m_dialect.rmsDetector;
        case Detector::Sample:
            return m_dialect.sampleDetector;
    }
    return m_dialect.peakDetector;
}

Result<InstrumentId> ScpiAnalyzerDriver::identify()
{
    if (!m_identity.raw.empty()) {
        return m_identity;
    }
    auto response = query("*IDN?", m_abortToken);
    if (!response) {
        return std::unexpected(response.error());
    }
    m_identity = scpi::parseIdn(*response);
    adoptProfileFor(m_identity);
    return m_identity;
}

void ScpiAnalyzerDriver::adoptProfileFor(const InstrumentId& identity)
{
    auto profile = profileFor(identity.manufacturer, identity.model);
    if (!profile) {
        // An unknown model of a known family keeps the family defaults, which
        // are the widest of the family: better to attempt a sweep the
        // instrument may refuse than to reject one it would have accepted.
        qCInfo(lcDriver) << "no profile for" << QString::fromStdString(identity.model)
                         << "- keeping the family defaults";
        return;
    }

    m_capabilities = profile->capabilities;
    m_dialect = profile->dialect;
    m_info.name = profile->name;
    m_profileAdopted = true;
    qCInfo(lcDriver) << "profile adopted:" << QString::fromStdString(profile->name)
                     << "- range up to" << toMegahertz(profile->capabilities.range.stop) << "MHz,"
                     << profile->capabilities.maximumPoints << "points";
}

std::string ScpiAnalyzerDriver::referenceLevelText(Decibel level) const
{
    // dBuV into 50 ohms less 107 is dBm.
    constexpr double DbuvToDbm = 107.0;
    if (m_dialect.referenceLevelInDbm && m_capabilities.nativeUnit == AmplitudeUnit::dBuV) {
        return scpi::formatDecibel(Decibel{level.value() - DbuvToDbm}) + "DBM";
    }
    return scpi::formatDecibel(level);
}

Status ScpiAnalyzerDriver::configureSweep(const SweepParams& requested)
{
    if (!isOpen()) {
        return fail(ErrorCode::NotConnected, m_info.name);
    }
    if (auto status = m_capabilities.validate(requested); !status) {
        return status;
    }
    m_params = requested;

    const std::vector<std::pair<std::string, std::string>> steps{
        {m_dialect.startFrequency, scpi::formatHertz(requested.span.start)},
        {m_dialect.stopFrequency, scpi::formatHertz(requested.span.stop)},
        {m_dialect.sweepPoints, std::to_string(requested.points)},
        {m_dialect.detector, detectorKeyword(requested.detector)},
        // The unit goes first: instruments that take the reference level in
        // whatever unit is currently selected -- the UNI-T UTS3000T is one --
        // would otherwise read the dBuV number as dBm and clamp it to the top
        // of the scale, which is a wrong reference level and not an error.
        {m_dialect.amplitudeUnit,
         m_capabilities.nativeUnit == AmplitudeUnit::dBm ? m_dialect.dBmKeyword
                                                         : m_dialect.dBuVKeyword},
        {m_dialect.referenceLevel, referenceLevelText(requested.refLevel)},
        {m_dialect.preamp, requested.preamp ? "ON" : "OFF"},
    };
    for (const auto& [command, value] : steps) {
        // An empty command means this model has no such setting -- the Siglent
        // point count, for instance, is fixed and refuses to be written.
        if (command.empty()) {
            continue;
        }
        if (auto status = sendValue(command, value); !status) {
            return status;
        }
    }

    if (requested.rbw > Hertz{0}) {
        if (auto status =
                sendValue(m_dialect.resolutionBandwidth, scpi::formatHertz(requested.rbw));
            !status)
        {
            return status;
        }
    }
    if (requested.vbw > Hertz{0}) {
        if (auto status = sendValue(m_dialect.videoBandwidth, scpi::formatHertz(requested.vbw));
            !status)
        {
            return status;
        }
    } else if (!m_dialect.videoBandwidthAuto.empty() && requested.detector != Detector::QuasiPeak) {
        // With quasi-peak the analyzer has no video bandwidth to set.
        if (auto status = sendValue(m_dialect.videoBandwidthAuto, "ON"); !status) {
            return status;
        }
    }
    if (requested.automaticAttenuation) {
        if (auto status = sendValue(m_dialect.attenuationAuto, "ON"); !status) {
            return status;
        }
    } else {
        if (auto status = sendValue(m_dialect.attenuationAuto, "OFF"); !status) {
            return status;
        }
        if (auto status =
                sendValue(m_dialect.attenuation, scpi::formatDecibel(requested.attenuation));
            !status)
        {
            return status;
        }
    }
    if (requested.sweepTime.count() > 0) {
        if (auto status = sendValue(m_dialect.sweepTime, seconds(requested.sweepTime)); !status) {
            return status;
        }
    } else if (!m_dialect.sweepTimeAuto.empty()) {
        // A sweep time fixed on the front panel can be shorter than the filters
        // need, which the instrument flags as uncalibrated.
        if (auto status = sendValue(m_dialect.sweepTimeAuto, "ON"); !status) {
            return status;
        }
    }

    // How long the sweep will take, to wait long enough for it: what was set,
    // or what the analyzer chose. Not knowing it is no reason to fail.
    m_expectedSweep = requested.sweepTime;
    if (m_expectedSweep.count() <= 0 && !m_dialect.sweepTimeAuto.empty()) {
        if (auto answer = query(m_dialect.sweepTime + '?', m_abortToken)) {
            if (const auto values = scpi::parseAsciiTrace(*answer);
                values && !values->empty() && values->front() > 0.0)
            {
                m_expectedSweep = std::chrono::milliseconds{
                    static_cast<std::int64_t>(std::ceil(values->front() * 1000.0))};
            }
        }
    }
    return {};
}

Result<std::chrono::milliseconds> ScpiAnalyzerDriver::sweepTimeFor(const SweepParams& params)
{
    if (!isOpen()) {
        return fail(ErrorCode::NotConnected, m_info.name);
    }
    if (m_dialect.sweepTime.empty()) {
        return fail(ErrorCode::NotImplemented, m_info.name + " has no sweep time query");
    }
    // The model's own settings first: an override of configureSweep sets the
    // filter type, which changes the sweep time.
    if (auto status = configureSweep(params); !status) {
        return std::unexpected(status.error());
    }
    auto answer = query(m_dialect.sweepTime + '?', m_abortToken);
    if (!answer) {
        return std::unexpected(answer.error());
    }
    const auto values = scpi::parseAsciiTrace(*answer);
    if (!values || values->empty() || !(values->front() > 0.0)) {
        return fail(ErrorCode::ProtocolViolation, "sweep time '" + *answer + "'");
    }
    return std::chrono::milliseconds{
        static_cast<std::int64_t>(std::ceil(values->front() * 1000.0))};
}

Result<SweepParams> ScpiAnalyzerDriver::readBackSettings()
{
    if (!isOpen()) {
        return fail(ErrorCode::NotConnected, m_info.name);
    }
    const auto number = [this](const std::string& command) -> std::optional<double> {
        if (command.empty()) {
            return std::nullopt;
        }
        auto answer = query(command + '?', m_abortToken);
        if (!answer) {
            return std::nullopt;
        }
        const auto values = scpi::parseAsciiTrace(*answer);
        if (!values || values->empty()) {
            return std::nullopt;
        }
        return values->front();
    };
    // What was asked for, where the analyzer cannot be asked back.
    SweepParams applied = m_params;
    if (const auto rbw = number(m_dialect.resolutionBandwidth)) {
        applied.rbw = Hertz{std::llround(*rbw)};
    }
    if (const auto vbw = number(m_dialect.videoBandwidth)) {
        applied.vbw = Hertz{std::llround(*vbw)};
    }
    if (const auto level = number(m_dialect.referenceLevel)) {
        applied.refLevel = Decibel{*level};
    }
    if (const auto attenuation = number(m_dialect.attenuation)) {
        applied.attenuation = Decibel{*attenuation};
    }
    if (const auto automatic = number(m_dialect.attenuationAuto)) {
        applied.automaticAttenuation = *automatic != 0.0;
    }
    if (const auto seconds = number(m_dialect.sweepTime)) {
        applied.sweepTime =
            std::chrono::milliseconds{static_cast<std::int64_t>(std::ceil(*seconds * 1000.0))};
    }
    if (const auto points = number(m_dialect.sweepPoints)) {
        applied.points = static_cast<int>(std::lround(*points));
    }
    return applied;
}

Status ScpiAnalyzerDriver::armAndTrigger(const CancelToken& cancel)
{
    if (!isOpen()) {
        return fail(ErrorCode::NotConnected, m_info.name);
    }
    m_abortRequested.store(false);
    if (auto status = send(m_dialect.singleSweep); !status) {
        return status;
    }

    // *OPC? blocks until the sweep is done; the transport slices the wait so the
    // token still takes effect (FR-HAL-5).
    // Generously: an R&S FSL that said 4.5 s took 19 s with a narrow video
    // bandwidth, and a sweep given up on goes on in the analyzer regardless.
    constexpr int SweepTimeAllowance = 5;
    const auto sweepTimeout = m_expectedSweep * SweepTimeAllowance + m_timeout;
    auto response = m_transport->query(m_dialect.operationComplete, sweepTimeout, cancel);
    if (!response) {
        // A late reply must not become the next query's answer on a retry.
        m_clearPending.store(true);
        return std::unexpected(response.error());
    }
    const auto complete = scpi::parseAsciiTrace(*response);
    if (!complete || complete->size() != 1 || complete->front() != 1.0) {
        m_clearPending.store(true);
        auto preview = scpi::trim(*response).substr(0, 160);
        std::transform(preview.begin(), preview.end(), preview.begin(), [](char character) {
            return character >= ' ' && character <= '~' ? character : '?';
        });
        return fail(ErrorCode::ProtocolViolation,
                    "expected sweep-complete reply 1; received " +
                        std::to_string(response->size()) + " bytes: '" + preview + "'");
    }
    if (m_abortRequested.load()) {
        return fail(ErrorCode::Cancelled, "sweep aborted");
    }
    return {};
}

Result<Trace> ScpiAnalyzerDriver::fetchTrace(const CancelToken& cancel)
{
    if (!isOpen()) {
        return fail(ErrorCode::NotConnected, m_info.name);
    }
    if (auto status = sendValue(m_dialect.traceFormat, m_dialect.traceFormatAscii); !status) {
        return std::unexpected(status.error());
    }
    auto response = query(m_dialect.traceQuery, cancel);
    if (!response) {
        m_clearPending.store(true);
        return std::unexpected(response.error());
    }
    auto values = scpi::parseAsciiTrace(*response);
    if (!values) {
        m_clearPending.store(true);
        return std::unexpected(values.error());
    }
    if (m_params.points > 1 && values->size() < 2) {
        // A delayed *OPC? reply ("1") is a valid number, not a spectrum.
        // Stitching such replies made flat 1 dBuV spans and diagonal drops.
        m_clearPending.store(true);
        return fail(
            ErrorCode::ProtocolViolation,
            "expected a spectrum with multiple points, received " + std::to_string(values->size()) +
                " point; possible stale sweep-complete reply; retrying needs a device clear");
    }

    Trace trace;
    trace.axis = FrequencyAxis::linear(m_params.span, static_cast<int>(values->size()));
    trace.amplitudes = std::move(*values);
    trace.unit = m_capabilities.nativeUnit;
    trace.detector = m_params.detector;
    trace.params = m_params;
    trace.acquiredAt = std::chrono::system_clock::now();
    if (auto identity = identify()) {
        trace.source = *identity;
    }
    return trace;
}

void ScpiAnalyzerDriver::abort()
{
    m_abortRequested.store(true);
    m_abortToken.cancel();
    // Called from the interface thread while the worker may be in the middle
    // of a query: the transport belongs to the worker, so it is cleared there,
    // before the next command (clearAfterAbort).
    m_clearPending.store(true);
}

void ScpiAnalyzerDriver::clearAfterAbort()
{
    if (m_clearPending.exchange(false) && m_transport) {
        m_transport->clear();
        // abort() cancels this token too. A new transaction must be able to
        // consume its replies instead of leaving them queued for *OPC?.
        m_abortToken.reset();
    }
}

std::vector<InstrumentError> ScpiAnalyzerDriver::lastErrors()
{
    std::vector<InstrumentError> errors;
    if (!isOpen()) {
        return errors;
    }
    // Drain the queue; instruments report 0 ("No error") when it is empty.
    for (int i = 0; i < 16; ++i) {
        auto response = query(m_dialect.errorQuery, m_abortToken);
        if (!response) {
            break;
        }
        auto entry = scpi::parseErrorQueueEntry(*response);
        if (!entry || entry->first == 0) {
            break;
        }
        errors.push_back(InstrumentError{entry->first, entry->second});
    }
    if (!errors.empty()) {
        qCWarning(lcDriver) << QString::fromStdString(m_info.name) << "reported" << errors.size()
                            << "error(s)";
    }
    return errors;
}

void ScpiAnalyzerDriver::setTimeout(std::chrono::milliseconds timeout)
{
    m_timeout = timeout;
}

DriverPtr makeSiglentSsaDriver()
{
    const auto family = familyProfile("Siglent");
    const DriverInfo info{.id = "siglent.ssa3000x",
                          .name = family.name,
                          .vendor = "Siglent",
                          .version = "1.0",
                          .origin = "built-in",
                          .supportedTransports = {TransportKind::Tcp,
                                                  TransportKind::Vxi11,
                                                  TransportKind::UsbTmc,
                                                  TransportKind::Serial}};
    return std::make_shared<ScpiAnalyzerDriver>(info, family.capabilities, family.dialect);
}

DriverPtr makeRigolDsaDriver()
{
    const auto family = familyProfile("Rigol");
    const DriverInfo info{
        .id = "rigol.dsa800",
        .name = family.name,
        .vendor = "Rigol",
        .version = "1.0",
        .origin = "built-in",
        .supportedTransports = {TransportKind::Tcp, TransportKind::Vxi11, TransportKind::UsbTmc}};
    return std::make_shared<ScpiAnalyzerDriver>(info, family.capabilities, family.dialect);
}

DriverPtr makeUnitrendUtsDriver()
{
    const auto family = familyProfile("UNI-T");
    const DriverInfo info{
        .id = "unitrend.uts3000t",
        .name = family.name,
        .vendor = "UNI-T",
        .version = "1.0",
        .origin = "built-in",
        .supportedTransports = {TransportKind::Tcp, TransportKind::Vxi11, TransportKind::UsbTmc}};
    return std::make_shared<ScpiAnalyzerDriver>(info, family.capabilities, family.dialect);
}

} // namespace peakemi::drivers
