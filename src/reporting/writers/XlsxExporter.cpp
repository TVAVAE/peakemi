#include <peakemi/core/AtomicFileWriter.h>
#include <peakemi/core/Comparison.h>
#include <peakemi/core/Disclaimer.h>
#include <peakemi/core/Time.h>
#include <peakemi/reporting/XlsxExporter.h>

#include <QString>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace peakemi::reporting::xlsx {
namespace {

// --- A worksheet ------------------------------------------------------------

using Cell = std::variant<std::monostate, double, QString>;
using Row = std::vector<Cell>;

struct Sheet
{
    QString name;
    std::vector<Row> rows;
};

[[nodiscard]] Cell number(double value)
{
    return std::isfinite(value) ? Cell{value} : Cell{};
}

[[nodiscard]] Cell text(const std::string& value)
{
    return Cell{QString::fromStdString(value)};
}

[[nodiscard]] Cell text(std::string_view value)
{
    return Cell{QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()))};
}

[[nodiscard]] QString columnName(int column)
{
    QString name;
    for (int n = column + 1; n > 0; n = (n - 1) / 26) {
        name.prepend(QChar{static_cast<char16_t>(u'A' + (n - 1) % 26)});
    }
    return name;
}

[[nodiscard]] QString escaped(const QString& value)
{
    return value.toHtmlEscaped();
}

[[nodiscard]] QByteArray sheetXml(const Sheet& sheet)
{
    QString xml = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<sheetViews><sheetView workbookViewId=\"0\"><pane ySplit=\"1\" topLeftCell=\"A2\" "
        "activePane=\"bottomLeft\" state=\"frozen\"/></sheetView></sheetViews><sheetData>");
    for (std::size_t r = 0; r < sheet.rows.size(); ++r) {
        const auto rowNumber = QString::number(r + 1);
        xml += QStringLiteral("<row r=\"%1\">").arg(rowNumber);
        const auto& row = sheet.rows[r];
        for (std::size_t c = 0; c < row.size(); ++c) {
            const auto reference = columnName(static_cast<int>(c)) + rowNumber;
            if (const auto* value = std::get_if<double>(&row[c])) {
                xml += QStringLiteral("<c r=\"%1\"><v>%2</v></c>")
                           .arg(reference, QString::number(*value, 'g', 12));
            } else if (const auto* string = std::get_if<QString>(&row[c])) {
                xml += QStringLiteral("<c r=\"%1\" t=\"inlineStr\"><is><t xml:space=\"preserve\">"
                                      "%2</t></is></c>")
                           .arg(reference, escaped(*string));
            }
        }
        xml += QStringLiteral("</row>");
    }
    xml += QStringLiteral("</sheetData></worksheet>");
    return xml.toUtf8();
}

// --- A zip archive, stored without compression --------------------------------

[[nodiscard]] std::uint32_t crc32(const QByteArray& data)
{
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const char byte : data) {
        crc ^= static_cast<std::uint8_t>(byte);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1U) != 0U ? (crc >> 1U) ^ 0xEDB88320U : crc >> 1U;
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

void put16(QByteArray& out, std::uint32_t value)
{
    out.append(static_cast<char>(value & 0xFFU));
    out.append(static_cast<char>((value >> 8U) & 0xFFU));
}

void put32(QByteArray& out, std::uint32_t value)
{
    put16(out, value & 0xFFFFU);
    put16(out, (value >> 16U) & 0xFFFFU);
}

[[nodiscard]] QByteArray zip(const std::vector<std::pair<QString, QByteArray>>& files)
{
    // 1 January 2026, 00:00, in DOS time: no clock needed, the same bytes
    // for the same session.
    constexpr std::uint32_t DosTime = 0;
    constexpr std::uint32_t DosDate = ((2026U - 1980U) << 9U) | (1U << 5U) | 1U;
    QByteArray archive;
    QByteArray directory;
    for (const auto& [name, data] : files) {
        const auto path = name.toUtf8();
        const auto crc = crc32(data);
        const auto size = static_cast<std::uint32_t>(data.size());
        const auto offset = static_cast<std::uint32_t>(archive.size());
        put32(archive, 0x04034B50U); // local file header
        put16(archive, 20);
        put16(archive, 0x0800U); // UTF-8 names
        put16(archive, 0);       // stored
        put16(archive, DosTime);
        put16(archive, DosDate);
        put32(archive, crc);
        put32(archive, size);
        put32(archive, size);
        put16(archive, static_cast<std::uint32_t>(path.size()));
        put16(archive, 0);
        archive.append(path);
        archive.append(data);

        put32(directory, 0x02014B50U); // central directory entry
        put16(directory, 20);
        put16(directory, 20);
        put16(directory, 0x0800U);
        put16(directory, 0);
        put16(directory, DosTime);
        put16(directory, DosDate);
        put32(directory, crc);
        put32(directory, size);
        put32(directory, size);
        put16(directory, static_cast<std::uint32_t>(path.size()));
        put16(directory, 0);
        put16(directory, 0);
        put16(directory, 0);
        put16(directory, 0);
        put32(directory, 0);
        put32(directory, offset);
        directory.append(path);
    }
    const auto directoryOffset = static_cast<std::uint32_t>(archive.size());
    archive.append(directory);
    put32(archive, 0x06054B50U); // end of central directory
    put16(archive, 0);
    put16(archive, 0);
    put16(archive, static_cast<std::uint32_t>(files.size()));
    put16(archive, static_cast<std::uint32_t>(files.size()));
    put32(archive, static_cast<std::uint32_t>(directory.size()));
    put32(archive, directoryOffset);
    put16(archive, 0);
    return archive;
}

// --- The sheets of a session ----------------------------------------------------

[[nodiscard]] Sheet summarySheet(const Session& session)
{
    Sheet sheet{.name = QStringLiteral("Summary"), .rows = {}};
    const auto add = [&sheet](const char* key, Cell value) {
        sheet.rows.push_back(Row{Cell{QString::fromUtf8(key)}, std::move(value)});
    };
    sheet.rows.push_back(Row{Cell{QStringLiteral("Item")}, Cell{QStringLiteral("Value")}});
    add("Equipment under test", text(session.meta.eutName));
    add("Serial number", text(session.meta.eutSerial));
    add("Operating mode", text(session.meta.eutOperatingMode));
    add("Position", text(session.meta.position));
    add("Operator", text(session.meta.operatorName));
    add("Measured", text(toIso8601(session.meta.createdAt)));
    add("Run id", text(session.meta.runId));
    std::string limits;
    for (const auto& limit : session.config.limits) {
        limits += (limits.empty() ? "" : "; ") + limit.name;
    }
    add("Limit lines", text(limits));
    add("Verified points", number(static_cast<double>(session.results.size())));
    if (!session.results.empty()) {
        add("Overall verdict", text(verdictKey(session.overallVerdict())));
    }
    if (const auto worst = session.worstResult()) {
        add("Worst margin (dB)", number(worst->marginDb));
        add("Worst at (MHz)", number(toMegahertz(worst->frequency)));
    }
    if (session.config.labUncertaintyDb) {
        add("Lab uncertainty, k = 2 (dB)", number(*session.config.labUncertaintyDb));
    }
    if (session.benchCheck) {
        add("Bench check", text(std::string{session.benchCheck->passed() ? "passed" : "failed"}));
        if (const auto* line = session.benchCheck->worst()) {
            add("Bench check, worst deviation (dB)", number(line->deviationDb()));
        }
    }
    for (const auto& warning : session.warnings) {
        add("Warning", text(warning));
    }
    add("Notice", text(ComplianceDisclaimer));
    return sheet;
}

[[nodiscard]] Sheet resultsSheet(const Session& session)
{
    Sheet sheet{.name = QStringLiteral("Results"), .rows = {}};
    sheet.rows.push_back(Row{Cell{QStringLiteral("Frequency (MHz)")},
                             Cell{QStringLiteral("Level")},
                             Cell{QStringLiteral("Unit")},
                             Cell{QStringLiteral("Limit")},
                             Cell{QStringLiteral("Margin (dB)")},
                             Cell{QStringLiteral("Detector")},
                             Cell{QStringLiteral("Verdict")},
                             Cell{QStringLiteral("Ambient")},
                             Cell{QStringLiteral("Position")},
                             Cell{QStringLiteral("RBW (kHz)")},
                             Cell{QStringLiteral("Dwell (ms)")},
                             Cell{QStringLiteral("Uncertainty added (dB)")},
                             Cell{QStringLiteral("Limit line")}});
    for (const auto& point : session.results) {
        sheet.rows.push_back(Row{number(toMegahertz(point.frequency)),
                                 number(point.correctedAmplitude),
                                 text(amplitudeUnitKey(point.unit)),
                                 number(point.limitValue),
                                 number(point.marginDb),
                                 text(detectorKey(point.detector)),
                                 text(verdictKey(point.verdict)),
                                 Cell{point.ambient ? QStringLiteral("yes") : QString{}},
                                 text(point.position),
                                 number(static_cast<double>(point.rbw.value()) / 1e3),
                                 number(static_cast<double>(point.dwell.count())),
                                 number(point.uncertaintyAllowanceDb),
                                 text(point.limitName)});
    }
    return sheet;
}

[[nodiscard]] std::optional<Sheet> comparedSheet(const Session& session)
{
    if (!session.before) {
        return std::nullopt;
    }
    Sheet sheet{.name = QStringLiteral("Compared"), .rows = {}};
    sheet.rows.push_back(Row{Cell{QStringLiteral("Frequency (MHz)")},
                             Cell{QStringLiteral("Detector")},
                             Cell{QStringLiteral("Before")},
                             Cell{QStringLiteral("After")},
                             Cell{QStringLiteral("Change (dB)")},
                             Cell{QStringLiteral("Margin after (dB)")},
                             Cell{QStringLiteral("Verdict after")}});
    for (const auto& entry : compareResults(session.before->results, session.results)) {
        const auto change = entry.changeDb();
        sheet.rows.push_back(
            Row{number(toMegahertz(entry.frequency)),
                text(detectorKey(entry.detector)),
                entry.before ? number(entry.before->correctedAmplitude) : Cell{},
                entry.after ? number(entry.after->correctedAmplitude) : Cell{},
                change ? number(*change)
                       : Cell{entry.after ? QStringLiteral("new") : QStringLiteral("gone")},
                entry.after ? number(entry.after->marginDb) : Cell{},
                entry.after ? text(verdictKey(entry.after->verdict)) : Cell{}});
    }
    return sheet;
}

[[nodiscard]] std::optional<Sheet> traceSheet(const Session& session)
{
    if (session.traces.empty()) {
        return std::nullopt;
    }
    const auto& trace = session.traces.back();
    Sheet sheet{.name = QStringLiteral("Trace"), .rows = {}};
    const auto unit = amplitudeUnitKey(trace.unit);
    sheet.rows.push_back(
        Row{Cell{QStringLiteral("Frequency (MHz)")},
            Cell{QStringLiteral("Level (%1)")
                     .arg(QString::fromUtf8(unit.data(), static_cast<qsizetype>(unit.size())))}});
    sheet.rows.reserve(static_cast<std::size_t>(trace.size()) + 1);
    for (int i = 0; i < trace.size(); ++i) {
        sheet.rows.push_back(Row{number(toMegahertz(trace.axis.frequencyAt(i))),
                                 number(trace.amplitudes[static_cast<std::size_t>(i)])});
    }
    return sheet;
}

} // namespace

QByteArray workbook(const Session& session)
{
    std::vector<Sheet> sheets{summarySheet(session), resultsSheet(session)};
    if (auto compared = comparedSheet(session)) {
        sheets.push_back(std::move(*compared));
    }
    if (auto trace = traceSheet(session)) {
        sheets.push_back(std::move(*trace));
    }

    QString types = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" "
        "ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" "
        "ContentType=\"application/"
        "vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>");
    QString book = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets>");
    QString bookRelations = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
    std::vector<std::pair<QString, QByteArray>> files;
    for (std::size_t i = 0; i < sheets.size(); ++i) {
        const auto n = QString::number(i + 1);
        types += QStringLiteral("<Override PartName=\"/xl/worksheets/sheet%1.xml\" "
                                "ContentType=\"application/"
                                "vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>")
                     .arg(n);
        book += QStringLiteral("<sheet name=\"%1\" sheetId=\"%2\" r:id=\"rId%2\"/>")
                    .arg(escaped(sheets[i].name), n);
        bookRelations +=
            QStringLiteral("<Relationship Id=\"rId%1\" "
                           "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/"
                           "relationships/worksheet\" Target=\"worksheets/sheet%1.xml\"/>")
                .arg(n);
        files.emplace_back(QStringLiteral("xl/worksheets/sheet%1.xml").arg(n), sheetXml(sheets[i]));
    }
    types += QStringLiteral("</Types>");
    book += QStringLiteral("</sheets></workbook>");
    bookRelations += QStringLiteral("</Relationships>");
    const QString rootRelations = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/"
        "officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");

    files.insert(files.begin(),
                 {{QStringLiteral("[Content_Types].xml"), types.toUtf8()},
                  {QStringLiteral("_rels/.rels"), rootRelations.toUtf8()},
                  {QStringLiteral("xl/workbook.xml"), book.toUtf8()},
                  {QStringLiteral("xl/_rels/workbook.xml.rels"), bookRelations.toUtf8()}});
    return zip(files);
}

Status write(const Session& session, const QString& path)
{
    const auto bytes = workbook(session);
    return writeFileAtomically(
        path, std::string_view{bytes.constData(), static_cast<std::size_t>(bytes.size())});
}

} // namespace peakemi::reporting::xlsx
