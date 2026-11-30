#include <peakemi/ui/ProbeTone.h>

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>

namespace peakemi::ui {
namespace {

constexpr int BytesPerSample = 2;
/// About 50 ms of audio a read: short enough for the pitch to follow at once.
constexpr qint64 ChunkBytes = qint64{ToneGenerator::SampleRate / 20} * BytesPerSample;
/// Comfortable, not startling, at the system's volume.
constexpr double Loudness = 0.25;
/// Per sample: the pitch glides to a new one over roughly a tenth of a second,
/// and the sound fades in and out instead of clicking.
constexpr double Glide = 0.0005;
constexpr double Fade = 0.0005;

} // namespace

ToneGenerator::ToneGenerator(QObject* parent) : QIODevice{parent} {}

qint64 ToneGenerator::bytesAvailable() const
{
    return ChunkBytes + QIODevice::bytesAvailable();
}

qint64 ToneGenerator::readData(char* data, qint64 maxSize)
{
    const qint64 samples = std::min(maxSize, ChunkBytes) / BytesPerSample;
    const double target = m_target.load();
    for (qint64 i = 0; i < samples; ++i) {
        const double wantedAmplitude = target > 0.0 ? Loudness : 0.0;
        m_amplitude += (wantedAmplitude - m_amplitude) * Fade * 10.0;
        if (target > 0.0) {
            m_current = m_current > 0.0 ? m_current + (target - m_current) * Glide : target;
        }
        m_phase += 2.0 * std::numbers::pi * m_current / SampleRate;
        if (m_phase > 2.0 * std::numbers::pi) {
            m_phase -= 2.0 * std::numbers::pi;
        }
        const auto sample =
            static_cast<std::int16_t>(std::lround(std::sin(m_phase) * m_amplitude * 32767.0));
        std::memcpy(data + i * BytesPerSample, &sample, BytesPerSample);
    }
    return samples * BytesPerSample;
}

qint64 ToneGenerator::writeData(const char* data, qint64 maxSize)
{
    Q_UNUSED(data)
    Q_UNUSED(maxSize)
    return -1;
}

ProbeTone::ProbeTone(QObject* parent)
    : QObject{parent}
    , m_generator{std::make_unique<ToneGenerator>()}
{
    m_generator->open(QIODevice::ReadOnly);
}

ProbeTone::~ProbeTone()
{
    stop();
}

bool ProbeTone::isAvailable()
{
    return true;
}

std::optional<QString> ProbeTone::start()
{
    if (m_sink != nullptr) {
        return std::nullopt;
    }
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        return tr("this computer has no sound output");
    }
    QAudioFormat format;
    format.setSampleRate(ToneGenerator::SampleRate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    if (!device.isFormatSupported(format)) {
        return tr("the sound output does not take a 44.1 kHz mono tone");
    }
    m_lowest.reset();
    m_highest.reset();
    m_generator->setPitch(0.0);
    m_sink = new QAudioSink{device, format, this};
    m_sink->start(m_generator.get());
    if (m_sink->error() != QAudio::NoError) {
        stop();
        return tr("the sound output could not be opened");
    }
    return std::nullopt;
}

void ProbeTone::stop()
{
    if (m_sink == nullptr) {
        return;
    }
    m_sink->stop();
    m_sink->deleteLater();
    m_sink = nullptr;
    m_generator->setPitch(0.0);
}

double ProbeTone::pitchFor(double level, double lowest, double highest)
{
    if (!(highest > lowest)) {
        // One reading so far: the middle of the range, ready to go either way.
        return std::sqrt(LowestPitch * HighestPitch);
    }
    const double position = std::clamp((level - lowest) / (highest - lowest), 0.0, 1.0);
    return LowestPitch * std::pow(HighestPitch / LowestPitch, position);
}

void ProbeTone::setLevel(double level)
{
    if (!std::isfinite(level)) {
        return;
    }
    m_lowest = std::min(m_lowest.value_or(level), level);
    m_highest = std::max(m_highest.value_or(level), level);
    m_generator->setPitch(pitchFor(level, *m_lowest, *m_highest));
}

} // namespace peakemi::ui
