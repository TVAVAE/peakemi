#include <peakemi/ui/MarkersDock.h>

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QPixmap>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace peakemi::ui {
namespace {

enum Column : std::uint8_t
{
    Name,
    Trace,
    Frequency,
    Level,
    DeltaM1,
    Margin,
    Note,
    ColumnCount
};

[[nodiscard]] QString signedDb(double value)
{
    return QStringLiteral("%1%2")
        .arg(value > 0.0 ? QStringLiteral("+") : QString{})
        .arg(value, 0, 'f', 1);
}

} // namespace

MarkersDock::MarkersDock(QWidget* parent) : QDockWidget{tr("Markers"), parent}
{
    setObjectName(QStringLiteral("markersDock"));
    auto* content = new QWidget{this};
    auto* layout = new QVBoxLayout{content};
    layout->setContentsMargins(6, 6, 6, 6);

    // The trace new markers go on, in its colour: the measurement, or one
    // measured before -- a session of references alone has no measurement.
    auto* onRow = new QHBoxLayout;
    auto* onLabel = new QLabel{tr("New markers go on"), content};
    m_markerTrace = new QComboBox{content};
    m_markerTrace->setObjectName(QStringLiteral("markerTraceChoice"));
    m_markerTrace->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_markerTrace->setToolTip(
        tr("The trace Add, Mark the highest peaks and the peak keys put a new "
           "marker on; it is marked with a diamond in the graph's legend"));
    onLabel->setBuddy(m_markerTrace);
    onRow->addWidget(onLabel);
    onRow->addWidget(m_markerTrace);
    onRow->addStretch(1);
    layout->addLayout(onRow);
    connect(m_markerTrace, &QComboBox::activated, this, [this](int index) {
        emit markerTraceChosen(m_markerTrace->itemData(index).toString());
    });

    m_table = new QTableWidget{0, ColumnCount, content};
    m_table->setObjectName(QStringLiteral("markerTable"));
    m_table->setHorizontalHeaderLabels({tr("Marker"),
                                        tr("Trace"),
                                        tr("Frequency [MHz]"),
                                        tr("Level"),
                                        tr("Δ to M1 [dB]"),
                                        tr("Margin [dB]"),
                                        tr("Note")});
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    // Every column but the note as wide as its header or its widest value.
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(Note, QHeaderView::Stretch);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                             QAbstractItemView::AnyKeyPressed);
    m_table->setToolTip(tr("Type a frequency to put the marker exactly there; write a note to keep "
                           "with the session and its report"));
    connect(m_table, &QTableWidget::cellChanged, this, &MarkersDock::onCellChanged);
    layout->addWidget(m_table, 1);

    auto* buttons = new QHBoxLayout;
    auto* add = new QPushButton{tr("Add at the next peak"), content};
    add->setObjectName(QStringLiteral("markerAdd"));
    add->setToolTip(tr("A new marker on the highest peak in view that has none yet (M)"));
    connect(add, &QPushButton::clicked, this, &MarkersDock::addRequested);
    m_remove = new QPushButton{tr("Remove"), content};
    m_remove->setObjectName(QStringLiteral("markerRemove"));
    connect(m_remove, &QPushButton::clicked, this, [this] {
        if (const int number = selectedNumber(); number > 0) {
            emit removeRequested(number);
        }
    });
    m_clear = new QPushButton{tr("Clear all"), content};
    m_clear->setObjectName(QStringLiteral("markerClear"));
    connect(m_clear, &QPushButton::clicked, this, &MarkersDock::clearRequested);
    auto* highest = new QPushButton{tr("Mark the highest peaks"), content};
    highest->setObjectName(QStringLiteral("markerHighest"));
    highest->setToolTip(tr("M1 to M6 on the six highest peaks in view, highest first"));
    connect(highest, &QPushButton::clicked, this, &MarkersDock::markHighestRequested);
    buttons->addWidget(add);
    buttons->addWidget(highest);
    buttons->addWidget(m_remove);
    buttons->addWidget(m_clear);
    m_colour = new QPushButton{tr("Colour…"), content};
    m_colour->setObjectName(QStringLiteral("markerColour"));
    m_colour->setToolTip(tr("The colour the selected marker is drawn in, on the graph and in "
                            "the report; or double-click its name"));
    connect(m_colour, &QPushButton::clicked, this, [this] {
        if (const int number = selectedNumber(); number > 0) {
            emit colourRequested(number);
        }
    });
    buttons->addWidget(m_colour);
    // The trace a marker reads: the measurement, or one measured before.
    m_trace = new QPushButton{tr("On trace"), content};
    m_trace->setObjectName(QStringLiteral("markerTrace"));
    m_trace->setToolTip(tr("Put the selected marker on a reference or an earlier sweep instead of "
                           "the measurement; or double-click its trace"));
    m_traceMenu = new QMenu{m_trace};
    m_traceMenu->setObjectName(QStringLiteral("markerTraceMenu"));
    connect(m_traceMenu, &QMenu::aboutToShow, this, &MarkersDock::fillTraceMenu);
    m_trace->setMenu(m_traceMenu);
    buttons->addWidget(m_trace);
    // Double-clicking a marker's name chooses its colour, its trace the trace.
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int column) {
        if (row < 0 || row >= m_rows.size()) {
            return;
        }
        if (column == Name) {
            emit colourRequested(m_rows[row].number);
        } else if (column == Trace) {
            const QRect cell = m_table->visualRect(m_table->model()->index(row, column));
            m_traceMenu->popup(m_table->viewport()->mapToGlobal(cell.bottomLeft()));
        }
    });
    buttons->addSpacing(12);
    // The analyzer's peak keys, on the selected marker.
    const auto peakButton = [this, content, buttons](const QString& text,
                                                     const QString& name,
                                                     const QString& tip,
                                                     int step) {
        auto* button = new QPushButton{text, content};
        button->setObjectName(name);
        button->setToolTip(tip);
        connect(button, &QPushButton::clicked, this, [this, step] {
            emit peakRequested(std::max(selectedNumber(), 1), step);
        });
        buttons->addWidget(button);
        m_peakButtons.append(button);
    };
    peakButton(tr("Peak"),
               QStringLiteral("markerPeak"),
               tr("The selected marker on the highest peak (P)"),
               0);
    peakButton(tr("Next"),
               QStringLiteral("markerNextPeak"),
               tr("The selected marker on the next lower peak (N)"),
               1);
    peakButton(QStringLiteral("◀"),
               QStringLiteral("markerPeakLeft"),
               tr("The selected marker on the next peak to its left (Ctrl+←)"),
               2);
    peakButton(QStringLiteral("▶"),
               QStringLiteral("markerPeakRight"),
               tr("The selected marker on the next peak to its right (Ctrl+→)"),
               3);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    connect(m_table, &QTableWidget::currentCellChanged, this, [this](int row) {
        if (!m_filling && row >= 0 && row < m_rows.size()) {
            emit activeMarkerChanged(m_rows[row].number);
        }
    });

    auto* removeKey = new QShortcut{QKeySequence::Delete, m_table};
    removeKey->setContext(Qt::WidgetShortcut);
    connect(removeKey, &QShortcut::activated, this, [this] {
        if (const int number = selectedNumber(); number > 0) {
            emit removeRequested(number);
        }
    });
    setWidget(content);
    setRows({});
}

void MarkersDock::selectMarker(int number)
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].number == number) {
            const bool filling = std::exchange(m_filling, true);
            m_table->selectRow(i);
            m_filling = filling;
            return;
        }
    }
}

namespace {

[[nodiscard]] QIcon swatchIcon(const QColor& colour)
{
    QPixmap swatch{12, 12};
    swatch.fill(colour.isValid() ? colour : QColor{Qt::transparent});
    return QIcon{swatch};
}

} // namespace

void MarkersDock::setTraceChoices(const QVector<TraceChoice>& choices, const QString& markerTrace)
{
    // Filled again only when something changed, so a sweep in Live does not
    // close the list while it is open.
    bool same = choices.size() == m_traceChoices.size();
    for (int i = 0; same && i < choices.size(); ++i) {
        same = choices[i].name == m_traceChoices[i].name &&
               choices[i].label == m_traceChoices[i].label &&
               choices[i].colour == m_traceChoices[i].colour;
    }
    if (!same) {
        m_traceChoices = choices;
        const QSignalBlocker blocker{m_markerTrace};
        m_markerTrace->clear();
        for (const auto& choice : choices) {
            m_markerTrace->addItem(swatchIcon(choice.colour), choice.label, choice.name);
        }
        if (choices.isEmpty()) {
            m_markerTrace->addItem(tr("No trace shown"));
        }
    }
    m_markerTrace->setEnabled(!choices.isEmpty());
    if (const int index = m_markerTrace->findData(markerTrace); index >= 0) {
        const QSignalBlocker blocker{m_markerTrace};
        m_markerTrace->setCurrentIndex(index);
    }
}

void MarkersDock::fillTraceMenu()
{
    m_traceMenu->clear();
    const int number = selectedNumber();
    if (number <= 0) {
        return;
    }
    QString current;
    for (const auto& row : m_rows) {
        if (row.number == number) {
            current = row.trace;
        }
    }
    auto choices = m_traceChoices;
    // A trace no longer shown stays listed while a marker is on it.
    if (std::none_of(choices.begin(), choices.end(), [&current](const TraceChoice& choice) {
            return choice.name == current;
        }))
    {
        choices.append(TraceChoice{.name = current,
                                   .label = current.isEmpty() ? tr("Measurement")
                                                              : tr("%1 (not shown)").arg(current),
                                   .colour = {}});
    }
    for (const auto& choice : std::as_const(choices)) {
        auto* action = m_traceMenu->addAction(swatchIcon(choice.colour), choice.label);
        action->setCheckable(true);
        action->setChecked(choice.name == current);
        connect(action, &QAction::triggered, this, [this, number, name = choice.name] {
            emit traceChosen(number, name);
        });
    }
}

int MarkersDock::rowCount() const
{
    return m_table->rowCount();
}

int MarkersDock::selectedNumber() const
{
    const int row = m_table->currentRow();
    return row >= 0 && row < m_rows.size() ? m_rows[row].number : 0;
}

void MarkersDock::setRows(const QVector<Row>& rows)
{
    // Leave the table alone while a cell is being typed into: its editor
    // is a child of the viewport that has the focus.
    if (const auto* focus = QApplication::focusWidget(); focus != nullptr &&
                                                         focus != m_table->viewport() &&
                                                         m_table->viewport()->isAncestorOf(focus))
    {
        return;
    }
    const int selected = selectedNumber();
    m_rows = rows;
    m_filling = true;
    m_table->setRowCount(static_cast<int>(rows.size()));
    const double first = rows.isEmpty() ? std::nan("") : rows.front().level;
    const bool firstIsM1 = !rows.isEmpty() && rows.front().number == 1;
    for (int i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        const auto set = [this, i](int column, const QString& text, bool editable) {
            auto* item = m_table->item(i, column);
            if (item == nullptr) {
                item = new QTableWidgetItem;
                m_table->setItem(i, column, item);
            }
            item->setText(text);
            auto flags = Qt::ItemIsSelectable | Qt::ItemIsEnabled;
            if (editable) {
                flags |= Qt::ItemIsEditable;
            }
            item->setFlags(flags);
        };
        const bool measured = std::isfinite(row.level);
        set(Name, QStringLiteral("M%1").arg(row.number), false);
        // A swatch of the marker's colour beside its name.
        QPixmap swatch{12, 12};
        swatch.fill(row.colour.isValid() ? row.colour : QColor{Qt::transparent});
        m_table->item(i, Name)->setIcon(QIcon{swatch});
        // The trace by its legend name, in its colour.
        QString traceLabel = row.trace.isEmpty() ? tr("Measurement") : row.trace;
        QColor traceColour;
        for (const auto& choice : m_traceChoices) {
            if (choice.name == row.trace) {
                traceLabel = choice.label;
                traceColour = choice.colour;
            }
        }
        set(Trace, traceLabel, false);
        m_table->item(i, Trace)->setIcon(swatchIcon(traceColour));
        set(Frequency, QString::number(row.frequencyHz / 1e6, 'f', 4), true);
        set(Level,
            measured ? QStringLiteral("%1 %2").arg(row.level, 0, 'f', 1).arg(row.unit)
                     : QStringLiteral("–"),
            false);
        set(DeltaM1,
            firstIsM1 && row.number != 1 && measured && std::isfinite(first)
                ? signedDb(row.level - first)
                : QString{},
            false);
        set(Margin, row.marginDb ? signedDb(*row.marginDb) : QString{}, false);
        set(Note, row.note, true);
        if (row.number == selected) {
            m_table->selectRow(i);
        }
    }
    m_filling = false;
    m_remove->setEnabled(!rows.isEmpty());
    m_clear->setEnabled(!rows.isEmpty());
    m_colour->setEnabled(!rows.isEmpty());
    m_trace->setEnabled(!rows.isEmpty());
}

void MarkersDock::onCellChanged(int row, int column)
{
    if (m_filling || row < 0 || row >= m_rows.size()) {
        return;
    }
    const auto* item = m_table->item(row, column);
    if (item == nullptr) {
        return;
    }
    const int number = m_rows[row].number;
    if (column == Frequency) {
        bool ok = false;
        const double megahertz =
            item->text().trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
        if (ok && megahertz > 0.0) {
            emit frequencyEdited(number, megahertz * 1e6);
        } else {
            // Not a frequency: the table shows the marker where it is.
            const QVector<Row> rows = m_rows;
            setRows(rows);
        }
    } else if (column == Note) {
        m_rows[row].note = item->text();
        emit noteEdited(number, item->text());
    }
}

} // namespace peakemi::ui
