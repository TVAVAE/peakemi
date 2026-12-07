#pragma once

#include <peakemi/core/AbstractAnalyzerDriver.h>
#include <peakemi/core/MeasurementEngine.h>
#include <peakemi/core/RunConfiguration.h>
#include <peakemi/core/Session.h>
#include <peakemi/hal/CommandLink.h>

#include <QByteArray>
#include <QObject>
#include <QString>

class QThread;

namespace peakemi::ui {

/// Owns the acquisition thread and everything that must not touch the GUI
/// thread: the measurement engine, the connected driver and its transport
/// (FR-THR-1). Widgets talk to this object only.
class RunController : public QObject
{
    Q_OBJECT

public:
    explicit RunController(QObject* parent = nullptr);
    ~RunController() override;

    /// Hands the driver and its transport to the worker thread. Any previous
    /// connection is closed first.
    void connectInstrument(DriverPtr driver, TransportPtr transport);
    void disconnectInstrument();

    [[nodiscard]] bool isConnected() const;
    [[nodiscard]] bool isRunning() const;

    [[nodiscard]] InstrumentId instrumentId() const { return m_instrument; }

    [[nodiscard]] Capabilities capabilities() const;

    void setConfiguration(RunConfiguration config);
    void setSessionMeta(SessionMeta meta);

    [[nodiscard]] const RunConfiguration& configuration() const { return m_config; }

public slots:
    void start();
    void pause();
    void resume();
    void abort();
    /// Live: sweep @p span from the next segment on.
    void setLiveSpan(peakemi::FrequencyRange span);
    /// Live: sweep with @p config's analyzer settings from the next segment on.
    void setLiveSettings(const peakemi::RunConfiguration& config);
    /// How long @p config would take: the analyzer's own sweep times when one
    /// is connected and idle, else the rule of thumb. Answers runEstimated().
    void estimate(const peakemi::RunConfiguration& config);
    /// Ask the analyzer for its screen, on the worker thread; the answer is
    /// screenCaptured() or screenCaptureFailed().
    void captureScreen();
    /// Put the analyzer's settings back to its defaults, on the worker
    /// thread; the answer is analyzerPreset() or analyzerPresetFailed().
    void presetAnalyzer();
    /// One sweep with the tracking generator on at @p levelDbm, switched off
    /// after; the answer is transmissionMeasured() or transmissionFailed().
    void measureTransmission(const SweepParams& params, double levelDbm);

    /// Raw SCPI console (FR-COM-6). Refused while a run is in progress, so the
    /// console can never interleave with the engine's own traffic.
    void sendRawCommand(const QString& command);

signals:
    void connectionChanged(bool connected);
    void instrumentIdentified(peakemi::InstrumentId identity);
    void phaseChanged(peakemi::MeasurementEngine::Phase phase);
    void traceAcquired(peakemi::TracePtr trace);
    void screenCaptured(const QByteArray& image);
    void transmissionMeasured(const peakemi::TracePtr& trace);
    void transmissionFailed(const QString& reason);
    void overloadDetected(const QString& message);
    void liveSweepProgress(const peakemi::TracePtr& partial);
    void liveSpanApplied(double startHz, double stopHz, int segments);
    void runEstimated(
        qint64 scanMs, qint64 verifyMs, int segments, int peaks, int detectors, bool fromAnalyzer);
    void screenCaptureFailed(const QString& reason);
    void analyzerPreset();
    void analyzerPresetFailed(const QString& reason);
    void peaksFlagged(std::vector<peakemi::PeakCandidate> peaks);
    void pointMeasured(peakemi::MeasurementPoint point);
    void progress(int completed, int total, qint64 estimatedRemainingMs);
    void runFailed(peakemi::Error error);
    void runFinished(peakemi::Session session);
    /// Every run's last signal, whatever became of it.
    void runEnded();
    void settingsReadBack(const peakemi::SweepParams& requested,
                          const peakemi::SweepParams& applied);
    void logMessage(QString message);
    void rawResponse(QString response);

private:
    QThread* m_thread{nullptr};
    MeasurementEngine* m_engine{nullptr};
    DriverPtr m_driver;
    TransportPtr m_transport;
    hal::CommandLink m_commands;
    InstrumentId m_instrument;
    RunConfiguration m_config;
};

} // namespace peakemi::ui
