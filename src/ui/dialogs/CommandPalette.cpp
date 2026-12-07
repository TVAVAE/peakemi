#include <peakemi/ui/CommandPalette.h>

#include <QAction>
#include <QDockWidget>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QSet>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <algorithm>
#include <utility>

namespace peakemi::ui {
namespace {

constexpr int IndexRole = Qt::UserRole + 1;

/// "Run &history…" as it reads: "Run history…".
QString readable(QString text)
{
    text.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    text.remove(QLatin1Char('&'));
    text.replace(QStringLiteral("\x01"), QStringLiteral("&"));
    return text.trimmed();
}

QString joined(const QString& path, const QString& name)
{
    return path.isEmpty() ? name : path + QStringLiteral(" ▸ ") + name;
}

class Collector
{
public:
    void addMenu(const QMenu* menu, const QString& path)
    {
        if (menu == nullptr) {
            return;
        }
        for (auto* action : menu->actions()) {
            add(action, path);
        }
    }

    void add(QAction* action, const QString& path)
    {
        if (action == nullptr || action->isSeparator() || qobject_cast<QWidgetAction*>(action)) {
            return;
        }
        if (auto* menu = action->menu()) {
            addMenu(
                menu,
                joined(path, readable(menu->title().isEmpty() ? action->text() : menu->title())));
            return;
        }
        const auto name = readable(action->text());
        if (name.isEmpty() || !action->isVisible() || m_seen.contains(action)) {
            return;
        }
        m_seen.insert(action);
        auto hint = action->statusTip();
        if (hint.isEmpty() && readable(action->toolTip()) != name) {
            hint = action->toolTip();
        }
        m_commands.append(
            CommandPalette::Command{.action = action, .name = name, .path = path, .hint = hint});
    }

    [[nodiscard]] QList<CommandPalette::Command> take() { return std::move(m_commands); }

private:
    QList<CommandPalette::Command> m_commands;
    QSet<const QAction*> m_seen;
};

} // namespace

CommandPalette::CommandPalette(QList<Command> commands, Reason reason, QWidget* parent)
    : QDialog{parent}
    , m_commands{std::move(commands)}
    , m_reason{std::move(reason)}
{
    setObjectName(QStringLiteral("commandPalette"));
    setWindowTitle(tr("Find a command"));
    setModal(true);
    constexpr int Width = 640;
    constexpr int Height = 420;
    resize(Width, Height);

    auto* layout = new QVBoxLayout{this};
    m_search = new QLineEdit{this};
    m_search->setObjectName(QStringLiteral("commandSearch"));
    m_search->setPlaceholderText(tr("Type what you want to do, e.g. noise, export, max hold"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    layout->addWidget(m_search);

    m_list = new QTreeWidget{this};
    m_list->setObjectName(QStringLiteral("commandList"));
    m_list->setColumnCount(3);
    m_list->setHeaderHidden(true);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(m_list, 1);

    m_message = new QLabel{this};
    m_message->setObjectName(QStringLiteral("commandMessage"));
    m_message->setWordWrap(true);
    layout->addWidget(m_message);

    connect(m_search, &QLineEdit::textChanged, this, &CommandPalette::refresh);
    connect(m_list, &QTreeWidget::itemActivated, this, [this] { chooseCurrent(); });
    connect(m_list, &QTreeWidget::currentItemChanged, this, &CommandPalette::showCurrent);
    refresh();
    m_search->setFocus();
}

QList<CommandPalette::Command> CommandPalette::commandsOf(QMainWindow* window)
{
    Collector collector;
    if (window == nullptr) {
        return {};
    }
    for (auto* menu : window->menuBar()->actions()) {
        collector.add(menu, QString{});
    }
    // Before the tool bar, which shows one of them too.
    for (auto* dock : window->findChildren<QDockWidget*>()) {
        collector.add(dock->toggleViewAction(), tr("Panels"));
    }
    for (auto* toolBar : window->findChildren<QToolBar*>()) {
        const auto path = readable(toolBar->windowTitle());
        for (auto* action : toolBar->actions()) {
            collector.add(action, path);
        }
        // The menus behind its buttons, such as the instrument's.
        for (auto* button : toolBar->findChildren<QToolButton*>()) {
            collector.addMenu(button->menu(), path);
        }
    }
    return collector.take();
}

QList<CommandPalette::Command> CommandPalette::matching(const QList<Command>& commands,
                                                        const QString& query)
{
    const auto wanted = query.simplified().toLower();
    if (wanted.isEmpty()) {
        return commands;
    }
    const auto words = wanted.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    // Best first: the name starts with what was typed, has it, has every
    // word of it, or only the place or the description has them.
    QList<std::pair<int, Command>> found;
    for (const auto& command : commands) {
        const auto name = command.name.toLower();
        const auto all = name + QLatin1Char(' ') + command.path.toLower() + QLatin1Char(' ') +
                         command.hint.toLower();
        const auto has = [](const QString& text, const QStringList& parts) {
            return std::all_of(parts.begin(), parts.end(), [&text](const QString& part) {
                return text.contains(part);
            });
        };
        if (!has(all, words)) {
            continue;
        }
        const int rank = name.startsWith(wanted) ? 0
                         : name.contains(wanted) ? 1
                         : has(name, words)      ? 2
                                                 : 3;
        found.append({rank, command});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& left, const auto& right) {
        return left.first < right.first;
    });
    QList<Command> result;
    result.reserve(found.size());
    for (const auto& entry : std::as_const(found)) {
        result.append(entry.second);
    }
    return result;
}

void CommandPalette::refresh()
{
    m_shown = matching(m_commands, m_search->text());
    m_list->clear();
    QTreeWidgetItem* first = nullptr;
    for (qsizetype i = 0; i < m_shown.size(); ++i) {
        const auto& command = m_shown.at(i);
        if (command.action.isNull()) {
            continue;
        }
        auto* item = new QTreeWidgetItem{m_list};
        item->setText(0, command.name);
        item->setText(1, command.path);
        item->setText(2, command.action->shortcut().toString(QKeySequence::NativeText));
        item->setData(0, IndexRole, static_cast<int>(i));
        item->setToolTip(0, command.hint);
        // What cannot run now stays in the list, greyed, to say why.
        const bool available = command.action->isEnabled();
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        if (!available) {
            const auto grey = palette().color(QPalette::Disabled, QPalette::Text);
            for (int column = 0; column < m_list->columnCount(); ++column) {
                item->setForeground(column, grey);
            }
            item->setToolTip(0, reasonFor(command.action));
        }
        if (command.action->isCheckable()) {
            // Shown, not ticked here: Enter switches it.
            item->setCheckState(0, command.action->isChecked() ? Qt::Checked : Qt::Unchecked);
        }
        if (available && first == nullptr) {
            first = item;
        }
    }
    m_list->setCurrentItem(first != nullptr ? first : m_list->topLevelItem(0));
    showCurrent();
}

QString CommandPalette::reasonFor(const QAction* action) const
{
    auto reason = m_reason ? m_reason(action) : QString{};
    return reason.isEmpty() ? tr("Not available now.") : reason;
}

QString CommandPalette::message() const
{
    return m_message->text();
}

void CommandPalette::showCurrent()
{
    m_message->setStyleSheet(QString{});
    const auto* item = m_list->currentItem();
    const auto index = item != nullptr ? item->data(0, IndexRole).toInt() : -1;
    if (index < 0 || index >= m_shown.size() || m_shown.at(index).action.isNull()) {
        m_message->setText(m_shown.isEmpty() && !m_search->text().isEmpty()
                               ? tr("No command matches. Try another word.")
                               : tr("↑ ↓ to choose, Enter to run, Esc to close"));
        return;
    }
    const auto& command = m_shown.at(index);
    m_message->setText(
        command.action->isEnabled()
            ? (command.hint.isEmpty() ? tr("Enter to run, Esc to close") : command.hint)
            : tr("Not now: %1").arg(reasonFor(command.action)));
}

void CommandPalette::chooseCurrent()
{
    const auto* item = m_list->currentItem();
    if (item == nullptr) {
        return;
    }
    const auto index = item->data(0, IndexRole).toInt();
    if (index < 0 || index >= m_shown.size() || m_shown.at(index).action.isNull()) {
        return;
    }
    const auto& action = m_shown.at(index).action;
    if (!action->isEnabled()) {
        // Says why, where the eye already is, instead of doing nothing.
        m_message->setText(
            tr("%1 cannot run now: %2").arg(m_shown.at(index).name, reasonFor(action)));
        m_message->setStyleSheet(QStringLiteral("color: palette(highlight); font-weight: 600;"));
        return;
    }
    m_chosen = action;
    accept();
}

bool CommandPalette::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<QKeyEvent*>(event);
        switch (key->key()) {
            case Qt::Key_Up:
            case Qt::Key_Down:
            case Qt::Key_PageUp:
            case Qt::Key_PageDown:
                // The list moves while the typing stays in the field.
                QCoreApplication::sendEvent(m_list, event);
                return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
                chooseCurrent();
                return true;
            default:
                break;
        }
    }
    return QDialog::eventFilter(watched, event);
}

} // namespace peakemi::ui
