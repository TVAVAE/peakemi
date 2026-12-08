#include "session/JsonConversions.h"

#include <peakemi/core/AtomicFileWriter.h>
#include <peakemi/core/Logging.h>
#include <peakemi/core/SessionSerializer.h>
#include <peakemi/core/Time.h>

#include <QByteArray>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace peakemi {
namespace {

using json_io::Json;

constexpr const char* SchemaName = "peakemi.session";

} // namespace

std::string SessionSerializer::toJson(const Session& session, bool pretty)
{
    Json traces = Json::array();
    for (const auto& trace : session.traces) {
        traces.push_back(json_io::toJson(trace));
    }
    Json results = Json::array();
    for (const auto& result : session.results) {
        results.push_back(json_io::toJson(result));
    }
    Json before = nullptr;
    if (session.before) {
        Json points = Json::array();
        for (const auto& point : session.before->results) {
            points.push_back(json_io::toJson(point));
        }
        before = Json{{"name", session.before->name}, {"results", std::move(points)}};
    }
    Json check = nullptr;
    if (session.benchCheck) {
        Json lines = Json::array();
        for (const auto& line : session.benchCheck->lines) {
            lines.push_back(Json{{"frequency_hz", line.frequency.value()},
                                 {"reference", line.referenceLevel},
                                 {"level", line.level}});
        }
        check = Json{{"checked_at", toIso8601(session.benchCheck->checkedAt)},
                     {"tolerance_db", session.benchCheck->toleranceDb},
                     {"lines", std::move(lines)}};
    }
    Json nearField = nullptr;
    if (session.nearField) {
        const auto& map = *session.nearField;
        Json spots = Json::array();
        for (const auto& spot : map.spots) {
            spots.push_back(Json{{"x", spot.x}, {"y", spot.y}, {"level", spot.level}});
        }
        const QByteArray photo{reinterpret_cast<const char*>(map.photo.data()),
                               static_cast<qsizetype>(map.photo.size())};
        nearField = Json{{"title", map.title},
                         {"photo_base64", photo.toBase64().toStdString()},
                         {"start_hz", map.band.start.value()},
                         {"stop_hz", map.band.stop.value()},
                         {"unit", std::string{amplitudeUnitKey(map.unit)}},
                         {"spots", std::move(spots)}};
    }
    const auto outcomeJson = [](const std::optional<FixOutcome>& outcome) {
        if (!outcome) {
            return Json(nullptr);
        }
        return Json{{"worst_margin_db", outcome->worstMarginDb},
                    {"worst_frequency_hz", outcome->worstFrequency.value()},
                    {"failing", outcome->failing},
                    {"marginal", outcome->marginal}};
    };
    Json fixes = Json::array();
    for (const auto& fix : session.fixes) {
        const QByteArray photo{reinterpret_cast<const char*>(fix.photo.data()),
                               static_cast<qsizetype>(fix.photo.size())};
        fixes.push_back(Json{{"what", fix.what},
                             {"note", fix.note},
                             {"logged_at", toIso8601(fix.loggedAt)},
                             {"photo_base64", photo.toBase64().toStdString()},
                             {"before", outcomeJson(fix.before)},
                             {"after", outcomeJson(fix.after)}});
    }
    Json referenceLines = Json::array();
    for (const auto& line : session.referenceLines) {
        referenceLines.push_back(
            Json{{"kind", line.kind == ReferenceLine::Kind::Frequency ? "frequency" : "level"},
                 {"value", line.value},
                 {"name", line.name}});
    }
    Json catches = Json::array();
    for (const auto& caught : session.catches) {
        catches.push_back(
            Json{{"at", toIso8601(caught.at)},
                 {"reason", caught.reason == CatchReason::OverLimit ? "over_limit" : "above_usual"},
                 {"frequency_hz", caught.frequency.value()},
                 {"level", caught.level},
                 {"margin_db", caught.marginDb ? Json(*caught.marginDb) : Json(nullptr)},
                 {"rise_db", caught.riseDb},
                 {"sweep", json_io::toJson(caught.sweep)}});
    }
    Json snapshots = Json::array();
    for (const auto& snapshot : session.snapshots) {
        const QByteArray bytes{reinterpret_cast<const char*>(snapshot.image.data()),
                               static_cast<qsizetype>(snapshot.image.size())};
        Json snapshotMarkers = Json::array();
        for (const auto& marker : snapshot.markers) {
            snapshotMarkers.push_back(
                Json{{"number", marker.number},
                     {"frequency_hz", marker.frequency.value()},
                     {"level", std::isfinite(marker.level) ? Json(marker.level) : Json()},
                     {"note", marker.note},
                     {"colour", marker.colour},
                     {"trace", marker.trace}});
        }
        snapshots.push_back(Json{{"taken_at", toIso8601(snapshot.takenAt)},
                                 {"comment", snapshot.comment},
                                 {"sweep", json_io::toJson(snapshot.sweep)},
                                 {"markers", std::move(snapshotMarkers)},
                                 {"image_base64", bytes.toBase64().toStdString()}});
    }
    Json screens = Json::array();
    for (const auto& screen : session.screens) {
        const QByteArray bytes{reinterpret_cast<const char*>(screen.image.data()),
                               static_cast<qsizetype>(screen.image.size())};
        screens.push_back(Json{{"title", screen.title},
                               {"taken_at", toIso8601(screen.takenAt)},
                               {"image_base64", bytes.toBase64().toStdString()}});
    }
    Json references = Json::array();
    for (const auto& reference : session.references) {
        references.push_back(Json{{"trace", json_io::toJson(reference.trace)},
                                  {"source", reference.source},
                                  {"colour", reference.colour},
                                  {"visible", reference.visible}});
    }
    Json markers = Json::array();
    for (const auto& marker : session.markers) {
        markers.push_back(Json{{"number", marker.number},
                               {"frequency_hz", marker.frequency.value()},
                               {"level", std::isfinite(marker.level) ? Json(marker.level) : Json()},
                               {"note", marker.note},
                               {"colour", marker.colour},
                               {"trace", marker.trace}});
    }
    Json labels = Json::array();
    for (const auto& label : session.labels) {
        labels.push_back(Json{{"frequency_hz", label.frequency.value()},
                              {"level", label.level},
                              {"text", label.text}});
    }

    const Json document{
        {"schema", SchemaName},
        {"schema_version", CurrentSchemaVersion},
        {"meta", json_io::toJson(session.meta)},
        {"config", json_io::toJson(session.config)},
        {"traces", std::move(traces)},
        {"references", std::move(references)},
        {"results", std::move(results)},
        {"labels", std::move(labels)},
        {"markers", std::move(markers)},
        {"reference_lines", std::move(referenceLines)},
        {"ambient", session.ambient ? json_io::toJson(*session.ambient) : Json(nullptr)},
        {"before", std::move(before)},
        {"screens", std::move(screens)},
        {"warnings", session.warnings},
        {"bench_check", std::move(check)},
        {"near_field", std::move(nearField)},
        {"fixes", std::move(fixes)},
        {"catches", std::move(catches)},
        {"snapshots", std::move(snapshots)},
        {"noise_floor", session.noiseFloor ? json_io::toJson(*session.noiseFloor) : Json(nullptr)},
        {"setup", session.setup ? json_io::toJson(*session.setup) : Json(nullptr)}};
    return pretty ? document.dump(2) : document.dump();
}

Result<Session> SessionSerializer::fromJson(std::string_view text)
{
    Json document = Json::parse(text, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return fail(ErrorCode::ParseFailure, "session file is not valid JSON");
    }
    if (document.value("schema", std::string{}) != SchemaName) {
        return fail(ErrorCode::ParseFailure, "not a PeakEmi session file");
    }

    const int version = document.value("schema_version", 0);
    if (version < MinimumSupportedSchemaVersion) {
        return fail(ErrorCode::SchemaVersionUnsupported,
                    "session schema version " + std::to_string(version) + " is too old");
    }
    if (version > CurrentSchemaVersion) {
        return fail(ErrorCode::SchemaVersionUnsupported,
                    "session schema version " + std::to_string(version) +
                        " was written by a newer PeakEmi");
    }

    Session session;
    if (document.contains("meta")) {
        session.meta = json_io::sessionMetaFromJson(document.at("meta"));
    }
    if (document.contains("config")) {
        auto config = json_io::runConfigurationFromJson(document.at("config"));
        if (!config) {
            return std::unexpected(config.error());
        }
        session.config = std::move(*config);
    }
    if (document.contains("traces") && document.at("traces").is_array()) {
        for (const auto& trace : document.at("traces")) {
            auto parsed = json_io::traceFromJson(trace);
            if (!parsed) {
                return std::unexpected(parsed.error());
            }
            session.traces.push_back(std::move(*parsed));
        }
    }
    if (document.contains("references") && document.at("references").is_array()) {
        for (const auto& entry : document.at("references")) {
            if (!entry.is_object() || !entry.contains("trace")) {
                return fail(ErrorCode::ParseFailure, "a reference trace has no trace");
            }
            auto parsed = json_io::traceFromJson(entry.at("trace"));
            if (!parsed) {
                return std::unexpected(parsed.error());
            }
            session.references.push_back(
                ReferenceTrace{.trace = std::move(*parsed),
                               .source = entry.value("source", std::string{}),
                               .colour = entry.value("colour", std::string{}),
                               .visible = entry.value("visible", true)});
        }
    }
    if (document.contains("results") && document.at("results").is_array()) {
        for (const auto& result : document.at("results")) {
            auto parsed = json_io::measurementPointFromJson(result);
            if (!parsed) {
                return std::unexpected(parsed.error());
            }
            session.results.push_back(std::move(*parsed));
        }
    }
    if (document.contains("reference_lines") && document.at("reference_lines").is_array()) {
        for (const auto& entry : document.at("reference_lines")) {
            session.referenceLines.push_back(
                ReferenceLine{.kind = entry.value("kind", std::string{}) == "frequency"
                                          ? ReferenceLine::Kind::Frequency
                                          : ReferenceLine::Kind::Level,
                              .value = entry.value("value", 0.0),
                              .name = entry.value("name", std::string{})});
        }
    }
    if (document.contains("markers") && document.at("markers").is_array()) {
        for (const auto& marker : document.at("markers")) {
            if (!marker.is_object()) {
                continue;
            }
            const auto& level = marker.contains("level") ? marker.at("level") : Json{};
            session.markers.push_back(
                GraphMarker{.number = marker.value("number", 1),
                            .frequency = Hertz{marker.value("frequency_hz", std::int64_t{0})},
                            .level = level.is_number() ? level.get<double>()
                                                       : std::numeric_limits<double>::quiet_NaN(),
                            .note = marker.value("note", std::string{}),
                            .colour = marker.value("colour", std::string{}),
                            .trace = marker.value("trace", std::string{})});
        }
    }
    if (document.contains("labels") && document.at("labels").is_array()) {
        for (const auto& label : document.at("labels")) {
            if (!label.is_object()) {
                continue;
            }
            session.labels.push_back(
                GraphLabel{.frequency = Hertz{label.value("frequency_hz", std::int64_t{0})},
                           .level = label.value("level", 0.0),
                           .text = label.value("text", std::string{})});
        }
    }
    if (document.contains("ambient") && document.at("ambient").is_object()) {
        auto ambient = json_io::traceFromJson(document.at("ambient"));
        if (!ambient) {
            return std::unexpected(ambient.error());
        }
        session.ambient = std::move(*ambient);
    }
    if (document.contains("before") && document.at("before").is_object()) {
        const auto& before = document.at("before");
        Baseline baseline;
        baseline.name = before.value("name", std::string{});
        if (before.contains("results") && before.at("results").is_array()) {
            for (const auto& result : before.at("results")) {
                auto parsed = json_io::measurementPointFromJson(result);
                if (!parsed) {
                    return std::unexpected(parsed.error());
                }
                baseline.results.push_back(std::move(*parsed));
            }
        }
        session.before = std::move(baseline);
    }
    if (document.contains("near_field") && document.at("near_field").is_object()) {
        const auto& entry = document.at("near_field");
        NearFieldMap map;
        map.title = entry.value("title", std::string{});
        const auto encoded = entry.value("photo_base64", std::string{});
        const auto photo = QByteArray::fromBase64(
            QByteArray{encoded.data(), static_cast<qsizetype>(encoded.size())});
        map.photo.resize(static_cast<std::size_t>(photo.size()));
        std::memcpy(map.photo.data(), photo.constData(), map.photo.size());
        map.band = FrequencyRange{Hertz{entry.value("start_hz", std::int64_t{0})},
                                  Hertz{entry.value("stop_hz", std::int64_t{0})}};
        map.unit = amplitudeUnitFromKey(entry.value("unit", std::string{"dBuV"}))
                       .value_or(AmplitudeUnit::dBuV);
        if (entry.contains("spots") && entry.at("spots").is_array()) {
            for (const auto& spot : entry.at("spots")) {
                map.spots.push_back(NearFieldSpot{.x = spot.value("x", 0.0),
                                                  .y = spot.value("y", 0.0),
                                                  .level = spot.value("level", 0.0)});
            }
        }
        session.nearField = std::move(map);
    }
    if (document.contains("fixes") && document.at("fixes").is_array()) {
        const auto outcomeFrom = [](const Json& entry) -> std::optional<FixOutcome> {
            if (!entry.is_object()) {
                return std::nullopt;
            }
            return FixOutcome{.worstMarginDb = entry.value("worst_margin_db", 0.0),
                              .worstFrequency =
                                  Hertz{entry.value("worst_frequency_hz", std::int64_t{0})},
                              .failing = entry.value("failing", 0),
                              .marginal = entry.value("marginal", 0)};
        };
        for (const auto& entry : document.at("fixes")) {
            FixAttempt fix;
            fix.what = entry.value("what", std::string{});
            fix.note = entry.value("note", std::string{});
            fix.loggedAt =
                fromIso8601(entry.value("logged_at", std::string{})).value_or(TimePoint{});
            const auto encoded = entry.value("photo_base64", std::string{});
            const auto photo = QByteArray::fromBase64(
                QByteArray{encoded.data(), static_cast<qsizetype>(encoded.size())});
            fix.photo.resize(static_cast<std::size_t>(photo.size()));
            std::memcpy(fix.photo.data(), photo.constData(), fix.photo.size());
            if (entry.contains("before")) {
                fix.before = outcomeFrom(entry.at("before"));
            }
            if (entry.contains("after")) {
                fix.after = outcomeFrom(entry.at("after"));
            }
            session.fixes.push_back(std::move(fix));
        }
    }
    if (document.contains("catches") && document.at("catches").is_array()) {
        for (const auto& entry : document.at("catches")) {
            Catch caught;
            caught.at = fromIso8601(entry.value("at", std::string{})).value_or(TimePoint{});
            caught.reason = entry.value("reason", std::string{}) == "over_limit"
                                ? CatchReason::OverLimit
                                : CatchReason::AboveUsual;
            caught.frequency = Hertz{entry.value("frequency_hz", std::int64_t{0})};
            caught.level = entry.value("level", 0.0);
            if (entry.contains("margin_db") && entry.at("margin_db").is_number()) {
                caught.marginDb = entry.at("margin_db").get<double>();
            }
            caught.riseDb = entry.value("rise_db", 0.0);
            if (entry.contains("sweep")) {
                auto sweep = json_io::traceFromJson(entry.at("sweep"));
                if (!sweep) {
                    return std::unexpected(sweep.error());
                }
                caught.sweep = std::move(*sweep);
            }
            session.catches.push_back(std::move(caught));
        }
    }
    if (document.contains("snapshots") && document.at("snapshots").is_array()) {
        for (const auto& entry : document.at("snapshots")) {
            if (!entry.is_object()) {
                continue;
            }
            LiveSnapshot snapshot;
            snapshot.takenAt =
                fromIso8601(entry.value("taken_at", std::string{})).value_or(TimePoint{});
            snapshot.comment = entry.value("comment", std::string{});
            if (entry.contains("sweep") && entry.at("sweep").is_object()) {
                auto sweep = json_io::traceFromJson(entry.at("sweep"));
                if (!sweep) {
                    return std::unexpected(sweep.error());
                }
                snapshot.sweep = std::move(*sweep);
            }
            if (entry.contains("markers") && entry.at("markers").is_array()) {
                for (const auto& marker : entry.at("markers")) {
                    snapshot.markers.push_back(GraphMarker{
                        .number = marker.value("number", 1),
                        .frequency = Hertz{marker.value("frequency_hz", std::int64_t{0})},
                        .level = marker.contains("level") && marker.at("level").is_number()
                                     ? marker.at("level").get<double>()
                                     : std::numeric_limits<double>::quiet_NaN(),
                        .note = marker.value("note", std::string{}),
                        .colour = marker.value("colour", std::string{}),
                        .trace = marker.value("trace", std::string{})});
                }
            }
            const auto encoded = entry.value("image_base64", std::string{});
            const auto bytes = QByteArray::fromBase64(
                QByteArray{encoded.data(), static_cast<qsizetype>(encoded.size())});
            snapshot.image.resize(static_cast<std::size_t>(bytes.size()));
            std::memcpy(snapshot.image.data(), bytes.constData(), snapshot.image.size());
            session.snapshots.push_back(std::move(snapshot));
        }
    }
    if (document.contains("bench_check") && document.at("bench_check").is_object()) {
        const auto& check = document.at("bench_check");
        BenchCheckResult result;
        result.checkedAt =
            fromIso8601(check.value("checked_at", std::string{})).value_or(TimePoint{});
        result.toleranceDb = check.value("tolerance_db", 2.0);
        if (check.contains("lines") && check.at("lines").is_array()) {
            for (const auto& line : check.at("lines")) {
                result.lines.push_back(
                    BenchLine{.frequency = Hertz{line.value("frequency_hz", std::int64_t{0})},
                              .referenceLevel = line.value("reference", 0.0),
                              .level = line.value("level", 0.0)});
            }
        }
        session.benchCheck = std::move(result);
    }
    if (document.contains("warnings") && document.at("warnings").is_array()) {
        for (const auto& warning : document.at("warnings")) {
            if (warning.is_string()) {
                session.warnings.push_back(warning.get<std::string>());
            }
        }
    }
    if (document.contains("screens") && document.at("screens").is_array()) {
        for (const auto& entry : document.at("screens")) {
            if (!entry.is_object()) {
                continue;
            }
            const auto encoded = entry.value("image_base64", std::string{});
            const auto bytes = QByteArray::fromBase64(
                QByteArray{encoded.data(), static_cast<qsizetype>(encoded.size())});
            AnalyzerScreen screen;
            screen.title = entry.value("title", std::string{});
            screen.takenAt =
                fromIso8601(entry.value("taken_at", std::string{})).value_or(TimePoint{});
            screen.image.resize(static_cast<std::size_t>(bytes.size()));
            std::memcpy(screen.image.data(), bytes.constData(), screen.image.size());
            session.screens.push_back(std::move(screen));
        }
    }
    if (document.contains("noise_floor") && document.at("noise_floor").is_object()) {
        auto floor = json_io::traceFromJson(document.at("noise_floor"));
        if (!floor) {
            return std::unexpected(floor.error());
        }
        session.noiseFloor = std::move(*floor);
    }
    if (document.contains("setup") && document.at("setup").is_object()) {
        auto setup = json_io::testSetupFromJson(document.at("setup"));
        if (!setup) {
            return std::unexpected(setup.error());
        }
        session.setup = std::move(*setup);
    }
    return session;
}

Status SessionSerializer::save(const Session& session, const QString& path)
{
    const auto status = writeFileAtomically(path, toJson(session));
    if (status) {
        qCInfo(lcSession) << "session saved to" << path << "-" << session.traces.size() << "traces,"
                          << session.results.size() << "results," << session.references.size()
                          << "references";
    }
    return status;
}

Result<Session> SessionSerializer::load(const QString& path)
{
    auto content = readFile(path);
    if (!content) {
        return std::unexpected(content.error());
    }
    return fromJson(*content);
}

} // namespace peakemi
