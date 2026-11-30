#include <peakemi/core/SessionSerializer.h>
#include <peakemi/ui/RunHistoryDialog.h>

#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace peakemi::ui {
namespace {

constexpr int PathRole = Qt::UserRole + 1;

[[nodiscard]] QDateTime dateTimeOf(TimePoint when)
{
    return QDateTime::fromMSecsSinceEpoch(
        std::chrono::duration_cast<std::chrono::milliseconds>(when.time_since_epoch()).count());
}

[[nodiscard]] QColor verdictColour(Verdict verdict)
{
    switch (verdict) {
        case Verdict::Fail:
            return QColor{0xC0, 0x39, 0x2B};
        case Verdict::Marginal:
            return QColor{0xE6, 0x7E, 0x22};
        case Verdict::Pass:
            return QColor{0x1E, 0x8E, 0x3E};
        case Verdict::Unknown:
            break;
    }
    return QColor{0x80, 0x80, 0x80};
}

/// The worst margin of each run, oldest on the left, with the limit at 0 dB.
class MarginTrend : public QWidget
{
public:
    explicit MarginTrend(QWidget* parent) : QWidget{parent}
    {
        setObjectName(QStringLiteral("marginTrend"));
        setMinimumHeight(150);
    }

    void setRuns(std::vector<RunSummary> runs)
    {
        m_runs = std::move(runs);
        update();
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.fillRect(rect(), palette().color(QPalette::Base));
        const QRectF area = QRectF{rect()}.adjusted(48.0, 12.0, -16.0, -26.0);
        std::vector<std::pair<int, double>> margins;
        for (int i = 0; i < static_cast<int>(m_runs.size()); ++i) {
            if (const auto& margin = m_runs[static_cast<std::size_t>(i)].worstMarginDb) {
                margins.emplace_back(i, *margin);
            }
        }
        painter.setPen(palette().color(QPalette::Text));
        if (margins.empty()) {
            painter.drawText(
                area, Qt::AlignCenter, tr("No run with a verdict yet for this equipment."));
            return;
        }
        double low = 0.0;
        double high = 0.0;
        for (const auto& [index, margin] : margins) {
            low = std::min(low, margin);
            high = std::max(high, margin);
        }
        low -= 3.0;
        high += 3.0;
        const auto toY = [&](double margin) {
            return area.bottom() - (margin - low) / (high - low) * area.height();
        };
        const auto count = std::max(1, static_cast<int>(m_runs.size()) - 1);
        const auto toX = [&](int index) {
            return m_runs.size() == 1 ? area.center().x()
                                      : area.left() + area.width() * index / count;
        };
        // The limit, and the margin's scale.
        painter.setPen(QPen{verdictColour(Verdict::Fail), 1.2, Qt::DashLine});
        painter.drawLine(QPointF{area.left(), toY(0.0)}, QPointF{area.right(), toY(0.0)});
        painter.setPen(palette().color(QPalette::Text));
        for (const double margin : {low + 3.0, 0.0, high - 3.0}) {
            painter.drawText(QRectF{0.0, toY(margin) - 8.0, area.left() - 6.0, 16.0},
                             Qt::AlignRight | Qt::AlignVCenter,
                             tr("%1 dB").arg(margin, 0, 'f', 0));
        }
        // The runs, joined in order.
        QPolygonF line;
        for (const auto& [index, margin] : margins) {
            line << QPointF{toX(index), toY(margin)};
        }
        painter.setPen(QPen{palette().color(QPalette::Highlight), 1.6});
        painter.drawPolyline(line);
        for (const auto& [index, margin] : margins) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(verdictColour(m_runs[static_cast<std::size_t>(index)].verdict));
            painter.drawEllipse(QPointF{toX(index), toY(margin)}, 4.5, 4.5);
        }
        painter.setPen(palette().color(QPalette::Text));
        const QLocale locale;
        painter.drawText(
            QPointF{area.left(), area.bottom() + 18.0},
            locale.toString(dateTimeOf(m_runs.front().when).date(), QLocale::ShortFormat));
        const auto last =
            locale.toString(dateTimeOf(m_runs.back().when).date(), QLocale::ShortFormat);
        painter.drawText(
            QPointF{area.right() - fontMetrics().horizontalAdvance(last), area.bottom() + 18.0},
            last);
    }

private:
    std::vector<RunSummary> m_runs;
};

} // namespace

RunSummary summarize(const Session& session, const QString& path)
{
    RunSummary summary;
    summary.path = path;
    summary.equipment = QString::fromStdString(session.meta.eutName).trimmed();
    if (summary.equipment.isEmpty()) {
        summary.equipment = QObject::tr("(unnamed equipment)");
    }
    if (!session.meta.eutSerial.empty()) {
        summary.equipment +=
            QStringLiteral(" · %1").arg(QString::fromStdString(session.meta.eutSerial));
    }
    summary.position = QString::fromStdString(session.meta.position);
    QStringList limits;
    for (const auto& limit : session.config.limits) {
        limits << QString::fromStdString(limit.name);
    }
    summary.limits = limits.join(QStringLiteral(", "));
    summary.when = session.meta.createdAt;
    summary.points = static_cast<int>(session.results.size());
    for (const auto& point : session.results) {
        if (std::isfinite(point.marginDb) &&
            (!summary.worstMarginDb || point.marginDb < *summary.worstMarginDb))
        {
            summary.worstMarginDb = point.marginDb;
            summary.worstFrequency = point.frequency;
        }
    }
    summary.verdict = session.overallVerdict();
    return summary;
}

QStringList RunHistoryDialog::folders(const QString& extra)
{
    auto list = QSettings{}.value(QStringLiteral("history/folders")).toStringList();
    if (!extra.isEmpty() && !list.contains(extra)) {
        list.prepend(extra);
    }
    return list;
}

void RunHistoryDialog::rememberFolder(const QString& folder)
{
    if (folder.isEmpty()) {
        return;
    }
    auto list = QSettings{}.value(QStringLiteral("history/folders")).toStringList();
    if (!list.contains(folder)) {
        list << folder;
        QSettings{}.setValue(QStringLiteral("history/folders"), list);
    }
}

RunHistoryDialog::RunHistoryDialog(QStringList folders, QWidget* parent)
    : QDialog{parent}
    , m_folders{std::move(folders)}
{
    setObjectName(QStringLiteral("runHistoryDialog"));
    setWindowTitle(tr("Run history"));
    resize(900, 620);
    auto* layout = new QVBoxLayout{this};

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel{tr("Equipment under test"), this});
    m_equipment = new QComboBox{this};
    m_equipment->setObjectName(QStringLiteral("historyEquipment"));
    m_equipment->setMinimumContentsLength(30);
    top->addWidget(m_equipment, 1);
    auto* addFolder = new QPushButton{tr("Add folder…"), this};
    addFolder->setToolTip(tr("Also read the sessions saved in another folder"));
    top->addWidget(addFolder);
    layout->addLayout(top);

    auto* trend = new MarginTrend{this};
    m_trend = trend;
    layout->addWidget(trend);

    m_table = new QTableWidget{0, 8, this};
    m_table->setObjectName(QStringLiteral("historyTable"));
    m_table->setHorizontalHeaderLabels({tr("Measured"),
                                        tr("Equipment"),
                                        tr("Position"),
                                        tr("Limits"),
                                        tr("Points"),
                                        tr("Worst margin dB"),
                                        tr("At MHz"),
                                        tr("Verdict")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(true);
    layout->addWidget(m_table, 1);

    m_summary = new QLabel{this};
    layout->addWidget(m_summary);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    auto* open = buttons->addButton(tr("Open"), QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);

    connect(m_equipment, &QComboBox::currentIndexChanged, this, &RunHistoryDialog::showRuns);
    connect(addFolder, &QPushButton::clicked, this, [this] {
        const auto folder = QFileDialog::getExistingDirectory(this, tr("Sessions folder"));
        if (folder.isEmpty()) {
            return;
        }
        rememberFolder(folder);
        if (!m_folders.contains(folder)) {
            m_folders << folder;
        }
        reload();
    });
    const auto openSelected = [this] {
        const int row = m_table->currentRow();
        if (row < 0) {
            return;
        }
        emit openRequested(m_table->item(row, 0)->data(PathRole).toString());
        accept();
    };
    connect(m_table, &QTableWidget::cellDoubleClicked, this, openSelected);
    connect(open, &QPushButton::clicked, this, openSelected);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    reload();
}

void RunHistoryDialog::reload()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_runs.clear();
    std::set<QString> seen;
    for (const auto& folder : std::as_const(m_folders)) {
        const QDir directory{folder};
        for (const auto& file :
             directory.entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Time))
        {
            const auto path = file.absoluteFilePath();
            if (!seen.insert(path).second) {
                continue;
            }
            // Anything that is not a PeakEmi session is passed over.
            if (auto session = SessionSerializer::load(path); session && !session->results.empty())
            {
                m_runs.push_back(summarize(*session, path));
            }
        }
    }
    std::ranges::sort(m_runs,
                      [](const RunSummary& a, const RunSummary& b) { return a.when < b.when; });
    QApplication::restoreOverrideCursor();

    // The equipment, the one measured last first.
    const auto previous = m_equipment->currentText();
    QStringList names;
    for (auto run = m_runs.rbegin(); run != m_runs.rend(); ++run) {
        if (!names.contains(run->equipment)) {
            names << run->equipment;
        }
    }
    const QSignalBlocker blocker{m_equipment};
    m_equipment->clear();
    m_equipment->addItems(names);
    m_equipment->addItem(tr("All equipment"));
    const int keep = m_equipment->findText(previous);
    m_equipment->setCurrentIndex(keep >= 0 ? keep : 0);
    showRuns();
}

std::vector<RunSummary> RunHistoryDialog::shownRuns() const
{
    const bool all = m_equipment->currentIndex() == m_equipment->count() - 1;
    std::vector<RunSummary> shown;
    for (const auto& run : m_runs) {
        if (all || run.equipment == m_equipment->currentText()) {
            shown.push_back(run);
        }
    }
    return shown;
}

void RunHistoryDialog::showRuns()
{
    const auto shown = shownRuns();
    static_cast<MarginTrend*>(m_trend)->setRuns(shown);
    m_table->setRowCount(static_cast<int>(shown.size()));
    const QLocale locale;
    // Newest at the top of the table.
    for (int row = 0; row < static_cast<int>(shown.size()); ++row) {
        const auto& run = shown[shown.size() - 1 - static_cast<std::size_t>(row)];
        const auto margin =
            run.worstMarginDb ? QString::number(*run.worstMarginDb, 'f', 1) : QStringLiteral("—");
        const auto at =
            run.worstMarginDb
                ? QString::number(static_cast<double>(run.worstFrequency.value()) / 1e6, 'f', 3)
                : QStringLiteral("—");
        const auto key = verdictKey(run.verdict);
        const QStringList cells{locale.toString(dateTimeOf(run.when), QLocale::ShortFormat),
                                run.equipment,
                                run.position,
                                run.limits,
                                QString::number(run.points),
                                margin,
                                at,
                                QString::fromUtf8(key.data(), static_cast<qsizetype>(key.size()))};
        for (int column = 0; column < cells.size(); ++column) {
            auto* item = new QTableWidgetItem{cells[column]};
            if (column == 0) {
                item->setData(PathRole, run.path);
                item->setToolTip(QDir::toNativeSeparators(run.path));
            }
            if (column == 7) {
                item->setForeground(verdictColour(run.verdict));
            }
            m_table->setItem(row, column, item);
        }
    }
    const auto first = shown.empty() ? std::nullopt : shown.front().worstMarginDb;
    const auto last = shown.empty() ? std::nullopt : shown.back().worstMarginDb;
    if (shown.size() >= 2 && first && last) {
        const double change = *last - *first;
        m_summary->setText(tr("%n run(s); the worst margin went from %1 dB to %2 dB (%3%4 dB).",
                              nullptr,
                              static_cast<int>(shown.size()))
                               .arg(*first, 0, 'f', 1)
                               .arg(*last, 0, 'f', 1)
                               .arg(change >= 0.0 ? QStringLiteral("+") : QString{})
                               .arg(change, 0, 'f', 1));
    } else {
        m_summary->setText(tr("%n run(s).", nullptr, static_cast<int>(shown.size())));
    }
}

} // namespace peakemi::ui
