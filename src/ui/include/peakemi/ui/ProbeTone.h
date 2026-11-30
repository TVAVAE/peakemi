#pragma once

#include <QIODevice>
#include <QObject>
#include <QString>

#include <atomic>
#include <memory>
#include <optional>

class QAudioSink;

namespace peakemi::ui {

/// A sine tone whose pitch follows a frequency that may change at any time,
/// gliding to it rather than jumping, as 16-bit mono samples read by an audio
/// sink. Kept apart from the sink so it can be checked without a sound card.
class ToneGenerator : public QIODevice
{
    Q_OBJECT

public:
    static constexpr int SampleRate = 44100;

    explicit ToneGenerator(QObject* parent = nullptr);

    /// The pitch to glide to, in hertz; 0 for silence.
    void setPitch(double hertz) { m_target.store(hertz); }

    [[nodiscard]] double pitch() const { return m_target.load(); }

    [[nodiscard]] bool isSequential() const override { return true; }

    [[nodiscard]] qint64 bytesAvailable() const override;

protected:
    qint64 readData(char* data, qint64 maxSize) override;
    qint64 writeData(const char* data, qint64 maxSize) override;

private:
    std::atomic<double> m_target{0.0};
    double m_current{0.0};
    double m_phase{0.0};
    double m_amplitude{0.0};
};

/// Near-field probing by ear: a tone that rises with the level read, so the
/// probe can be moved over the board without watching the screen.
///
/// The pitch goes from LowestPitch to HighestPitch, three octaves, between the
/// lowest and the highest level heard since the tone was switched on: the
/// range follows what the probe finds rather than a fixed scale.
class ProbeTone : public QObject
{
    Q_OBJECT

public:
    static constexpr double LowestPitch = 220.0;
    static constexpr double HighestPitch = 1760.0;

    explicit ProbeTone(QObject* parent = nullptr);
    ~ProbeTone() override;

    /// Whether this build can play sound at all.
    [[nodiscard]] static bool isAvailable();

    /// Start or stop the sound; the level range starts again with each start.
    /// Returns why it could not start, if it could not.
    [[nodiscard]] std::optional<QString> start();
    void stop();

    [[nodiscard]] bool isPlaying() const { return m_sink != nullptr; }

    /// A new reading, in the trace's unit.
    void setLevel(double level);

    /// The pitch for @p level when the levels so far run from @p lowest to
    /// @p highest: LowestPitch at the bottom, HighestPitch at the top, evenly
    /// in octaves between, so each dB up sounds as far up as the last.
    [[nodiscard]] static double pitchFor(double level, double lowest, double highest);

    [[nodiscard]] ToneGenerator* generator() { return m_generator.get(); }

private:
    std::unique_ptr<ToneGenerator> m_generator;
    QAudioSink* m_sink{nullptr};
    std::optional<double> m_lowest;
    std::optional<double> m_highest;
};

} // namespace peakemi::ui
