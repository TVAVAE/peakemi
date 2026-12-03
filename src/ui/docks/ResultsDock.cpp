#include <peakemi/ui/ResultsDock.h>
#include <peakemi/ui/ResultsTableModel.h>

#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace peakemi::ui {

ResultsDock::ResultsDock(QWidget* parent) : QDockWidget{tr("Results"), parent}
{
    setObjectName(QStringLiteral("resultsDock"));

    auto* content = new QWidget{this};
    auto* layout = new QVBoxLayout{content};

    m_model = new ResultsTableModel{this};
    m_proxy = new QSortFilterProxyModel{this};
    m_proxy->setSourceModel(m_model);
    m_proxy->setSortRole(ResultsTableModel::SortRole);

    m_view = new QTableView{content};
    m_view->setModel(m_proxy);
    m_view->setObjectName(QStringLiteral("resultsView"));
    m_view->setSortingEnabled(true);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    // Several rows at once: they can be re-measured together.
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setAlternatingRowColors(true);
    m_view->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_view->verticalHeader()->setVisible(false);
    m_tabs = new QTabWidget{content};
    m_tabs->setObjectName(QStringLiteral("resultTabs"));
    m_tabs->addTab(m_view, tr("Verified measurements"));
    auto* comparisonPage = new QWidget{m_tabs};
    auto* comparisonLayout = new QVBoxLayout{comparisonPage};
    auto* explanation = new QLabel{tr("Max-hold prescan comparison. Δ = DUT on − DUT off; "
                                      "these increases are not verified detector measurements."),
                                   comparisonPage};
    explanation->setWordWrap(true);
    comparisonLayout->addWidget(explanation);
    m_comparison = new QTableWidget{0, 5, comparisonPage};
    m_comparison->setObjectName(QStringLiteral("dutComparisonResults"));
    m_comparison->setHorizontalHeaderLabels(
        {tr("Frequency (MHz)"), tr("DUT off"), tr("DUT on"), tr("Δ (dB)"), tr("Selection")});
    m_comparison->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_comparison->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_comparison->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_comparison->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_comparison->setAlternatingRowColors(true);
    comparisonLayout->addWidget(m_comparison, 1);
    m_measureComparison = new QPushButton{tr("Measure selected peaks"), comparisonPage};
    m_measureComparison->setObjectName(QStringLiteral("measureComparisonPeaks"));
    comparisonLayout->addWidget(m_measureComparison);
    m_tabs->addTab(comparisonPage, tr("DUT comparison"));
    m_tabs->setTabEnabled(1, false);
    connect(m_comparison,
            &QTableWidget::itemSelectionChanged,
            this,
            &ResultsDock::updateComparisonButton);
    connect(m_measureComparison, &QPushButton::clicked, this, [this] {
        std::vector<Hertz> frequencies;
        for (const auto& row : m_comparison->selectionModel()->selectedRows()) {
            frequencies.push_back(
                hertz(m_comparison->item(row.row(), 0)->data(Qt::UserRole).toLongLong()));
        }
        std::sort(frequencies.begin(), frequencies.end());
        if (!frequencies.empty())
            emit comparisonRemeasureRequested(std::move(frequencies));
    });
    layout->addWidget(m_tabs, 1);

    auto* footer = new QHBoxLayout;
    m_summary = new QLabel{tr("No results yet."), content};
    m_summary->setWordWrap(true);
    m_remeasure = new QPushButton{tr("Re-measure selected"), content};
    m_remeasure->setObjectName(QStringLiteral("remeasureSelected"));
    m_remeasure->setToolTip(tr("Measure the selected points again with the verification detector, "
                               "without a new scan -- e.g. after a change to the equipment under "
                               "test. The new values replace the old ones."));
    m_name = new QPushButton{tr("Name…"), content};
    m_name->setObjectName(QStringLiteral("nameEmission"));
    m_name->setToolTip(tr("Name the selected point's emission -- \"USB 480 MHz\", \"CPU clock "
                          "and its harmonics\" -- so every run from now on says what it is"));
    connect(m_name, &QPushButton::clicked, this, [this] {
        const auto rows = m_view->selectionModel()->selectedRows();
        if (rows.size() == 1) {
            emit nameRequested(
                hertz(rows.front().data(ResultsTableModel::FrequencyRole).toLongLong()));
        }
    });
    footer->addWidget(m_summary, 1);
    footer->addWidget(m_name);
    footer->addWidget(m_remeasure);
    layout->addLayout(footer);
    connect(m_remeasure, &QPushButton::clicked, this, [this] {
        std::vector<Hertz> frequencies;
        for (const auto& index : m_view->selectionModel()->selectedRows()) {
            frequencies.push_back(hertz(index.data(ResultsTableModel::FrequencyRole).toLongLong()));
        }
        std::sort(frequencies.begin(), frequencies.end());
        if (!frequencies.empty()) {
            emit remeasureRequested(frequencies);
        }
    });

    setWidget(content);

    connect(m_view->selectionModel(),
            &QItemSelectionModel::currentRowChanged,
            this,
            [this](const QModelIndex& current) {
                if (!current.isValid()) {
                    return;
                }
                const auto frequency = current.data(ResultsTableModel::FrequencyRole).toLongLong();
                emit pointSelected(hertz(frequency));
            });
    connect(m_view->selectionModel(),
            &QItemSelectionModel::selectionChanged,
            this,
            &ResultsDock::updateRemeasureButton);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int tab) {
        m_summary->setVisible(tab == 0);
        m_name->setVisible(tab == 0);
        m_remeasure->setVisible(tab == 0);
    });
    updateRemeasureButton();
    updateComparisonButton();
}

void ResultsDock::setComparison(const std::vector<ComparisonPoint>& points)
{
    m_comparison->setSortingEnabled(false);
    m_comparison->setRowCount(static_cast<int>(points.size()));
    for (int row = 0; row < static_cast<int>(points.size()); ++row) {
        const auto& point = points[static_cast<std::size_t>(row)];
        const double values[]{toMegahertz(point.frequency), point.off, point.on, point.delta};
        for (int column = 0; column < 4; ++column) {
            auto* item = new QTableWidgetItem;
            item->setData(Qt::EditRole, values[column]);
            if (column == 0)
                item->setData(Qt::UserRole, static_cast<qlonglong>(point.frequency.value()));
            if (column == 1 || column == 2)
                item->setToolTip(
                    QString::fromUtf8(amplitudeUnitKey(point.unit).data(),
                                      static_cast<qsizetype>(amplitudeUnitKey(point.unit).size())));
            m_comparison->setItem(row, column, item);
        }
        m_comparison->setItem(row, 4, new QTableWidgetItem{point.reason});
    }
    if (!points.empty()) {
        const auto unit = amplitudeUnitKey(points.front().unit);
        const auto name = QString::fromUtf8(unit.data(), static_cast<qsizetype>(unit.size()));
        m_comparison->horizontalHeaderItem(1)->setText(tr("DUT off (%1)").arg(name));
        m_comparison->horizontalHeaderItem(2)->setText(tr("DUT on (%1)").arg(name));
    }
    m_comparison->setSortingEnabled(true);
    m_comparison->sortItems(3, Qt::DescendingOrder);
    m_tabs->setTabEnabled(1, !points.empty());
    if (!points.empty()) {
        m_tabs->setCurrentIndex(1);
        m_comparison->selectAll();
    } else {
        m_tabs->setCurrentIndex(0);
    }
    updateComparisonButton();
}

std::vector<Hertz> ResultsDock::comparisonFrequencies() const
{
    std::vector<Hertz> frequencies;
    frequencies.reserve(static_cast<std::size_t>(m_comparison->rowCount()));
    for (int row = 0; row < m_comparison->rowCount(); ++row) {
        frequencies.push_back(hertz(m_comparison->item(row, 0)->data(Qt::UserRole).toLongLong()));
    }
    std::sort(frequencies.begin(), frequencies.end());
    return frequencies;
}

void ResultsDock::updateComparisonButton()
{
    const auto count = m_comparison->selectionModel()->selectedRows().size();
    m_measureComparison->setEnabled(m_remeasureEnabled && count > 0);
    m_measureComparison->setText(tr("Measure %1 selected peak(s)").arg(count));
}

void ResultsDock::setRemeasureEnabled(bool enabled)
{
    m_remeasureEnabled = enabled;
    updateRemeasureButton();
    updateComparisonButton();
}

void ResultsDock::updateRemeasureButton()
{
    const auto count = m_view->selectionModel()->selectedRows().size();
    m_name->setEnabled(count == 1);
    m_remeasure->setEnabled(m_remeasureEnabled && count > 0);
    m_remeasure->setText(count > 1 ? tr("Re-measure %1 selected").arg(count)
                                   : tr("Re-measure selected"));
}

void ResultsDock::mergePoints(const std::vector<MeasurementPoint>& measured, Hertz tolerance)
{
    auto points = m_model->points();
    for (const auto& point : measured) {
        // The stored point nearest to the new one, if it is close enough to
        // be the same emission: the drift span lets the frequency move.
        auto nearest = points.end();
        std::int64_t best = tolerance.value();
        for (auto it = points.begin(); it != points.end(); ++it) {
            const auto distance = std::abs((it->frequency - point.frequency).value());
            if (it->detector == point.detector && distance <= best) {
                best = distance;
                nearest = it;
            }
        }
        if (nearest != points.end()) {
            *nearest = point;
        } else {
            points.push_back(point);
        }
    }
    std::sort(points.begin(), points.end(), [](const auto& a, const auto& b) {
        return a.frequency < b.frequency;
    });
    setPoints(std::move(points));
    m_tabs->setCurrentIndex(0);
}

const std::vector<MeasurementPoint>& ResultsDock::points() const
{
    return m_model->points();
}

void ResultsDock::appendPoint(const MeasurementPoint& point)
{
    m_model->appendPoint(point);
    m_tabs->setCurrentIndex(0);
    updateSummary();
}

void ResultsDock::setPoints(std::vector<MeasurementPoint> points)
{
    m_model->setPoints(std::move(points));
    updateSummary();
}

void ResultsDock::clear()
{
    m_model->clear();
    setComparison({});
    updateSummary();
}

void ResultsDock::selectFrequency(Hertz frequency)
{
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        const auto index = m_proxy->index(row, 0);
        if (index.data(ResultsTableModel::FrequencyRole).toLongLong() == frequency.value()) {
            m_view->selectRow(row);
            m_view->scrollTo(index);
            return;
        }
    }
}

void ResultsDock::updateSummary()
{
    const auto& points = m_model->points();
    if (points.empty()) {
        m_summary->setText(tr("No results yet."));
        return;
    }

    int failures = 0;
    int marginal = 0;
    const MeasurementPoint* worst = nullptr;
    for (const auto& point : points) {
        failures += point.verdict == Verdict::Fail ? 1 : 0;
        marginal += point.verdict == Verdict::Marginal ? 1 : 0;
        if (std::isfinite(point.marginDb) && (worst == nullptr || point.marginDb < worst->marginDb))
        {
            worst = &point;
        }
    }

    QString summary = tr("%n point(s) verified", nullptr, static_cast<int>(points.size()));
    summary += tr(" — %1 failing, %2 marginal").arg(failures).arg(marginal);
    if (worst != nullptr) {
        summary += tr("; worst margin %1 dB at %2 MHz")
                       .arg(worst->marginDb, 0, 'f', 1)
                       .arg(toMegahertz(worst->frequency), 0, 'f', 4);
    }
    m_summary->setText(summary);
}

} // namespace peakemi::ui
