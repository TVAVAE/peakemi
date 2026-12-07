#pragma once

#include <peakemi/core/AbstractAnalyzerDriver.h>

#include <atomic>
#include <string>

namespace peakemi::drivers {

/// The vendor-specific parts of an otherwise standard SCPI spectrum analyzer.
///
/// Every SCPI string in the application lives in a structure like this or in the
/// driver that owns it — nothing above the HAL ever sees one (FR-HAL-4).
struct ScpiDialect
{
    std::string startFrequency{":SENSe:FREQuency:STARt"};
    std::string stopFrequency{":SENSe:FREQuency:STOP"};
    std::string resolutionBandwidth{":SENSe:BANDwidth:RESolution"};
    std::string videoBandwidth{":SENSe:BANDwidth:VIDeo"};
    std::string sweepPoints{":SENSe:SWEep:POINts"};
    std::string sweepTime{":SENSe:SWEep:TIME"};
    // Left empty where an instrument has no such setting; nothing is sent then.
    /// Automatic sweep time, switched on when a run sets none.
    std::string sweepTimeAuto;
    /// Automatic video bandwidth, switched on when a run sets none: a video
    /// bandwidth left far under the resolution one on the front panel makes
    /// every sweep many times slower.
    std::string videoBandwidthAuto;
    /// The reference level is taken in dBm whatever the display unit -- an
    /// R&S FSL refuses "80.00" as 80 dBm, out of range, and keeps the level it
    /// had -- so it is sent converted, with its unit: "-27.00DBM" for 80 dBuV.
    bool referenceLevelInDbm{false};
    /// Sweeps per single sweep, set to 1 on connect: a count left at 50 on the
    /// front panel makes every "single" sweep fifty.
    std::string sweepCount;
    /// Trace mode, set to clear/write on connect rather than max hold or average.
    std::string traceMode;
    std::string traceModeWrite{"WRITe"};
    /// Trace math, switched off on connect: left on from the front panel, the
    /// trace read is one trace minus another -- a flat line near 0 dB -- and
    /// not the spectrum.
    std::string traceMath;
    std::string detector{":SENSe:DETector:FUNCtion"};
    std::string attenuation{":SENSe:POWer:RF:ATTenuation"};
    std::string attenuationAuto{":SENSe:POWer:RF:ATTenuation:AUTO"};
    std::string preamp{":SENSe:POWer:RF:GAIN:STATe"};
    std::string referenceLevel{":DISPlay:WINDow:TRACe:Y:SCALe:RLEVel"};
    std::string amplitudeUnit{":UNIT:POWer"};
    std::string continuousSweep{":INITiate:CONTinuous"};
    std::string singleSweep{":INITiate:IMMediate"};
    std::string operationComplete{"*OPC?"};
    std::string traceFormat{":FORMat:TRACe:DATA"};
    std::string traceFormatAscii{"ASCii"};
    std::string traceQuery{":TRACe:DATA? TRACE1"};
    std::string errorQuery{":SYSTem:ERRor?"};
    std::string reset{"*RST"};
    std::string clearStatus{"*CLS"};

    std::string peakDetector{"POSitive"};
    std::string quasiPeakDetector{"QPEak"};
    std::string averageDetector{"AVERage"};
    std::string rmsDetector{"RMS"};
    std::string sampleDetector{"SAMPle"};

    /// dBuV keyword; a few instruments spell it DBUV, others DBμV.
    std::string dBuVKeyword{"DBUV"};
    std::string dBmKeyword{"DBM"};
};

/// Generic SCPI analyzer driver, parameterised by dialect and capabilities.
///
/// Covers the instruments whose remote command set follows SCPI closely
/// (Siglent SSA/SVA, Rigol DSA). A model needing more than a dialect tweak gets
/// its own subclass overriding the affected step.
class ScpiAnalyzerDriver : public AbstractAnalyzerDriver
{
public:
    ScpiAnalyzerDriver(DriverInfo info, Capabilities capabilities, ScpiDialect dialect = {});

    /// True once the instrument has named itself and a model profile was
    /// adopted, rather than the family defaults the driver started with.
    [[nodiscard]] bool hasModelProfile() const { return m_profileAdopted; }

    ~ScpiAnalyzerDriver() override;

    [[nodiscard]] DriverInfo info() const override { return m_info; }

    [[nodiscard]] Capabilities capabilities() const override { return m_capabilities; }

    [[nodiscard]] Status open(TransportPtr transport) override;
    [[nodiscard]] bool isOpen() const override;
    void close() override;

    [[nodiscard]] Result<InstrumentId> identify() override;
    [[nodiscard]] Status configureSweep(const SweepParams& params) override;
    [[nodiscard]] Status preset() override;
    /// Sets the sweep up and asks the analyzer its sweep time ("...:TIME?").
    [[nodiscard]] Result<std::chrono::milliseconds>
    sweepTimeFor(const SweepParams& params) override;
    /// Asks the analyzer each setting back ("...:RESolution?" and so on).
    [[nodiscard]] Result<SweepParams> readBackSettings() override;
    [[nodiscard]] Status armAndTrigger(const CancelToken& cancel) override;
    [[nodiscard]] Result<Trace> fetchTrace(const CancelToken& cancel) override;
    void abort() override;
    [[nodiscard]] std::vector<InstrumentError> lastErrors() override;
    void setTimeout(std::chrono::milliseconds timeout) override;

protected:
    [[nodiscard]] Status send(const std::string& command);
    [[nodiscard]] Status sendValue(const std::string& command, const std::string& value);
    [[nodiscard]] Result<std::string> query(const std::string& command, const CancelToken& cancel);
    /// Sends @p command and reads the IEEE 488.2 binary block it answers with.
    [[nodiscard]] Result<std::vector<std::byte>> queryBinary(const std::string& command,
                                                             const CancelToken& cancel);
    [[nodiscard]] std::string detectorKeyword(Detector detector) const;
    /// The reference level as the analyzer takes it: see referenceLevelInDbm.
    [[nodiscard]] std::string referenceLevelText(Decibel level) const;

    ScpiDialect m_dialect;

private:
    /// Narrow the capabilities and dialect to the model that just identified
    /// itself, if one is known.
    void adoptProfileFor(const InstrumentId& identity);
    /// Check the instrument answers; over a raw socket, try a VXI-11 device
    /// clear on the same host if it does not.
    [[nodiscard]] Status checkItAnswers();
    /// One sweep per sweep, written over the last, no trace math, single
    /// sweep: what connect and preset leave the analyzer at.
    [[nodiscard]] Status prepareForRemote();
    /// Clear the transport if abort() asked for it, on the worker's thread.
    void clearAfterAbort();

    DriverInfo m_info;
    Capabilities m_capabilities;
    bool m_profileAdopted{false};
    TransportPtr m_transport;
    SweepParams m_params;
    InstrumentId m_identity;
    std::chrono::milliseconds m_timeout{5000};
    /// The sweep time the analyzer chose for the sweep set up last, when it was
    /// left to it and it says; 0 when unknown.
    std::chrono::milliseconds m_expectedSweep{0};
    std::atomic_bool m_abortRequested{false};
    std::atomic_bool m_clearPending{false};
    CancelToken m_abortToken;
};

/// Instantiate the drivers of the v1 supported set (requirements 6, Q1).
[[nodiscard]] DriverPtr makeSiglentSsaDriver();
[[nodiscard]] DriverPtr makeRigolDsaDriver();
[[nodiscard]] DriverPtr makeUnitrendUtsDriver();

} // namespace peakemi::drivers
