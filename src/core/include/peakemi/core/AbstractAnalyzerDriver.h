#pragma once

#include <peakemi/core/Capabilities.h>
#include <peakemi/core/ITransport.h>
#include <peakemi/core/InstrumentId.h>
#include <peakemi/core/Trace.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace peakemi {

/// Static description of a driver, shown in the UI and used for matching.
struct DriverInfo
{
    std::string id;   ///< stable identifier, e.g. "siglent.ssa3000x"
    std::string name; ///< human readable
    std::string vendor;
    std::string version;
    std::string origin; ///< "built-in" or a plugin path
    std::vector<TransportKind> supportedTransports;
};

/// One error reported by the instrument's error queue.
struct InstrumentError
{
    int code{0};
    std::string message;
};

/// The single port every instrument is reached through (FR-HAL-1/2).
///
/// Contract:
/// * every call returns a value, never throws across this boundary (ADR-2);
/// * long operations poll the cancellation token and honour the timeout the
///   caller configured (FR-HAL-5);
/// * a driver tolerates being destroyed at any time, including mid-sweep
///   (FR-HAL-6) — the destructor aborts and closes;
/// * no SCPI string appears outside an implementation of this interface
///   (FR-HAL-4).
class AbstractAnalyzerDriver
{
public:
    AbstractAnalyzerDriver() = default;
    virtual ~AbstractAnalyzerDriver() = default;

    AbstractAnalyzerDriver(const AbstractAnalyzerDriver&) = delete;
    AbstractAnalyzerDriver& operator=(const AbstractAnalyzerDriver&) = delete;
    AbstractAnalyzerDriver(AbstractAnalyzerDriver&&) = delete;
    AbstractAnalyzerDriver& operator=(AbstractAnalyzerDriver&&) = delete;

    [[nodiscard]] virtual DriverInfo info() const = 0;
    [[nodiscard]] virtual Capabilities capabilities() const = 0;

    [[nodiscard]] virtual Status open(TransportPtr transport) = 0;
    [[nodiscard]] virtual bool isOpen() const = 0;
    virtual void close() = 0;

    [[nodiscard]] virtual Result<InstrumentId> identify() = 0;
    [[nodiscard]] virtual Status configureSweep(const SweepParams& params) = 0;
    [[nodiscard]] virtual Status armAndTrigger(const CancelToken& cancel) = 0;
    [[nodiscard]] virtual Result<Trace> fetchTrace(const CancelToken& cancel) = 0;

    /// Stop the running acquisition. Callable from another thread.
    virtual void abort() = 0;

    [[nodiscard]] virtual std::vector<InstrumentError> lastErrors() = 0;

    /// Set the timeout for subsequent operations.
    virtual void setTimeout(std::chrono::milliseconds timeout) = 0;

    /// Switch the tracking generator on at @p levelDbm, or off. Optional: an
    /// analyzer without one says so.
    [[nodiscard]] virtual Status setTrackingGenerator(bool on, double levelDbm)
    {
        (void)on;
        (void)levelDbm;
        return fail(ErrorCode::UnsupportedSetting, "this analyzer has no tracking generator");
    }

    /// How long the analyzer would take for one sweep with @p params, as it
    /// works it out itself: for estimating a run before it starts. Optional;
    /// it may leave the analyzer set up for that sweep.
    [[nodiscard]] virtual Result<std::chrono::milliseconds> sweepTimeFor(const SweepParams& params)
    {
        (void)params;
        return fail(ErrorCode::NotImplemented, "this analyzer does not say its sweep time");
    }

    /// The settings the analyzer is at after the last configureSweep, as it
    /// reports them: what "auto" chose for the attenuation, the video
    /// bandwidth and the sweep time, and what it made of a value it does not
    /// take. Optional; the default says it cannot.
    [[nodiscard]] virtual Result<SweepParams> readBackSettings()
    {
        return fail(ErrorCode::NotImplemented, "this analyzer does not report its settings");
    }

    /// The instrument's own screen as an image file (PNG, or what the
    /// instrument writes), for the session and the report. Optional: an
    /// analyzer that cannot hand its screen over says so.
    [[nodiscard]] virtual Result<std::vector<std::byte>> captureScreen(const CancelToken& cancel)
    {
        (void)cancel;
        return fail(ErrorCode::NotImplemented, "this analyzer's screen cannot be captured");
    }

    /// Put every setting of the analyzer back to its defaults -- what a
    /// power cycle does to the measurement settings -- and set it up for
    /// remote control again, as on connect. Optional; the default says it
    /// cannot.
    [[nodiscard]] virtual Status preset()
    {
        return fail(ErrorCode::NotImplemented, "this analyzer cannot be reset from here");
    }
};

using DriverPtr = std::shared_ptr<AbstractAnalyzerDriver>;

} // namespace peakemi
