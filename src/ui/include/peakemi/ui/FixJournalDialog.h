#pragma once

#include <peakemi/core/FixJournal.h>

#include <QDialog>
#include <QString>

#include <optional>
#include <vector>

class QTableWidget;

namespace peakemi::ui {

/// Run > Fix journal: the fixes tried on the equipment, what each one gained,
/// and a new one logged with the measurement as it stands.
class FixJournalDialog : public QDialog
{
    Q_OBJECT

public:
    /// @p now is the measurement on screen, the "before" of a fix logged here.
    FixJournalDialog(std::vector<FixAttempt> fixes,
                     std::optional<FixOutcome> now,
                     QWidget* parent = nullptr);

    [[nodiscard]] const std::vector<FixAttempt>& fixes() const { return m_fixes; }

    /// Log a fix as the Log a fix dialog does; @p photoPath may be empty.
    /// Returns why not, if the photo cannot be read.
    [[nodiscard]] std::optional<QString>
    addFix(const QString& what, const QString& note, const QString& photoPath);

    /// A photo as kept: no wider or taller than 1280 pixels, as JPEG.
    [[nodiscard]] static std::optional<std::vector<std::byte>> photoFrom(const QString& path);

private:
    void refresh();
    void logFix();
    void showPhoto(int row);

    std::vector<FixAttempt> m_fixes;
    std::optional<FixOutcome> m_now;
    QTableWidget* m_table{nullptr};
};

} // namespace peakemi::ui
