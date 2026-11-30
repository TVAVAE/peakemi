#include <peakemi/core/AtomicFileWriter.h>
#include <peakemi/core/KnownEmissions.h>

#include <QFileInfo>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace peakemi {
namespace {

using Json = nlohmann::json;

constexpr int FileVersion = 1;
/// What a crystal oscillator may be off by: at the 40th harmonic of 25 MHz,
/// 100 kHz -- more than a scan's step, so the harmonics still find their family.
constexpr double ClockToleranceRatio = 100e-6;
/// A family is recognised up to here: past it a fundamental's harmonics lie so
/// close together that any peak would be one of them.
constexpr int MaximumHarmonic = 100;

} // namespace

std::string EmissionMatch::label() const
{
    return harmonic > 1 ? name + " ×" + std::to_string(harmonic) : name;
}

std::optional<EmissionMatch>
identifyEmission(Hertz frequency, const std::vector<KnownEmission>& known, Hertz defaultTolerance)
{
    std::optional<EmissionMatch> best;
    for (const auto& emission : known) {
        if (emission.frequency <= Hertz{0}) {
            continue;
        }
        const Hertz tolerance =
            emission.tolerance > Hertz{0} ? emission.tolerance : defaultTolerance;
        int harmonic = 1;
        if (emission.harmonics) {
            const auto ratio = static_cast<double>(frequency.value()) /
                               static_cast<double>(emission.frequency.value());
            harmonic = static_cast<int>(std::lround(ratio));
            if (harmonic < 1 || harmonic > MaximumHarmonic) {
                continue;
            }
        }
        const auto expected = emission.frequency.value() * harmonic;
        const auto distance = Hertz{std::llabs(frequency.value() - expected)};
        auto allowed = tolerance.value();
        if (emission.harmonics) {
            allowed +=
                static_cast<std::int64_t>(static_cast<double>(expected) * ClockToleranceRatio);
            // Never so wide that two neighbouring harmonics would overlap.
            allowed = std::min(allowed, emission.frequency.value() / 4);
        }
        if (distance.value() > allowed) {
            continue;
        }
        // The nearest; between equals, the emission itself over a harmonic.
        if (!best || distance < best->distance ||
            (distance == best->distance && harmonic < best->harmonic))
        {
            best = EmissionMatch{.name = emission.name, .harmonic = harmonic, .distance = distance};
        }
    }
    return best;
}

int nameKnownEmissions(std::vector<MeasurementPoint>& points,
                       const std::vector<KnownEmission>& known,
                       Hertz defaultTolerance)
{
    int named = 0;
    for (auto& point : points) {
        const auto match = identifyEmission(point.frequency, known, defaultTolerance);
        point.knownAs = match ? match->label() : std::string{};
        if (match) {
            ++named;
        }
    }
    return named;
}

Result<std::vector<KnownEmission>> loadKnownEmissions(const QString& path)
{
    std::vector<KnownEmission> known;
    if (!QFileInfo::exists(path)) {
        return known;
    }
    auto text = readFile(path);
    if (!text) {
        return std::unexpected(text.error());
    }
    const auto document = Json::parse(*text, nullptr, false);
    if (document.is_discarded() || !document.is_object() || !document.contains("emissions") ||
        !document.at("emissions").is_array())
    {
        return fail(ErrorCode::ParseFailure, path.toStdString() + " is not a known-emission list");
    }
    for (const auto& entry : document.at("emissions")) {
        known.push_back(
            KnownEmission{.name = entry.value("name", std::string{}),
                          .frequency = Hertz{entry.value("frequency_hz", std::int64_t{0})},
                          .harmonics = entry.value("harmonics", false),
                          .tolerance = Hertz{entry.value("tolerance_hz", std::int64_t{0})},
                          .note = entry.value("note", std::string{})});
    }
    return known;
}

Status saveKnownEmissions(const QString& path, const std::vector<KnownEmission>& known)
{
    Json emissions = Json::array();
    for (const auto& emission : known) {
        emissions.push_back(Json{{"name", emission.name},
                                 {"frequency_hz", emission.frequency.value()},
                                 {"harmonics", emission.harmonics},
                                 {"tolerance_hz", emission.tolerance.value()},
                                 {"note", emission.note}});
    }
    const Json document{{"schema", "peakemi.known_emissions"},
                        {"version", FileVersion},
                        {"emissions", std::move(emissions)}};
    return writeFileAtomically(path, document.dump(2));
}

} // namespace peakemi
