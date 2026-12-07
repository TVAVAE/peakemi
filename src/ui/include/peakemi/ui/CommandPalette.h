#pragma once

#include <QDialog>
#include <QList>
#include <QPointer>
#include <QString>

#include <functional>

class QAction;
class QLabel;
class QLineEdit;
class QMainWindow;
class QMenu;
class QTreeWidget;

namespace peakemi::ui {

/// Ctrl+K: every command of the window, found by typing a few letters of its
/// name or of what it does, and run with Enter. What is used now and then
/// need not have a place of its own in the menus to stay one search away.
class CommandPalette : public QDialog
{
    Q_OBJECT

public:
    struct Command
    {
        QPointer<QAction> action;
        QString name; ///< as in the menu, without its & and ellipsis
        QString path; ///< where it is, e.g. "Run ▸ Bench"
        QString hint; ///< what it does: the status tip or tooltip
    };

    /// Why a command cannot run now, in a sentence: "Connect the analyzer
    /// first". Asked only of commands that are not enabled.
    using Reason = std::function<QString(const QAction* action)>;

    explicit CommandPalette(QList<Command> commands, Reason reason = {}, QWidget* parent = nullptr);

    /// Every command in @p window's menus, its tool bar and its buttons'
    /// menus, and its panels to show or hide, each once, with where it is.
    [[nodiscard]] static QList<Command> commandsOf(QMainWindow* window);

    /// The commands with every word of @p query in their name, where they
    /// are or what they do; those whose name starts with it first. All of
    /// them, in menu order, for an empty query.
    [[nodiscard]] static QList<Command> matching(const QList<Command>& commands,
                                                 const QString& query);

    /// What was chosen, after exec() returned Accepted.
    [[nodiscard]] QAction* chosen() const { return m_chosen; }

    [[nodiscard]] QLineEdit* searchField() const { return m_search; }

    /// The line under the list: how to use it, or why the command chosen
    /// cannot run now.
    [[nodiscard]] QString message() const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refresh();
    void chooseCurrent();
    void showCurrent();
    [[nodiscard]] QString reasonFor(const QAction* action) const;

    QList<Command> m_commands;
    QList<Command> m_shown;
    QLineEdit* m_search{nullptr};
    QTreeWidget* m_list{nullptr};
    QLabel* m_message{nullptr};
    Reason m_reason;
    QPointer<QAction> m_chosen;
};

} // namespace peakemi::ui
