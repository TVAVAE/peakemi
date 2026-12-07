#include <peakemi/core/EmcCalculator.h>
#include <peakemi/core/Session.h>
#include <peakemi/core/TraceMath.h>
#include <peakemi/reporting/CsvExporter.h>
#include <peakemi/ui/SessionPlot.h>
#include <peakemi/ui/TracesDock.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <chrono>

namespace peakemi::ui {
namespace {

/// Colours for references: apart from the trace (blue or yellow), the limit
/// lines (red and orange), the verified points (green) and the markers
/// (purple or sky blue) in both schemes, and legible on black and on white.
const std::array<QColor, 5> Palette{QColor{0xE0, 0x40, 0xFB},
                                    QColor{0x78, 0x90, 0x9C},
                                    QColor{0x00, 0x97, 0xA7},
                                    QColor{0x8D, 0x6E, 0x63},
                                    QColor{0x7C, 0xB3, 0x42}};

[[nodiscard]] QString qs(const std::string& text)
{
    return QString::fromStdString(text);
}

[[nodiscard]] QIcon swatch(const QColor& colour)
{
    QPixmap pixmap{14, 14};
    pixmap.fill(Qt::transparent);
    QPainter painter{&pixmap};
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(colour);
    painter.drawRoundedRect(QRectF{1.0, 4.0, 12.0, 6.0}, 2.0, 2.0);
    return QIcon{pixmap};
}

[[nodiscard]] QString operationName(TraceOperation operation)
{
    switch (operation) {
        case TraceOperation::Maximum:
            return QObject::tr("Worst case (maximum)");
        case TraceOperation::Minimum:
            return QObject::tr("Minimum");
        case TraceOperation::Average:
            return QObject::tr("Average");
        case TraceOperation::Difference:
            return QObject::tr("Difference A − B");
    }
    return {};
}

} // namespace

TracesDock::TracesDock(QWidget* parent) : QDockWidget{tr("Traces"), parent}
{
    setObjectName(QStringLiteral("tracesDock"));
    setAcceptDrops(true);
    auto* content = new QWidget{this};
    auto* layout = new QVBoxLayout{content};

    auto* hint = new QLabel{tr("Reference traces are drawn under the measurement for comparison: "
                               "earlier sessions, exported traces, or the measurement as it is "
                               "now. Tick to show, untick to hide."),
                            content};
    hint->setWordWrap(true);
    hint->setEnabled(false);
    layout->addWidget(hint);

    m_list = new QListWidget{content};
    m_list->setObjectName(QStringLiteral("referenceTraces"));
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setToolTip(tr("Double-click or F2 to rename; right-click for more"));
    connect(m_list, &QListWidget::customContextMenuRequested, this, &TracesDock::showContextMenu);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (item != nullptr) {
            m_list->setCurrentItem(item);
            renameSelected();
        }
    });
    layout->addWidget(m_list, 1);
    connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        if (m_updating || item == nullptr) {
            return;
        }
        const auto row = static_cast<std::size_t>(m_list->row(item));
        if (row < m_entries.size()) {
            m_entries[row].visible = item->checkState() == Qt::Checked;
            changed();
        }
    });
    connect(m_list, &QListWidget::itemSelectionChanged, this, &TracesDock::updateEnabledState);

    auto* buttons = new QHBoxLayout;
    auto* load = new QPushButton{tr("Load…"), content};
    load->setToolTip(tr("A session file, or a trace exported as CSV"));
    m_keep = new QPushButton{tr("Keep current"), content};
    m_keep->setToolTip(tr("Keep the measurement on screen as a reference, e.g. before a fix"));
    m_math = new QPushButton{tr("Math…"), content};
    m_math->setToolTip(tr("Combine two traces: worst case, minimum, average or difference"));
    m_field = new QPushButton{tr("Current → field…"), content};
    m_field->setObjectName(QStringLiteral("currentToField"));
    m_field->setToolTip(tr("A current-probe measurement in dBµA as the field strength the cable "
                           "would radiate, to lay against a radiated limit"));
    m_export = new QPushButton{tr("Export CSV…"), content};
    m_remove = new QPushButton{tr("Remove"), content};
    m_remove->setObjectName(QStringLiteral("removeReference"));
    m_remove->setToolTip(tr("Remove the selected references (Delete)"));
    buttons->addWidget(load);
    buttons->addWidget(m_keep);
    buttons->addWidget(m_math);
    buttons->addWidget(m_field);
    buttons->addStretch(1);
    buttons->addWidget(m_export);
    buttons->addWidget(m_remove);
    layout->addLayout(buttons);

    auto* holdButtons = new QHBoxLayout;
    m_keepMaxHold = new QPushButton{tr("Keep max hold"), content};
    m_keepMaxHold->setObjectName(QStringLiteral("keepMaxHold"));
    m_keepMaxHold->setToolTip(tr("Keep the accumulated maximum as a reference while Live "
                                 "continues, or after it stops"));
    m_resetMaxHold = new QPushButton{tr("Reset max hold"), content};
    m_resetMaxHold->setObjectName(QStringLiteral("resetMaxHold"));
    m_resetMaxHold->setToolTip(tr("Clear the accumulated maximum for a new comparison; "
                                  "kept references stay unchanged"));
    holdButtons->addWidget(m_keepMaxHold);
    holdButtons->addWidget(m_resetMaxHold);
    auto* showLive = new QCheckBox{tr("Show live trace"), content};
    showLive->setObjectName(QStringLiteral("showLiveTrace"));
    showLive->setChecked(true);
    showLive->setToolTip(tr("Show or hide the Live and previous-sweep curves. "
                            "Scanning and max hold continue while hidden."));
    holdButtons->addWidget(showLive);
    connect(showLive, &QCheckBox::toggled, this, &TracesDock::liveTraceVisibilityChanged);
    holdButtons->addStretch(1);
    layout->addLayout(holdButtons);
    connect(m_keepMaxHold, &QPushButton::clicked, this, &TracesDock::keepMaxHold);
    connect(m_resetMaxHold, &QPushButton::clicked, this, &TracesDock::resetMaxHoldRequested);

    m_difference = new QPushButton{tr("Live − this reference"), content};
    m_difference->setObjectName(QStringLiteral("liveDifference"));
    m_difference->setCheckable(true);
    m_difference->setToolTip(
        tr("Show Live as its difference to the selected reference, in dB, around a 0 dB line -- "
           "the effect of a fix as it is made. Limits and other references are hidden "
           "meanwhile."));
    connect(m_difference, &QPushButton::toggled, this, &TracesDock::toggleDifference);
    layout->addWidget(m_difference);
    connect(load, &QPushButton::clicked, this, &TracesDock::loadReferences);
    connect(m_keep, &QPushButton::clicked, this, &TracesDock::keepCurrent);
    connect(m_math, &QPushButton::clicked, this, &TracesDock::combine);
    connect(m_field, &QPushButton::clicked, this, &TracesDock::currentToField);
    connect(m_export, &QPushButton::clicked, this, &TracesDock::exportSelected);
    connect(m_remove, &QPushButton::clicked, this, &TracesDock::removeSelected);
    // The Delete key in the list does the same.
    auto* removeKey = new QShortcut{QKeySequence::Delete, m_list};
    removeKey->setContext(Qt::WidgetShortcut);
    connect(removeKey, &QShortcut::activated, this, &TracesDock::removeSelected);
    auto* renameKey = new QShortcut{QKeySequence{Qt::Key_F2}, m_list};
    renameKey->setContext(Qt::WidgetShortcut);
    connect(renameKey, &QShortcut::activated, this, &TracesDock::renameSelected);
    // Ticking a reference picks it too, so Remove and Export act on it.
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (item != nullptr && !item->isSelected()) {
            m_list->setCurrentItem(item);
        }
    });

    setWidget(content);
    updateEnabledState();
}

void TracesDock::setCurrentTrace(const std::optional<Trace>& trace)
{
    m_current = trace;
    updateEnabledState();
}

void TracesDock::setMaxHoldTrace(const std::optional<Trace>& trace)
{
    m_maxHold = trace;
    updateEnabledState();
}

void TracesDock::addReference(Trace trace, const QString& source)
{
    m_entries.push_back(Entry{.trace = std::move(trace), .source = source, .colour = nextColour()});
    refreshList();
    changed();
}

int TracesDock::upsertReference(Trace trace, const QString& source)
{
    for (int row = referenceCount() - 1; row >= 0; --row) {
        auto& entry = m_entries[static_cast<std::size_t>(row)];
        if (entry.trace.label == trace.label) {
            entry.trace = std::move(trace);
            entry.source = source;
            refreshList();
            changed();
            return row;
        }
    }
    addReference(std::move(trace), source);
    return referenceCount() - 1;
}

void TracesDock::changed()
{
    emit overlaysChanged();
    emit referencesChanged();
}

std::vector<ReferenceTrace> TracesDock::references() const
{
    std::vector<ReferenceTrace> references;
    references.reserve(m_entries.size());
    for (const auto& entry : m_entries) {
        references.push_back(ReferenceTrace{.trace = entry.trace,
                                            .source = entry.source.toStdString(),
                                            .colour = entry.colour.name().toStdString(),
                                            .visible = entry.visible});
    }
    return references;
}

void TracesDock::setReferences(const std::vector<ReferenceTrace>& references)
{
    m_entries.clear();
    const bool differenceShown = m_differenceRow.has_value();
    m_differenceRow.reset();
    for (const auto& reference : references) {
        QColor colour{QString::fromStdString(reference.colour)};
        m_entries.push_back(Entry{.trace = reference.trace,
                                  .source = qs(reference.source),
                                  .colour = colour.isValid() ? colour : nextColour(),
                                  .visible = reference.visible});
    }
    refreshList();
    emit overlaysChanged();
    if (differenceShown) {
        emit liveDifferenceChanged();
    }
}

bool TracesDock::renameReference(int row, const QString& name)
{
    const auto trimmed = name.trimmed();
    if (row < 0 || row >= referenceCount() || trimmed.isEmpty()) {
        return false;
    }
    auto& entry = m_entries[static_cast<std::size_t>(row)];
    if (qs(entry.trace.label) == trimmed) {
        return true;
    }
    entry.trace.label = trimmed.toStdString();
    refreshList();
    m_list->setCurrentRow(row);
    changed();
    if (m_differenceRow && *m_differenceRow == static_cast<std::size_t>(row)) {
        emit liveDifferenceChanged(); // its name is in the Live curve's label
    }
    return true;
}

void TracesDock::renameSelected()
{
    const auto selected = m_list->selectedItems();
    if (selected.size() != 1) {
        return;
    }
    const int row = m_list->row(selected.front());
    if (row < 0 || row >= referenceCount()) {
        return;
    }
    bool ok = false;
    const auto name =
        QInputDialog::getText(this,
                              tr("Rename reference"),
                              tr("Name, as shown in the list, the legend and the report:"),
                              QLineEdit::Normal,
                              qs(m_entries[static_cast<std::size_t>(row)].trace.label),
                              &ok);
    if (ok && !renameReference(row, name)) {
        QMessageBox::warning(this, tr("Rename reference"), tr("A reference needs a name."));
    }
}

void TracesDock::showContextMenu(const QPoint& position)
{
    auto* item = m_list->itemAt(position);
    if (item == nullptr) {
        return;
    }
    if (!item->isSelected()) {
        m_list->setCurrentItem(item);
    }
    const bool single = m_list->selectedItems().size() == 1;
    QMenu menu{this};
    auto* rename = menu.addAction(tr("Rename…"), this, &TracesDock::renameSelected);
    rename->setShortcut(QKeySequence{Qt::Key_F2});
    rename->setEnabled(single);
    menu.addAction(tr("Export CSV…"), this, &TracesDock::exportSelected)->setEnabled(single);
    if (single) {
        auto* difference = menu.addAction(tr("Live − this reference"));
        difference->setCheckable(true);
        difference->setChecked(m_differenceRow &&
                               *m_differenceRow == static_cast<std::size_t>(m_list->row(item)));
        connect(difference, &QAction::toggled, this, &TracesDock::toggleDifference);
    }
    menu.addSeparator();
    auto* remove = menu.addAction(tr("Remove"), this, &TracesDock::removeSelected);
    remove->setShortcut(QKeySequence::Delete);
    menu.exec(m_list->viewport()->mapToGlobal(position));
}

void TracesDock::showDifferenceTo(int row)
{
    if (row >= 0 && row < referenceCount())
        m_differenceRow = static_cast<std::size_t>(row);
    else
        m_differenceRow.reset();
    refreshList();
    emit liveDifferenceChanged();
}

QVector<PlotSeries> TracesDock::overlaySeries() const
{
    QVector<PlotSeries> series;
    for (std::size_t i = 0; i < m_entries.size(); ++i) {
        const auto& entry = m_entries[i];
        if (!entry.visible) {
            continue;
        }
        PlotSeries overlay;
        overlay.id = QStringLiteral("reference:%1").arg(i);
        overlay.label = qs(entry.trace.label);
        overlay.colour = entry.colour;
        overlay.width = 1.0;
        overlay.points = tracePoints(entry.trace);
        series.append(overlay);
    }
    return series;
}

QColor TracesDock::nextColour() const
{
    return Palette[m_entries.size() % Palette.size()];
}

void TracesDock::refreshList()
{
    m_updating = true;
    m_list->clear();
    for (std::size_t row = 0; row < m_entries.size(); ++row) {
        const auto& entry = m_entries[row];
        const QString label = m_differenceRow == row ? tr("%1 (Δ)").arg(qs(entry.trace.label))
                                                     : qs(entry.trace.label);
        auto* item = new QListWidgetItem{swatch(entry.colour), label, m_list};
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(entry.visible ? Qt::Checked : Qt::Unchecked);
        item->setToolTip(entry.source);
    }
    m_updating = false;
    updateEnabledState();
}

void TracesDock::updateEnabledState()
{
    const int selected = static_cast<int>(m_list->selectedItems().size());
    m_keep->setEnabled(m_current.has_value() && !m_current->isEmpty());
    const bool hasMaxHold = m_maxHold && !m_maxHold->isEmpty();
    m_keepMaxHold->setEnabled(hasMaxHold);
    m_resetMaxHold->setEnabled(hasMaxHold);
    m_field->setEnabled(referenceCount() > 0 || (m_current && !m_current->isEmpty()));
    m_math->setEnabled(m_entries.size() + (m_current ? 1 : 0) >= 2);
    m_export->setEnabled(selected == 1);
    m_remove->setEnabled(selected > 0);
    const QSignalBlocker blocker{m_difference};
    m_difference->setChecked(m_differenceRow.has_value());
    m_difference->setEnabled(m_differenceRow.has_value() || selected == 1);
}

std::optional<Trace> TracesDock::differenceReference() const
{
    if (!m_differenceRow || *m_differenceRow >= m_entries.size()) {
        return std::nullopt;
    }
    return m_entries[*m_differenceRow].trace;
}

QString TracesDock::differenceName() const
{
    if (!m_differenceRow || *m_differenceRow >= m_entries.size()) {
        return {};
    }
    return qs(m_entries[*m_differenceRow].trace.label);
}

void TracesDock::toggleDifference(bool on)
{
    if (!on) {
        m_differenceRow.reset();
    } else {
        const auto selected = m_list->selectedItems();
        if (selected.size() != 1) {
            refreshList();
            return;
        }
        m_differenceRow = static_cast<std::size_t>(m_list->row(selected.front()));
    }
    refreshList();
    emit liveDifferenceChanged();
}

namespace {
/// The local session and trace CSV files among what is being dragged.
QStringList droppableTraceFiles(const QMimeData* mime)
{
    QStringList paths;
    if (mime == nullptr || !mime->hasUrls()) {
        return paths;
    }
    for (const auto& url : mime->urls()) {
        const auto suffix = QFileInfo{url.toLocalFile()}.suffix().toLower();
        if (url.isLocalFile() &&
            (suffix == QLatin1String("json") || suffix == QLatin1String("csv")))
        {
            paths << url.toLocalFile();
        }
    }
    return paths;
}
} // namespace

void TracesDock::dragEnterEvent(QDragEnterEvent* event)
{
    if (!droppableTraceFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void TracesDock::dropEvent(QDropEvent* event)
{
    const auto paths = droppableTraceFiles(event->mimeData());
    if (paths.isEmpty()) {
        return;
    }
    event->acceptProposedAction();
    loadReferenceFiles(paths);
}

void TracesDock::loadReferences()
{
    loadReferenceFiles(QFileDialog::getOpenFileNames(
        this,
        tr("Load reference traces"),
        QString{},
        tr("Sessions and traces (*.json *.csv);;PeakEmi sessions (*.json);;Trace CSV (*.csv)")));
}

void TracesDock::loadReferenceFiles(const QStringList& paths)
{
    QStringList problems;
    for (const auto& path : paths) {
        auto trace = trace_io::load(path);
        if (!trace) {
            problems << QStringLiteral("%1: %2").arg(
                QFileInfo{path}.fileName(), QString::fromStdString(trace.error().message()));
            continue;
        }
        if (trace->label.rfind("Phase 1", 0) == 0) {
            // A session's own label says nothing once it is one of several.
            trace->label = QFileInfo{path}.completeBaseName().toStdString();
        }
        m_entries.push_back(
            Entry{.trace = std::move(*trace), .source = path, .colour = nextColour()});
    }
    if (!problems.isEmpty()) {
        QMessageBox::warning(this, tr("Load reference traces"), problems.join(QLatin1Char('\n')));
    }
    if (!paths.isEmpty()) {
        refreshList();
        changed();
    }
}

void TracesDock::keepCurrent()
{
    if (!m_current || m_current->isEmpty()) {
        return;
    }
    auto trace = *m_current;
    trace.label = tr("Reference %1")
                      .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")))
                      .toStdString();
    addReference(std::move(trace), tr("Kept from the measurement on screen"));
    emit statusMessage(tr("The measurement on screen is kept as a reference."));
}

void TracesDock::keepMaxHold()
{
    if (!m_maxHold || m_maxHold->isEmpty()) {
        return;
    }
    auto trace = *m_maxHold;
    trace.label = tr("Max hold reference %1")
                      .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")))
                      .toStdString();
    addReference(std::move(trace), tr("Kept from the accumulated max hold"));
    emit statusMessage(tr("Max hold is kept as a reference. Reset max hold before the next "
                          "off/on comparison."));
}

void TracesDock::combine()
{
    // The operands: the measurement on screen, then every reference.
    std::vector<const Trace*> operands;
    QStringList names;
    if (m_current && !m_current->isEmpty()) {
        operands.push_back(&*m_current);
        names << tr("Measurement on screen");
    }
    for (const auto& entry : m_entries) {
        operands.push_back(&entry.trace);
        names << qs(entry.trace.label);
    }
    if (operands.size() < 2) {
        return;
    }

    QDialog dialog{this};
    dialog.setWindowTitle(tr("Trace math"));
    auto* form = new QFormLayout{&dialog};
    auto* first = new QComboBox{&dialog};
    auto* second = new QComboBox{&dialog};
    first->addItems(names);
    second->addItems(names);
    second->setCurrentIndex(1);
    auto* operation = new QComboBox{&dialog};
    for (const auto value : {TraceOperation::Maximum,
                             TraceOperation::Minimum,
                             TraceOperation::Average,
                             TraceOperation::Difference})
    {
        operation->addItem(operationName(value), static_cast<int>(value));
    }
    form->addRow(tr("Trace A"), first);
    form->addRow(tr("Operation"), operation);
    form->addRow(tr("Trace B"), second);
    auto* hint = new QLabel{tr("The result is computed on A's frequency points, where both "
                               "traces have data. The worst case of L and N is the maximum."),
                            &dialog};
    hint->setWordWrap(true);
    form->addRow(hint);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const auto& a = *operands[static_cast<std::size_t>(first->currentIndex())];
    const auto& b = *operands[static_cast<std::size_t>(second->currentIndex())];
    auto result =
        combineTraces(a, b, static_cast<TraceOperation>(operation->currentData().toInt()));
    if (!result) {
        QMessageBox::warning(
            this, tr("Trace math"), QString::fromStdString(result.error().message()));
        return;
    }
    addReference(std::move(*result),
                 tr("%1 of '%2' and '%3'")
                     .arg(operation->currentText(), first->currentText(), second->currentText()));
}

void TracesDock::currentToField()
{
    std::vector<const Trace*> sources;
    QStringList names;
    if (m_current && !m_current->isEmpty()) {
        sources.push_back(&*m_current);
        names << tr("Measurement on screen");
    }
    for (const auto& entry : m_entries) {
        sources.push_back(&entry.trace);
        names << qs(entry.trace.label);
    }
    if (sources.empty()) {
        return;
    }

    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("currentToFieldDialog"));
    dialog.setWindowTitle(tr("Cable current to field strength"));
    auto* form = new QFormLayout{&dialog};
    auto* source = new QComboBox{&dialog};
    source->addItems(names);
    const auto box =
        [&dialog](double minimum, double maximum, double value, const QString& suffix) {
            auto* spin = new QDoubleSpinBox{&dialog};
            spin->setRange(minimum, maximum);
            spin->setValue(value);
            spin->setSuffix(suffix);
            return spin;
        };
    auto* length = box(0.01, 100.0, 1.0, tr(" m"));
    auto* distance = box(0.1, 100.0, 3.0, tr(" m"));
    auto* ground = new QCheckBox{tr("Over a ground plane (+6 dB)"), &dialog};
    form->addRow(tr("Current, in dBµA"), source);
    form->addRow(tr("Cable length"), length);
    form->addRow(tr("Distance"), distance);
    form->addRow(QString{}, ground);
    auto* hint = new QLabel{tr("The cable is taken as a short dipole seen broadside, E = 1.257e-6 "
                               "x f x I x L / d, and as half a wavelength where it is longer. "
                               "An estimate of what the current may radiate, not a radiated "
                               "measurement."),
                            &dialog};
    hint->setWordWrap(true);
    form->addRow(hint);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const auto& current = *sources[static_cast<std::size_t>(source->currentIndex())];
    auto field = calc::commonModeFieldTrace(
        current, length->value(), distance->value(), ground->isChecked());
    field.label = tr("Field from '%1' at %2 m")
                      .arg(source->currentText())
                      .arg(distance->value())
                      .toStdString();
    addReference(
        std::move(field),
        tr("Estimated from '%1', %2 m of cable").arg(source->currentText()).arg(length->value()));
}

void TracesDock::exportSelected()
{
    const auto selected = m_list->selectedItems();
    if (selected.size() != 1) {
        return;
    }
    const auto row = static_cast<std::size_t>(m_list->row(selected.front()));
    if (row >= m_entries.size()) {
        return;
    }
    const auto& trace = m_entries[row].trace;
    auto path = QFileDialog::getSaveFileName(this,
                                             tr("Export trace"),
                                             qs(trace.label) + QStringLiteral(".csv"),
                                             tr("CSV files (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    if (auto status = reporting::csv::writeTrace(Session{}, trace, path); !status) {
        QMessageBox::warning(
            this, tr("Export trace"), QString::fromStdString(status.error().message()));
        return;
    }
    emit statusMessage(tr("Trace exported to %1").arg(path));
}

void TracesDock::removeSelected()
{
    std::vector<int> rows;
    for (auto* item : m_list->selectedItems()) {
        rows.push_back(m_list->row(item));
    }
    std::sort(rows.rbegin(), rows.rend());
    bool differenceGone = false;
    for (const int row : rows) {
        if (row >= 0 && static_cast<std::size_t>(row) < m_entries.size()) {
            m_entries.erase(m_entries.begin() + row);
            // The reference Live was shown against, gone: back to plain Live.
            if (m_differenceRow && *m_differenceRow == static_cast<std::size_t>(row)) {
                m_differenceRow.reset();
                differenceGone = true;
            } else if (m_differenceRow && *m_differenceRow > static_cast<std::size_t>(row)) {
                --*m_differenceRow;
            }
        }
    }
    refreshList();
    changed();
    if (differenceGone) {
        emit liveDifferenceChanged();
    }
}

} // namespace peakemi::ui
