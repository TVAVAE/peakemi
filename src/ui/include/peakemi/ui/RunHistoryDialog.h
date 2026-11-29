#pragma once

#include <peakemi/core/Session.h>

#include <QDialog>
#include <QStringList>

#include <optional>
#include <vector>

class QComboBox;
class QLabel;
class QTableWidget;

namespace peakemi::ui {

/// One saved run, as the history lists it.
struct RunSummary
{
    QString path;
    QString equipment; ///< the equipment under test's name, and its serial when given
    QString position;
    QString limits;
    TimePoint when{};
    int points{0};
    std::optional<double> worstMarginDb;
    Hertz worstFrequency{};
    Verdict verdict{Verdict::Unknown};
};

[[nodiscard]] RunSummary summarize(const Session& session, const QString& path);

/// Every run saved in the history's folders -- the autosaves, and wherever
/// sessions are saved -- per equipment, with its worst margin over time, to
/// see whether a design gets better or worse from one revision to the next.
class RunHistoryDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RunHistoryDialog(QStringList folders, QWidget* parent = nullptr);

    [[nodiscard]] const std::vector<RunSummary>& runs() const { return m_runs; }

    /// The runs shown: those of the equipment chosen, oldest first.
    [[nodiscard]] std::vector<RunSummary> shownRuns() const;

    /// The folders the history reads: the ones saved in the settings, and
    /// @p extra.
    [[nodiscard]] static QStringList folders(const QString& extra = {});
    static void rememberFolder(const QString& folder);

signals:
    void openRequested(const QString& path);

private:
    void reload();
    void showRuns();

    QStringList m_folders;
    std::vector<RunSummary> m_runs;
    QComboBox* m_equipment{nullptr};
    QTableWidget* m_table{nullptr};
    QWidget* m_trend{nullptr};
    QLabel* m_summary{nullptr};
};

} // namespace peakemi::ui
