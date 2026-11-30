#pragma once

#include <peakemi/ui/UpdateChecker.h>

#include <QDialog>
#include <QString>

class QLabel;
class QProgressBar;
class QPushButton;

namespace peakemi::ui {

/// A newer PeakEmi: what is new in it, and on Windows the installer fetched
/// and checked. Accepted once the installer is on disk and its checksum
/// matches; installerPath() is then the file to run.
class UpdateDialog : public QDialog
{
    Q_OBJECT

public:
    UpdateDialog(UpdateChecker* checker, ReleaseInfo release, QWidget* parent = nullptr);

    [[nodiscard]] QString installerPath() const { return m_installerPath; }

    /// Whether this platform installs from here (Windows, with an installer in
    /// the release) rather than from the release page.
    [[nodiscard]] static bool installsHere(const ReleaseInfo& release);

private:
    void startDownload();

    UpdateChecker* m_checker;
    ReleaseInfo m_release;
    QLabel* m_status{nullptr};
    QProgressBar* m_progress{nullptr};
    QPushButton* m_install{nullptr};
    QString m_installerPath;
};

} // namespace peakemi::ui
