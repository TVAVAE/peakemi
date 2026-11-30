#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringView>
#include <QUrl>

#include <memory>
#include <optional>

class QFile;
class QNetworkReply;

namespace peakemi::ui {

/// A published release, as GitHub describes it.
struct ReleaseInfo
{
    QString version; ///< "0.9.1", without the tag's "v"
    QString notes;   ///< the release notes, in Markdown
    QUrl page;       ///< the release's web page
    /// The Windows installer, if the release has one.
    QString installerName;
    QUrl installerUrl;
    qint64 installerSize{0};
    /// SHA256SUMS: what a download is checked against before it is run.
    QUrl checksumsUrl;
};

/// Looks for a newer PeakEmi on GitHub and fetches its installer.
///
/// Only the public release list is read; nothing about the user, the bench or
/// the session is sent -- the request names PeakEmi and its version, nothing
/// else. A downloaded installer is kept only if its SHA-256 matches the one the
/// same release publishes in SHA256SUMS.
class UpdateChecker : public QObject
{
    Q_OBJECT

public:
    static constexpr auto LatestReleaseApi =
        "https://api.github.com/repos/TVAVAE/peakemi/releases/latest";

    explicit UpdateChecker(QString currentVersion, QObject* parent = nullptr);
    ~UpdateChecker() override;

    /// Another release list, for the tests.
    void setApiUrl(const QUrl& url) { m_apiUrl = url; }

    /// Where downloads go; the system's temporary folder unless set.
    void setDownloadDirectory(const QString& directory) { m_downloadDirectory = directory; }

    [[nodiscard]] QString currentVersion() const { return m_currentVersion; }

    /// Ask for the latest release: updateAvailable(), upToDate() or checkFailed().
    void check();

    /// Fetch the release's installer and check it: downloaded() or downloadFailed().
    void download(const ReleaseInfo& release);
    void cancelDownload();

    /// Whether @p candidate ("0.9.1", "v0.9.1") is a later version than
    /// @p current. A pre-release suffix ("-rc1") is ignored.
    [[nodiscard]] static bool isNewer(QStringView candidate, QStringView current);
    /// The release in GitHub's JSON, or nothing if it is not one.
    [[nodiscard]] static std::optional<ReleaseInfo> parseRelease(const QByteArray& json);
    /// The SHA-256 SHA256SUMS lists for @p fileName, as lower-case hex.
    [[nodiscard]] static std::optional<QByteArray> checksumFor(const QByteArray& sums,
                                                               const QString& fileName);

signals:
    void updateAvailable(const peakemi::ui::ReleaseInfo& release);
    void upToDate(const QString& latestVersion);
    void checkFailed(const QString& reason);
    void downloadProgress(qint64 received, qint64 total);
    void downloaded(const QString& path);
    void downloadFailed(const QString& reason);

private:
    [[nodiscard]] QNetworkRequest request(const QUrl& url) const;
    void fetchInstaller(const QByteArray& expectedSha256);
    void finishDownload();
    void failDownload(const QString& reason);

    QString m_currentVersion;
    QUrl m_apiUrl{QString::fromLatin1(LatestReleaseApi)};
    QString m_downloadDirectory;
    QNetworkAccessManager m_network;

    ReleaseInfo m_release;
    QPointer<QNetworkReply> m_reply;
    std::unique_ptr<QFile> m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    QByteArray m_expectedSha256;
};

} // namespace peakemi::ui
