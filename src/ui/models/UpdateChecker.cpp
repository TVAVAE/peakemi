#include <peakemi/ui/UpdateChecker.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

namespace peakemi::ui {
namespace {

constexpr int TransferTimeoutMs = 30000;
constexpr auto InstallerSuffix = "-windows-x64-setup.exe";
constexpr auto ChecksumsName = "SHA256SUMS";

/// "v0.9.1-rc1" as {0, 9, 1}; missing parts count as 0.
[[nodiscard]] QList<int> versionParts(QStringView version)
{
    if (version.startsWith(QLatin1Char('v')) || version.startsWith(QLatin1Char('V'))) {
        version = version.mid(1);
    }
    const auto end = version.indexOf(QLatin1Char('-'));
    if (end >= 0) {
        version = version.left(end);
    }
    const auto plus = version.indexOf(QLatin1Char('+'));
    if (plus >= 0) {
        version = version.left(plus);
    }
    QList<int> parts;
    for (const auto part : version.split(QLatin1Char('.'))) {
        bool ok = false;
        const int value = part.toInt(&ok);
        parts.append(ok ? value : 0);
    }
    while (parts.size() < 3) {
        parts.append(0);
    }
    return parts;
}

} // namespace

UpdateChecker::UpdateChecker(QString currentVersion, QObject* parent)
    : QObject{parent}
    , m_currentVersion{std::move(currentVersion)}
    , m_downloadDirectory{QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
                          QStringLiteral("/PeakEmi-update")}
{}

UpdateChecker::~UpdateChecker()
{
    cancelDownload();
}

bool UpdateChecker::isNewer(QStringView candidate, QStringView current)
{
    const auto a = versionParts(candidate);
    const auto b = versionParts(current);
    return std::lexicographical_compare(b.begin(), b.end(), a.begin(), a.end());
}

std::optional<ReleaseInfo> UpdateChecker::parseRelease(const QByteArray& json)
{
    const auto document = QJsonDocument::fromJson(json);
    if (!document.isObject()) {
        return std::nullopt;
    }
    const auto object = document.object();
    const auto tag = object.value(QStringLiteral("tag_name")).toString();
    if (tag.isEmpty()) {
        return std::nullopt;
    }
    ReleaseInfo release;
    release.version = tag.startsWith(QLatin1Char('v')) ? tag.mid(1) : tag;
    release.notes = object.value(QStringLiteral("body")).toString();
    release.page = QUrl{object.value(QStringLiteral("html_url")).toString()};
    const auto assets = object.value(QStringLiteral("assets")).toArray();
    for (const auto& value : assets) {
        const auto asset = value.toObject();
        const auto name = asset.value(QStringLiteral("name")).toString();
        const QUrl url{asset.value(QStringLiteral("browser_download_url")).toString()};
        if (name.endsWith(QLatin1String(InstallerSuffix))) {
            release.installerName = name;
            release.installerUrl = url;
            release.installerSize = asset.value(QStringLiteral("size")).toInteger();
        } else if (name == QLatin1String(ChecksumsName)) {
            release.checksumsUrl = url;
        }
    }
    return release;
}

std::optional<QByteArray> UpdateChecker::checksumFor(const QByteArray& sums,
                                                     const QString& fileName)
{
    // sha256sum's format: the hash, two characters ("  " or " *"), the name.
    for (const auto& line : sums.split('\n')) {
        const auto trimmed = line.trimmed();
        const auto space = trimmed.indexOf(' ');
        if (space != 64) {
            continue;
        }
        auto name = trimmed.mid(space).trimmed();
        if (name.startsWith('*')) {
            name = name.mid(1);
        }
        if (QString::fromUtf8(name) == fileName) {
            return trimmed.left(64).toLower();
        }
    }
    return std::nullopt;
}

QNetworkRequest UpdateChecker::request(const QUrl& url) const
{
    QNetworkRequest request{url};
    // GitHub asks for a User-Agent; PeakEmi and its version is all it is told.
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("PeakEmi/%1").arg(m_currentVersion));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(TransferTimeoutMs);
    return request;
}

void UpdateChecker::check()
{
    auto* reply = m_network.get(request(m_apiUrl));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit checkFailed(reply->errorString());
            return;
        }
        const auto release = parseRelease(reply->readAll());
        if (!release) {
            emit checkFailed(tr("GitHub's answer was not a release."));
            return;
        }
        if (isNewer(release->version, m_currentVersion)) {
            emit updateAvailable(*release);
        } else {
            emit upToDate(release->version);
        }
    });
}

void UpdateChecker::download(const ReleaseInfo& release)
{
    cancelDownload();
    m_release = release;
    if (!release.installerUrl.isValid() || release.installerName.isEmpty()) {
        emit downloadFailed(tr("PeakEmi %1 has no Windows installer.").arg(release.version));
        return;
    }
    if (!release.checksumsUrl.isValid()) {
        emit downloadFailed(tr("PeakEmi %1 publishes no checksums, so its installer cannot be "
                               "checked; download it from the release page instead.")
                                .arg(release.version));
        return;
    }
    // The checksums first: an installer is not even written to disk without one.
    auto* reply = m_network.get(request(release.checksumsUrl));
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply != m_reply) {
            return; // cancelled
        }
        m_reply = nullptr;
        if (reply->error() != QNetworkReply::NoError) {
            emit downloadFailed(reply->errorString());
            return;
        }
        const auto expected = checksumFor(reply->readAll(), m_release.installerName);
        if (!expected) {
            emit downloadFailed(
                tr("SHA256SUMS does not list %1, so it cannot be checked; download it from the "
                   "release page instead.")
                    .arg(m_release.installerName));
            return;
        }
        fetchInstaller(*expected);
    });
}

void UpdateChecker::fetchInstaller(const QByteArray& expectedSha256)
{
    if (!QDir{}.mkpath(m_downloadDirectory)) {
        emit downloadFailed(tr("Cannot create %1.").arg(m_downloadDirectory));
        return;
    }
    // The file name comes from the release, but only the name: no folder in it.
    const auto name = QFileInfo{m_release.installerName}.fileName();
    m_file = std::make_unique<QFile>(QDir{m_downloadDirectory}.filePath(name));
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const auto reason = m_file->errorString();
        m_file.reset();
        emit downloadFailed(reason);
        return;
    }
    m_hash.reset();
    m_expectedSha256 = expectedSha256;

    auto* reply = m_network.get(request(m_release.installerUrl));
    m_reply = reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        if (reply != m_reply || !m_file) {
            return;
        }
        const auto chunk = reply->readAll();
        m_hash.addData(chunk);
        if (m_file->write(chunk) != chunk.size()) {
            failDownload(m_file->errorString());
        }
    });
    connect(reply, &QNetworkReply::downloadProgress, this, &UpdateChecker::downloadProgress);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply != m_reply) {
            return;
        }
        m_reply = nullptr;
        if (reply->error() != QNetworkReply::NoError) {
            failDownload(reply->errorString());
            return;
        }
        const auto rest = reply->readAll();
        m_hash.addData(rest);
        if (m_file && m_file->write(rest) != rest.size()) {
            failDownload(m_file->errorString());
            return;
        }
        finishDownload();
    });
}

void UpdateChecker::finishDownload()
{
    if (!m_file) {
        return;
    }
    const auto path = m_file->fileName();
    m_file->close();
    m_file.reset();
    const auto actual = m_hash.result().toHex();
    if (actual != m_expectedSha256) {
        QFile::remove(path);
        emit downloadFailed(tr("The downloaded installer does not match its published "
                               "checksum, so it was deleted and not run."));
        return;
    }
    emit downloaded(path);
}

void UpdateChecker::failDownload(const QString& reason)
{
    if (m_reply) {
        auto* reply = m_reply.data();
        m_reply = nullptr;
        reply->abort();
    }
    if (m_file) {
        const auto path = m_file->fileName();
        m_file->close();
        m_file.reset();
        QFile::remove(path);
    }
    emit downloadFailed(reason);
}

void UpdateChecker::cancelDownload()
{
    if (m_reply) {
        auto* reply = m_reply.data();
        m_reply = nullptr;
        reply->abort();
    }
    if (m_file) {
        const auto path = m_file->fileName();
        m_file->close();
        m_file.reset();
        QFile::remove(path);
    }
}

} // namespace peakemi::ui
