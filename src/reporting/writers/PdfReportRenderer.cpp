#include <peakemi/core/CisprBands.h>
#include <peakemi/core/Comparison.h>
#include <peakemi/core/Disclaimer.h>
#include <peakemi/core/Logging.h>
#include <peakemi/core/NoiseFloor.h>
#include <peakemi/core/Time.h>
#include <peakemi/reporting/NearFieldRender.h>
#include <peakemi/reporting/PdfReportRenderer.h>
#include <peakemi/reporting/SetupDiagram.h>
#include <peakemi/reporting/SetupSheetRenderer.h>

#include <QColor>
#include <QDateTime>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRectF>
#include <QStringList>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace peakemi::reporting {
namespace {

constexpr int Resolution = 300; // dots per inch
constexpr double MarginMm = 15.0;
constexpr double LineHeightMm = 5.0;
constexpr double SmallLineHeightMm = 4.2;

[[nodiscard]] int toDots(double millimetres)
{
    return static_cast<int>(std::lround(millimetres / 25.4 * Resolution));
}

[[nodiscard]] QColor verdictColour(Verdict verdict)
{
    switch (verdict) {
        case Verdict::Pass:
            return QColor{0xE6, 0xF4, 0xEA};
        case Verdict::Marginal:
            return QColor{0xFE, 0xF7, 0xE0};
        case Verdict::Fail:
            return QColor{0xFC, 0xE8, 0xE6};
        case Verdict::Unknown:
            break;
    }
    return QColor{0xF5, 0xF5, 0xF5};
}

[[nodiscard]] QString qs(std::string_view text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

[[nodiscard]] QString number(double value, int precision = 2)
{
    return std::isfinite(value) ? QString::number(value, 'f', precision) : QStringLiteral("--");
}

/// Sequential page layout: a cursor that knows how to start a new page.
class PageCursor
{
public:
    PageCursor(QPainter& painter, QPdfWriter& writer)
        : m_painter{painter}
        , m_writer{writer}
        , m_left{toDots(MarginMm)}
        , m_right{writer.width() - toDots(MarginMm)}
        , m_bottom{writer.height() - toDots(MarginMm + 8.0)}
        , m_y{toDots(MarginMm)}
    {}

    [[nodiscard]] int left() const { return m_left; }

    [[nodiscard]] int right() const { return m_right; }

    [[nodiscard]] int width() const { return m_right - m_left; }

    [[nodiscard]] int y() const { return m_y; }

    void advance(double millimetres) { m_y += toDots(millimetres); }

    void ensure(double millimetresNeeded)
    {
        if (m_y + toDots(millimetresNeeded) > m_bottom) {
            newPage();
        }
    }

    void newPage()
    {
        m_writer.newPage();
        m_y = toDots(MarginMm);
        ++m_pageNumber;
    }

    [[nodiscard]] int pageNumber() const { return m_pageNumber; }

    void text(const QString& value, const QFont& font, double lineHeightMm = LineHeightMm)
    {
        ensure(lineHeightMm);
        m_painter.setFont(font);
        const QRectF box{static_cast<double>(m_left),
                         static_cast<double>(m_y),
                         static_cast<double>(width()),
                         static_cast<double>(toDots(lineHeightMm))};
        m_painter.drawText(box, Qt::AlignLeft | Qt::AlignVCenter, value);
        advance(lineHeightMm);
    }

    /// Word-wrapped paragraph; returns the height it consumed.
    void paragraph(const QString& value, const QFont& font)
    {
        m_painter.setFont(font);
        const QRectF available{static_cast<double>(m_left),
                               static_cast<double>(m_y),
                               static_cast<double>(width()),
                               static_cast<double>(m_bottom - m_y)};
        const QRectF needed =
            m_painter.boundingRect(available, Qt::AlignLeft | Qt::TextWordWrap, value);
        if (needed.height() > available.height()) {
            newPage();
        }
        const QRectF box{static_cast<double>(m_left),
                         static_cast<double>(m_y),
                         static_cast<double>(width()),
                         static_cast<double>(m_bottom - m_y)};
        const QRectF drawn = m_painter.boundingRect(box, Qt::AlignLeft | Qt::TextWordWrap, value);
        m_painter.drawText(box, Qt::AlignLeft | Qt::TextWordWrap, value);
        m_y += static_cast<int>(drawn.height());
        advance(2.0);
    }

private:
    QPainter& m_painter;
    QPdfWriter& m_writer;
    int m_left;
    int m_right;
    int m_bottom;
    int m_y;
    int m_pageNumber{1};
};

void drawKeyValue(QPainter& painter,
                  PageCursor& cursor,
                  const QFont& keyFont,
                  const QFont& valueFont,
                  const QString& key,
                  const QString& value)
{
    cursor.ensure(LineHeightMm);
    const int keyWidth = cursor.width() / 4;
    painter.setFont(keyFont);
    painter.drawText(QRectF{static_cast<double>(cursor.left()),
                            static_cast<double>(cursor.y()),
                            static_cast<double>(keyWidth),
                            static_cast<double>(toDots(LineHeightMm))},
                     Qt::AlignLeft | Qt::AlignVCenter,
                     key);
    painter.setFont(valueFont);
    painter.drawText(QRectF{static_cast<double>(cursor.left() + keyWidth),
                            static_cast<double>(cursor.y()),
                            static_cast<double>(cursor.width() - keyWidth),
                            static_cast<double>(toDots(LineHeightMm))},
                     Qt::AlignLeft | Qt::AlignVCenter,
                     value);
    cursor.advance(LineHeightMm);
}

} // namespace

Status PdfReportRenderer::render(const Session& session,
                                 const ReportTemplate& reportTemplate,
                                 const QString& path)
{
    QPdfWriter writer{path};
    writer.setPageSize(QPageSize{QPageSize::A4});
    writer.setResolution(Resolution);
    writer.setTitle(qs(reportTemplate.title));
    writer.setCreator(
        QStringLiteral("PeakEmi %1").arg(QString::fromStdString(session.meta.applicationVersion)));

    QPainter painter;
    if (!painter.begin(&writer)) {
        return fail(ErrorCode::IoFailure, "cannot write the PDF to " + path.toStdString());
    }

    QFont titleFont = painter.font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    QFont headingFont = painter.font();
    headingFont.setPointSize(12);
    headingFont.setBold(true);
    QFont bodyFont = painter.font();
    bodyFont.setPointSize(9);
    QFont keyFont = bodyFont;
    keyFont.setBold(true);
    QFont tableFont = painter.font();
    tableFont.setPointSize(8);
    QFont smallFont = painter.font();
    smallFont.setPointSize(7);

    PageCursor cursor{painter, writer};

    // --- Title block --------------------------------------------------------
    if (!reportTemplate.logoPath.empty()) {
        const QImage logo{QString::fromStdString(reportTemplate.logoPath)};
        if (!logo.isNull()) {
            const int height = toDots(15.0);
            const QImage scaled = logo.scaledToHeight(height, Qt::SmoothTransformation);
            painter.drawImage(QPoint{cursor.left(), cursor.y()}, scaled);
            cursor.advance(18.0);
        }
    }
    cursor.text(qs(reportTemplate.title), titleFont, 9.0);
    if (!reportTemplate.companyName.empty()) {
        cursor.text(QString::fromStdString(reportTemplate.companyName), headingFont);
    }
    if (!reportTemplate.address.empty()) {
        cursor.text(QString::fromStdString(reportTemplate.address), bodyFont);
    }
    cursor.advance(3.0);

    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Equipment under test"),
                 QString::fromStdString(session.meta.eutName));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Serial number"),
                 QString::fromStdString(session.meta.eutSerial));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Operating mode"),
                 QString::fromStdString(session.meta.eutOperatingMode));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Test setup"),
                 QString::fromStdString(session.meta.testSetup));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Operator"),
                 QString::fromStdString(session.meta.operatorName));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Run identifier"),
                 QString::fromStdString(session.meta.runId));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Date"),
                 QString::fromStdString(toIso8601(session.meta.createdAt)));
    drawKeyValue(
        painter,
        cursor,
        keyFont,
        bodyFont,
        QObject::tr("Application"),
        QStringLiteral("PeakEmi %1").arg(QString::fromStdString(session.meta.applicationVersion)));
    if (!session.results.empty()) {
        drawKeyValue(painter,
                     cursor,
                     keyFont,
                     bodyFont,
                     QObject::tr("Overall result"),
                     qs(verdictKey(session.overallVerdict())).toUpper());
    }
    if (session.benchCheck) {
        const auto& check = *session.benchCheck;
        const auto* worst = check.worst();
        drawKeyValue(
            painter,
            cursor,
            keyFont,
            bodyFont,
            QObject::tr("Bench check"),
            worst == nullptr
                ? QObject::tr("no reference line was found")
                : QObject::tr("%1: %2 lines of the reference source within ±%3 dB at worst "
                              "%4%5 dB at %6 MHz")
                      .arg(check.passed() ? QObject::tr("passed") : QObject::tr("FAILED"))
                      .arg(check.lines.size())
                      .arg(check.toleranceDb, 0, 'f', 1)
                      .arg(worst->deviationDb() >= 0.0 ? QStringLiteral("+") : QString{})
                      .arg(worst->deviationDb(), 0, 'f', 1)
                      .arg(toMegahertz(worst->frequency), 0, 'f', 3));
    }
    for (const auto& warning : session.warnings) {
        drawKeyValue(painter,
                     cursor,
                     keyFont,
                     bodyFont,
                     QObject::tr("Warning"),
                     QString::fromStdString(warning));
    }
    if (session.config.labUncertaintyDb) {
        const bool added = std::ranges::any_of(session.results, [](const MeasurementPoint& point) {
            return point.uncertaintyAllowanceDb > 0.0;
        });
        drawKeyValue(
            painter,
            cursor,
            keyFont,
            bodyFont,
            QObject::tr("Measurement uncertainty"),
            added ? QObject::tr("U_lab %1 dB (k = 2), above U_cispr: the margins and verdicts "
                                "include the difference, as CISPR 16-4-2 requires")
                        .arg(*session.config.labUncertaintyDb, 0, 'f', 1)
                  : QObject::tr("U_lab %1 dB (k = 2), within U_cispr: readings judged as "
                                "measured")
                        .arg(*session.config.labUncertaintyDb, 0, 'f', 1));
    }
    if (session.noiseFloor) {
        const auto check = checkNoiseFloor(*session.noiseFloor, session.config.limits);
        if (check.valid) {
            drawKeyValue(painter,
                         cursor,
                         keyFont,
                         bodyFont,
                         QObject::tr("Noise floor"),
                         QObject::tr("%1 dB under the limit at worst, at %2 MHz%3")
                             .arg(check.worstMarginDb, 0, 'f', 1)
                             .arg(toMegahertz(check.worstFrequency), 0, 'f', 3)
                             .arg(check.sufficient() ? QString{}
                                                     : QObject::tr(" -- less than %1 dB in places")
                                                           .arg(RequiredNoiseMarginDb, 0, 'f', 0)));
        }
    }
    cursor.advance(4.0);

    if (!reportTemplate.introduction.empty()) {
        cursor.paragraph(QString::fromStdString(reportTemplate.introduction), bodyFont);
    }

    // --- Disclaimer (CON-1), never optional --------------------------------
    cursor.advance(2.0);
    cursor.text(QObject::tr("Compliance notice"), headingFont);
    cursor.paragraph(qs(ComplianceDisclaimer), bodyFont);

    // --- Test configuration -------------------------------------------------
    cursor.advance(3.0);
    cursor.text(QObject::tr("Test configuration"), headingFont);
    const auto& config = session.config;
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Scan span"),
                 QStringLiteral("%1 MHz - %2 MHz")
                     .arg(number(toMegahertz(config.span.start), 4),
                          number(toMegahertz(config.span.stop), 4)));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Phase 1 detector"),
                 qs(detectorKey(config.phase1Detector)));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Phase 2 detector"),
                 qs(detectorKey(config.verificationDetector)));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Dwell time"),
                 QStringLiteral("%1 ms").arg(config.dwellTime.count()));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Peak threshold"),
                 QStringLiteral("%1 dB to limit").arg(number(config.peaks.marginThresholdDb, 1)));
    drawKeyValue(painter,
                 cursor,
                 keyFont,
                 bodyFont,
                 QObject::tr("Marginal threshold"),
                 QStringLiteral("%1 dB").arg(number(config.marginalThresholdDb, 1)));
    for (const auto& limit : config.limits) {
        drawKeyValue(painter,
                     cursor,
                     keyFont,
                     bodyFont,
                     QObject::tr("Limit line"),
                     QStringLiteral("%1 (%2)").arg(QString::fromStdString(limit.name),
                                                   QString::fromStdString(limit.standard)));
    }

    // --- Test set-up ----------------------------------------------------------
    if (session.setup) {
        const auto& setup = *session.setup;
        cursor.advance(3.0);
        // A diagram pixel to a fifth of a millimetre keeps its text legible;
        // a wide chain is shrunk to the page.
        const SetupDiagram diagram{setup, false};
        const int width = std::min(cursor.width(), toDots(diagram.size().width() * 0.2));
        const QImage image = diagram.toImage(2.0, DiagramColours::forPrint())
                                 .scaledToWidth(width, Qt::SmoothTransformation);
        const double heightMm = static_cast<double>(image.height()) / Resolution * 25.4;
        cursor.ensure(2.0 * LineHeightMm + heightMm);
        cursor.text(QObject::tr("Test set-up: %1").arg(qs(setup.name)), headingFont);
        cursor.text(qs(setupMethodName(setup.method)), bodyFont);
        painter.drawImage(QPoint{cursor.left(), cursor.y()}, image);
        cursor.advance(heightMm + 2.0);
        // Judged on the day of the measurement, not of the report.
        const TimePoint measured = session.meta.createdAt == TimePoint{}
                                       ? std::chrono::system_clock::now()
                                       : session.meta.createdAt;
        for (const auto& device : setup.devices) {
            if (!device.inUse) {
                continue;
            }
            const auto& item = device.equipment;
            QStringList parts;
            parts << (item.model.empty() ? QObject::tr("model not recorded") : qs(item.model));
            if (!item.serial.empty()) {
                parts << QObject::tr("S/N %1").arg(qs(item.serial));
            }
            if (!item.calibrationDue.empty()) {
                parts << (item.calibrationExpired(measured)
                              ? QObject::tr("calibration EXPIRED (due %1)")
                              : QObject::tr("calibration due %1"))
                             .arg(qs(item.calibrationDue));
            }
            if (device.correction) {
                parts << QStringLiteral("%1 %2").arg(correctionKindName(device.correction->kind),
                                                     describeCorrection(*device.correction));
            }
            drawKeyValue(painter,
                         cursor,
                         keyFont,
                         bodyFont,
                         qs(item.role),
                         parts.join(QStringLiteral(", ")));
        }
    }

    // --- Plot ---------------------------------------------------------------
    if (reportTemplate.includeTracePlot && !m_plot.isNull()) {
        cursor.advance(3.0);
        const QImage scaled = m_plot.scaledToWidth(cursor.width(), Qt::SmoothTransformation);
        // The heading goes over to the next page with its plot.
        cursor.ensure(LineHeightMm + static_cast<double>(scaled.height()) / Resolution * 25.4);
        cursor.text(QObject::tr("Spectrum"), headingFont);
        painter.drawImage(QPoint{cursor.left(), cursor.y()}, scaled);
        cursor.advance(static_cast<double>(scaled.height()) / Resolution * 25.4 + 3.0);
    }

    // --- The markers on the graph ----------------------------------------------
    if (!session.markers.empty()) {
        cursor.advance(3.0);
        cursor.ensure(LineHeightMm + SmallLineHeightMm * 2);
        cursor.text(QObject::tr("Markers"), headingFont);
        const QString unit = session.traces.empty()
                                 ? qs(amplitudeUnitKey(AmplitudeUnit::dBuV))
                                 : qs(amplitudeUnitKey(session.traces.back().unit));
        // Which trace each marker reads: the measurement, or one measured
        // before it, a reference.
        const std::array<double, 6> markerWeights{0.08, 0.18, 0.14, 0.12, 0.10, 0.38};
        const auto markerRow = [&](const std::array<QString, 6>& cells,
                                   const QColor& background,
                                   const QFont& font,
                                   const QColor& swatch = QColor{}) {
            cursor.ensure(SmallLineHeightMm);
            const int rowHeight = toDots(SmallLineHeightMm);
            int x = cursor.left();
            painter.setFont(font);
            for (std::size_t i = 0; i < cells.size(); ++i) {
                const int cellWidth = static_cast<int>(markerWeights[i] * cursor.width());
                const QRectF cell{static_cast<double>(x),
                                  static_cast<double>(cursor.y()),
                                  static_cast<double>(cellWidth),
                                  static_cast<double>(rowHeight)};
                painter.fillRect(cell, background);
                painter.setPen(QColor{0xCC, 0xCC, 0xCC});
                painter.drawRect(cell);
                painter.setPen(Qt::black);
                QRectF inner = cell.adjusted(toDots(1.0), 0, -toDots(1.0), 0);
                // The marker's colour, as on the graph, before its name.
                if (i == 0 && swatch.isValid()) {
                    const double side = rowHeight * 0.5;
                    painter.fillRect(
                        QRectF{inner.left(), inner.center().y() - side / 2.0, side, side}, swatch);
                    inner.setLeft(inner.left() + side + toDots(1.0));
                }
                painter.drawText(inner,
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QFontMetrics{font, painter.device()}.elidedText(
                                     cells[i], Qt::ElideRight, static_cast<int>(inner.width())));
                x += cellWidth;
            }
            cursor.advance(SmallLineHeightMm);
        };
        markerRow({QObject::tr("Marker"),
                   QObject::tr("Trace"),
                   QObject::tr("Frequency [MHz]"),
                   QObject::tr("Level [%1]").arg(unit),
                   QObject::tr("Margin [dB]"),
                   QObject::tr("Note")},
                  QColor{0xEE, 0xEE, 0xEE},
                  keyFont);
        for (const auto& marker : session.markers) {
            std::optional<double> margin;
            if (std::isfinite(marker.level)) {
                for (const auto& limit : session.config.limits) {
                    if (limit.covers(marker.frequency)) {
                        const double here = limit.evaluateAt(marker.frequency) - marker.level;
                        margin = margin ? std::min(*margin, here) : here;
                    }
                }
            }
            markerRow({QStringLiteral("M%1").arg(marker.number),
                       marker.trace.empty() ? QObject::tr("Measurement")
                                            : QString::fromStdString(marker.trace),
                       number(toMegahertz(marker.frequency), 4),
                       std::isfinite(marker.level) ? number(marker.level) : QStringLiteral("–"),
                       margin ? number(*margin, 1) : QStringLiteral("–"),
                       QString::fromStdString(marker.note)},
                      margin && *margin < 0.0 ? QColor{0xFF, 0xE0, 0xE0} : QColor{Qt::white},
                      tableFont,
                      QColor::fromString(QString::fromStdString(marker.colour)));
        }
    }

    // --- The near-field map -----------------------------------------------------
    if (session.nearField && !session.nearField->spots.empty()) {
        const auto& map = *session.nearField;
        const QImage image = renderNearFieldMap(map, cursor.width());
        cursor.advance(3.0);
        cursor.ensure(LineHeightMm + static_cast<double>(image.height()) / Resolution * 25.4);
        cursor.text(QObject::tr("Near-field map, %1 – %2 MHz")
                        .arg(toMegahertz(map.band.start), 0, 'g', 6)
                        .arg(toMegahertz(map.band.stop), 0, 'g', 6),
                    headingFont);
        painter.drawImage(QPoint{cursor.left(), cursor.y()}, image);
        cursor.advance(static_cast<double>(image.height()) / Resolution * 25.4 + 3.0);
    }

    // --- The analyzer's own screens ------------------------------------------
    for (const auto& screen : session.screens) {
        QImage image;
        if (!image.loadFromData(reinterpret_cast<const uchar*>(screen.image.data()),
                                static_cast<int>(screen.image.size())))
        {
            continue;
        }
        // At most two thirds of the width: an analyzer's screen is small.
        const QImage scaled = image.scaledToWidth(cursor.width() * 2 / 3, Qt::SmoothTransformation);
        cursor.advance(3.0);
        cursor.ensure(LineHeightMm + static_cast<double>(scaled.height()) / Resolution * 25.4);
        cursor.text(QString::fromStdString(screen.title), headingFont);
        painter.drawImage(QPoint{cursor.left(), cursor.y()}, scaled);
        cursor.advance(static_cast<double>(scaled.height()) / Resolution * 25.4 + 3.0);
    }

    // --- Result table -------------------------------------------------------
    cursor.advance(3.0);
    cursor.text(QObject::tr("Verified measurement points"), headingFont);

    const std::array<QString, 7> headers{QObject::tr("Frequency [MHz]"),
                                         QObject::tr("Level"),
                                         QObject::tr("Unit"),
                                         QObject::tr("Limit"),
                                         QObject::tr("Margin [dB]"),
                                         QObject::tr("Detector"),
                                         QObject::tr("Verdict")};
    const std::array<double, 7> weights{0.20, 0.14, 0.10, 0.13, 0.15, 0.14, 0.14};

    const auto drawRow =
        [&](const std::array<QString, 7>& cells, const QColor& background, const QFont& font) {
            cursor.ensure(SmallLineHeightMm);
            const int rowHeight = toDots(SmallLineHeightMm);
            int x = cursor.left();
            painter.setFont(font);
            for (std::size_t i = 0; i < cells.size(); ++i) {
                const int cellWidth = static_cast<int>(weights[i] * cursor.width());
                const QRectF cell{static_cast<double>(x),
                                  static_cast<double>(cursor.y()),
                                  static_cast<double>(cellWidth),
                                  static_cast<double>(rowHeight)};
                painter.fillRect(cell, background);
                painter.setPen(QColor{0xCC, 0xCC, 0xCC});
                painter.drawRect(cell);
                painter.setPen(Qt::black);
                painter.drawText(cell.adjusted(toDots(1.0), 0, -toDots(1.0), 0),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 cells[i]);
                x += cellWidth;
            }
            cursor.advance(SmallLineHeightMm);
        };

    drawRow(headers, QColor{0xEE, 0xEE, 0xEE}, keyFont);
    if (session.results.empty()) {
        cursor.text(QObject::tr("No Phase 2 measurements were recorded."), bodyFont);
    }
    for (const auto& point : session.results) {
        drawRow({number(toMegahertz(point.frequency), 4),
                 number(point.correctedAmplitude),
                 qs(amplitudeUnitKey(point.unit)),
                 number(point.limitValue),
                 number(point.marginDb, 1),
                 qs(detectorKey(point.detector)),
                 (point.ambient
                      ? QObject::tr("%1 (ambient)").arg(qs(verdictKey(point.verdict)).toUpper())
                      : qs(verdictKey(point.verdict)).toUpper()) +
                     (point.position.empty()
                          ? QString{}
                          : QStringLiteral(" · %1").arg(QString::fromStdString(point.position)))},
                verdictColour(point.verdict),
                tableFont);
    }

    // --- Before and after ---------------------------------------------------
    if (session.before && !session.results.empty()) {
        cursor.advance(3.0);
        cursor.text(
            QObject::tr("Compared with %1").arg(QString::fromStdString(session.before->name)),
            headingFont);
        const std::array<QString, 7> compareHeaders{QObject::tr("Frequency [MHz]"),
                                                    QObject::tr("Detector"),
                                                    QObject::tr("Before"),
                                                    QObject::tr("After"),
                                                    QObject::tr("Change [dB]"),
                                                    QObject::tr("Margin after"),
                                                    QObject::tr("Verdict after")};
        drawRow(compareHeaders, QColor{0xEE, 0xEE, 0xEE}, keyFont);
        for (const auto& entry : compareResults(session.before->results, session.results)) {
            const auto change = entry.changeDb();
            drawRow({number(toMegahertz(entry.frequency), 4),
                     qs(detectorKey(entry.detector)),
                     entry.before ? number(entry.before->correctedAmplitude) : QStringLiteral("—"),
                     entry.after ? number(entry.after->correctedAmplitude) : QStringLiteral("—"),
                     change ? QStringLiteral("%1%2")
                                  .arg(*change > 0.0 ? QStringLiteral("+") : QString{})
                                  .arg(*change, 0, 'f', 1)
                            : (entry.after ? QObject::tr("new") : QObject::tr("gone")),
                     entry.after ? number(entry.after->marginDb, 1) : QStringLiteral("—"),
                     entry.after ? qs(verdictKey(entry.after->verdict)).toUpper()
                                 : QStringLiteral("—")},
                    entry.after ? verdictColour(entry.after->verdict) : QColor{Qt::white},
                    tableFont);
        }
    }

    // --- Known emissions -----------------------------------------------------------
    {
        std::vector<const MeasurementPoint*> known;
        for (const auto& point : session.results) {
            if (!point.knownAs.empty()) {
                known.push_back(&point);
            }
        }
        if (!known.empty()) {
            cursor.advance(3.0);
            cursor.text(QObject::tr("Known emissions"), headingFont);
            const std::array<QString, 7> knownHeaders{QObject::tr("Frequency [MHz]"),
                                                      QObject::tr("Known as"),
                                                      QString{},
                                                      QString{},
                                                      QObject::tr("Margin [dB]"),
                                                      QObject::tr("Detector"),
                                                      QObject::tr("Verdict")};
            drawRow(knownHeaders, QColor{0xEE, 0xEE, 0xEE}, keyFont);
            for (const auto* point : known) {
                drawRow({number(toMegahertz(point->frequency), 4),
                         QString::fromStdString(point->knownAs),
                         QString{},
                         QString{},
                         number(point->marginDb, 1),
                         qs(detectorKey(point->detector)),
                         qs(verdictKey(point->verdict)).toUpper()},
                        verdictColour(point->verdict),
                        tableFont);
            }
        }
    }

    // --- Caught intermittent emissions ---------------------------------------------
    if (!session.catches.empty()) {
        cursor.advance(3.0);
        cursor.text(QObject::tr("Caught intermittent emissions"), headingFont);
        const std::array<QString, 7> catchHeaders{QObject::tr("Time"),
                                                  QObject::tr("What"),
                                                  QObject::tr("Frequency [MHz]"),
                                                  QObject::tr("Level"),
                                                  QObject::tr("Margin [dB]"),
                                                  QObject::tr("Above usual [dB]"),
                                                  QString{}};
        drawRow(catchHeaders, QColor{0xEE, 0xEE, 0xEE}, keyFont);
        for (const auto& caught : session.catches) {
            const auto when = QDateTime::fromSecsSinceEpoch(
                std::chrono::duration_cast<std::chrono::seconds>(caught.at.time_since_epoch())
                    .count());
            const bool over = caught.reason == CatchReason::OverLimit;
            drawRow({when.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                     over ? QObject::tr("over the limit") : QObject::tr("above the usual"),
                     number(toMegahertz(caught.frequency), 3),
                     number(caught.level, 1),
                     caught.marginDb ? number(*caught.marginDb, 1) : QStringLiteral("—"),
                     number(caught.riseDb, 1),
                     QString{}},
                    over ? verdictColour(Verdict::Fail) : QColor{Qt::white},
                    tableFont);
        }
    }

    // --- Fixes tried -------------------------------------------------------------
    if (!session.fixes.empty()) {
        cursor.advance(3.0);
        cursor.text(QObject::tr("Fixes tried"), headingFont);
        const auto marginOf = [](const std::optional<FixOutcome>& outcome) {
            return outcome ? QObject::tr("%1 dB at %2 MHz")
                                 .arg(number(outcome->worstMarginDb, 1))
                                 .arg(number(toMegahertz(outcome->worstFrequency), 3))
                           : QStringLiteral("—");
        };
        const std::array<QString, 7> fixHeaders{QObject::tr("#"),
                                                QObject::tr("Fix"),
                                                QObject::tr("Worst margin before"),
                                                QObject::tr("After"),
                                                QObject::tr("Gained [dB]"),
                                                QObject::tr("Fail / marginal"),
                                                QObject::tr("Photo")};
        drawRow(fixHeaders, QColor{0xEE, 0xEE, 0xEE}, keyFont);
        for (std::size_t i = 0; i < session.fixes.size(); ++i) {
            const auto& fix = session.fixes[i];
            const auto gain = fix.gainDb();
            const QColor colour = !gain          ? QColor{Qt::white}
                                  : *gain > 0.5  ? QColor{0xD5, 0xF5, 0xE3}
                                  : *gain < -0.5 ? QColor{0xFA, 0xDB, 0xD8}
                                                 : QColor{Qt::white};
            drawRow(
                {QString::number(i + 1),
                 QString::fromStdString(fix.what),
                 marginOf(fix.before),
                 fix.awaitingRun() ? QObject::tr("not measured") : marginOf(fix.after),
                 gain ? QStringLiteral("%1%2")
                            .arg(*gain > 0.0 ? QStringLiteral("+") : QString{})
                            .arg(*gain, 0, 'f', 1)
                      : QStringLiteral("—"),
                 fix.after
                     ? QStringLiteral("%1 / %2").arg(fix.after->failing).arg(fix.after->marginal)
                     : QStringLiteral("—"),
                 fix.photo.empty() ? QString{} : QObject::tr("below")},
                colour,
                tableFont);
        }
        // The notes and photos, fix by fix, under the table.
        for (std::size_t i = 0; i < session.fixes.size(); ++i) {
            const auto& fix = session.fixes[i];
            if (fix.note.empty() && fix.photo.empty()) {
                continue;
            }
            cursor.advance(2.0);
            cursor.text(QStringLiteral("%1. %2").arg(i + 1).arg(QString::fromStdString(fix.what)),
                        keyFont,
                        SmallLineHeightMm);
            if (!fix.note.empty()) {
                cursor.paragraph(QString::fromStdString(fix.note), smallFont);
            }
            QImage photo;
            if (!fix.photo.empty() &&
                photo.loadFromData(reinterpret_cast<const uchar*>(fix.photo.data()),
                                   static_cast<int>(fix.photo.size())))
            {
                const QImage scaled =
                    photo.scaledToWidth(cursor.width() / 2, Qt::SmoothTransformation);
                cursor.ensure(static_cast<double>(scaled.height()) / Resolution * 25.4);
                painter.drawImage(QPoint{cursor.left(), cursor.y()}, scaled);
                cursor.advance(static_cast<double>(scaled.height()) / Resolution * 25.4 + 2.0);
            }
        }
    }

    // --- Live observations ---------------------------------------------------------
    const auto timeText = [](TimePoint when) {
        return QDateTime::fromSecsSinceEpoch(
                   std::chrono::duration_cast<std::chrono::seconds>(when.time_since_epoch())
                       .count())
            .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    };
    if (!session.snapshots.empty()) {
        cursor.advance(3.0);
        cursor.text(QObject::tr("Live observations"), headingFont);
        for (std::size_t i = 0; i < session.snapshots.size(); ++i) {
            const auto& snapshot = session.snapshots[i];
            QImage image;
            const bool hasImage =
                !snapshot.image.empty() &&
                image.loadFromData(reinterpret_cast<const uchar*>(snapshot.image.data()),
                                   static_cast<int>(snapshot.image.size()));
            const QImage scaled =
                hasImage ? image.scaledToWidth(cursor.width() * 3 / 4, Qt::SmoothTransformation)
                         : QImage{};
            cursor.advance(2.0);
            // The heading goes over to the next page with its graph.
            cursor.ensure(SmallLineHeightMm * 2 +
                          static_cast<double>(scaled.height()) / Resolution * 25.4);
            const QString comment = snapshot.comment.empty()
                                        ? QObject::tr("(no comment)")
                                        : QString::fromStdString(snapshot.comment);
            cursor.text(
                QStringLiteral("%1. %2 -- %3").arg(i + 1).arg(timeText(snapshot.takenAt), comment),
                keyFont,
                SmallLineHeightMm);
            for (const auto& marker : snapshot.markers) {
                QString line = QStringLiteral("M%1  %2 MHz")
                                   .arg(marker.number)
                                   .arg(number(toMegahertz(marker.frequency), 4));
                if (!marker.trace.empty()) {
                    line += QObject::tr("  on %1").arg(QString::fromStdString(marker.trace));
                }
                if (std::isfinite(marker.level)) {
                    line += QStringLiteral("  %1 %2").arg(
                        number(marker.level, 1), qs(amplitudeUnitKey(snapshot.sweep.unit)));
                    std::optional<double> margin;
                    for (const auto& limit : session.config.limits) {
                        if (limit.covers(marker.frequency)) {
                            const double here = limit.evaluateAt(marker.frequency) - marker.level;
                            margin = margin ? std::min(*margin, here) : here;
                        }
                    }
                    if (margin) {
                        line += QObject::tr(", margin %1 dB").arg(number(*margin, 1));
                    }
                }
                if (!marker.note.empty()) {
                    line += QStringLiteral(" -- %1").arg(QString::fromStdString(marker.note));
                }
                cursor.text(line, smallFont, SmallLineHeightMm);
            }
            if (hasImage) {
                cursor.ensure(static_cast<double>(scaled.height()) / Resolution * 25.4);
                painter.drawImage(QPoint{cursor.left(), cursor.y()}, scaled);
                cursor.advance(static_cast<double>(scaled.height()) / Resolution * 25.4 + 2.0);
            }
        }
    }

    // --- Timeline ---------------------------------------------------------------------
    // What happened when: the observations, fixes and catches of a Live
    // session in one list, with the scans and screens around them.
    {
        std::vector<std::pair<TimePoint, QString>> events;
        const auto add = [&events](TimePoint when, QString what) {
            if (when != TimePoint{}) {
                events.emplace_back(when, std::move(what));
            }
        };
        for (const auto& snapshot : session.snapshots) {
            add(snapshot.takenAt,
                QObject::tr("Observation: %1")
                    .arg(snapshot.comment.empty() ? QObject::tr("(no comment)")
                                                  : QString::fromStdString(snapshot.comment)));
        }
        for (const auto& fix : session.fixes) {
            add(fix.loggedAt, QObject::tr("Fix tried: %1").arg(QString::fromStdString(fix.what)));
        }
        for (const auto& caught : session.catches) {
            add(caught.at,
                (caught.reason == CatchReason::OverLimit
                     ? QObject::tr("Caught: %1 MHz over the limit")
                     : QObject::tr("Caught: %1 MHz above its usual level"))
                    .arg(number(toMegahertz(caught.frequency), 3)));
        }
        const std::size_t live = events.size();
        if (live >= 2) {
            add(session.meta.createdAt, QObject::tr("Session started"));
            for (const auto& trace : session.traces) {
                add(trace.acquiredAt,
                    QObject::tr("Scan: %1")
                        .arg(trace.label.empty() ? QObject::tr("measurement")
                                                 : QString::fromStdString(trace.label)));
            }
            for (const auto& screen : session.screens) {
                add(screen.takenAt,
                    QObject::tr("Analyzer screen: %1").arg(QString::fromStdString(screen.title)));
            }
            if (session.benchCheck) {
                add(session.benchCheck->checkedAt, QObject::tr("Bench check"));
            }
            std::stable_sort(events.begin(), events.end(), [](const auto& a, const auto& b) {
                return a.first < b.first;
            });
            cursor.advance(3.0);
            cursor.text(QObject::tr("Timeline"), headingFont);
            for (const auto& [when, what] : events) {
                cursor.ensure(SmallLineHeightMm);
                cursor.text(QStringLiteral("%1   %2").arg(timeText(when), what),
                            tableFont,
                            SmallLineHeightMm);
            }
        }
    }

    // --- Corrections --------------------------------------------------------
    if (reportTemplate.includeCorrectionTables && !config.corrections.empty()) {
        cursor.advance(4.0);
        cursor.text(QObject::tr("Applied corrections"), headingFont);
        for (const auto& correction : config.corrections) {
            cursor.text(
                QStringLiteral("%1 - %2 (%3)")
                    .arg(QString::fromStdString(correction.name),
                         qs(correctionKindKey(correction.kind)),
                         correction.enabled ? QObject::tr("applied") : QObject::tr("disabled")),
                keyFont,
                SmallLineHeightMm);
            for (const auto& [frequency, value] : correction.points) {
                cursor.text(QStringLiteral("    %1 MHz: %2 dB")
                                .arg(number(toMegahertz(frequency), 4), number(value)),
                            smallFont,
                            SmallLineHeightMm);
            }
        }
    }

    // --- Notes --------------------------------------------------------------
    if (reportTemplate.includeNotes && !session.meta.notes.empty()) {
        cursor.advance(4.0);
        cursor.text(QObject::tr("Operator notes"), headingFont);
        cursor.paragraph(QString::fromStdString(session.meta.notes), bodyFont);
    }
    if (!reportTemplate.conclusion.empty()) {
        cursor.advance(3.0);
        cursor.paragraph(QString::fromStdString(reportTemplate.conclusion), bodyFont);
    }

    painter.end();
    qCInfo(lcReport) << "report written to" << path;
    return {};
}

} // namespace peakemi::reporting
