#include <peakemi/ui/UpdateDialog.h>

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <utility>

namespace peakemi::ui {

bool UpdateDialog::installsHere(const ReleaseInfo& release)
{
#ifdef Q_OS_WIN
    return release.installerUrl.isValid();
#else
    Q_UNUSED(release)
    return false;
#endif
}

UpdateDialog::UpdateDialog(UpdateChecker* checker, ReleaseInfo release, QWidget* parent)
    : QDialog{parent}
    , m_checker{checker}
    , m_release{std::move(release)}
{
    setObjectName(QStringLiteral("updateDialog"));
    setWindowTitle(tr("Update PeakEmi"));
    resize(620, 480);

    auto* layout = new QVBoxLayout{this};
    auto* heading = new QLabel{tr("<b>PeakEmi %1 is available.</b> This is %2.")
                                   .arg(m_release.version, m_checker->currentVersion()),
                               this};
    layout->addWidget(heading);

    auto* notes = new QTextBrowser{this};
    notes->setObjectName(QStringLiteral("updateNotes"));
    notes->setOpenExternalLinks(true);
    notes->setMarkdown(m_release.notes.isEmpty() ? tr("No release notes.") : m_release.notes);
    layout->addWidget(notes, 1);

    m_status = new QLabel{this};
    m_status->setObjectName(QStringLiteral("updateStatus"));
    m_status->setWordWrap(true);
    m_progress = new QProgressBar{this};
    m_progress->setVisible(false);
    layout->addWidget(m_status);
    layout->addWidget(m_progress);

    auto* buttons = new QDialogButtonBox{this};
    auto* page = buttons->addButton(tr("Open the release page"), QDialogButtonBox::ActionRole);
    connect(
        page, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(m_release.page); });
    if (installsHere(m_release)) {
        m_install = buttons->addButton(tr("Download and install"), QDialogButtonBox::AcceptRole);
        m_install->setObjectName(QStringLiteral("updateInstall"));
        m_install->setDefault(true);
        // The dialog is accepted when the installer is checked, not on the click.
        disconnect(m_install, nullptr, buttons, nullptr);
        connect(m_install, &QPushButton::clicked, this, &UpdateDialog::startDownload);
        m_status->setText(tr("PeakEmi downloads the installer (%1 MB), checks it against the "
                             "release's published checksum, and then closes, updates and starts "
                             "again. Unsaved work is offered to be saved first.")
                              .arg(QLocale{}.toString(
                                  static_cast<double>(m_release.installerSize) / 1e6, 'f', 1)));
    } else {
        m_status->setText(tr("Download it from the release page and install it over this one."));
    }
    buttons->addButton(tr("Later"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::rejected, this, [this] {
        m_checker->cancelDownload();
        reject();
    });
    layout->addWidget(buttons);

    connect(
        m_checker, &UpdateChecker::downloadProgress, this, [this](qint64 received, qint64 total) {
            m_progress->setVisible(true);
            m_progress->setRange(0, total > 0 ? 1000 : 0);
            if (total > 0) {
                m_progress->setValue(static_cast<int>(received * 1000 / total));
            }
        });
    connect(m_checker, &UpdateChecker::downloaded, this, [this](const QString& path) {
        m_installerPath = path;
        m_status->setText(tr("Downloaded and checked."));
        accept();
    });
    connect(m_checker, &UpdateChecker::downloadFailed, this, [this](const QString& reason) {
        m_progress->setVisible(false);
        m_status->setText(tr("The update was not installed: %1").arg(reason));
        if (m_install != nullptr) {
            m_install->setEnabled(true);
        }
    });
}

void UpdateDialog::startDownload()
{
    m_install->setEnabled(false);
    m_progress->setVisible(true);
    m_progress->setRange(0, 0);
    m_status->setText(tr("Downloading %1…").arg(m_release.installerName));
    m_checker->download(m_release);
}

} // namespace peakemi::ui
