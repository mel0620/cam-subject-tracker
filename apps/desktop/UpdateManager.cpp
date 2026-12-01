#include "UpdateManager.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <windows.h>
#include <aclapi.h>
#include <shellapi.h>

namespace {
const QUrl ReleaseApi("https://api.github.com/repos/mel0620/cam-subject-tracker/releases/latest");
const QString DownloadRoot = "https://github.com/mel0620/cam-subject-tracker/releases/download/";
constexpr auto MetadataLimit = 512 * 1024;
constexpr qint64 InstallerLimit = 150 * 1024 * 1024;

QNetworkRequest requestFor(const QUrl& url, QNetworkRequest::RedirectPolicy policy) {
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, policy);
    request.setRawHeader("User-Agent", "Cam-Subject-Tracker");
    request.setTransferTimeout(20000);
    return request;
}

bool allowInstallerRead(const QString& directory) {
    auto path = QDir::toNativeSeparators(directory).toStdWString();
    PACL existing{};
    PSECURITY_DESCRIPTOR descriptor{};
    if (GetNamedSecurityInfoW(path.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                              nullptr, nullptr, &existing, nullptr, &descriptor) != ERROR_SUCCESS) return false;
    const std::unique_ptr<void, decltype(&LocalFree)> original(descriptor, LocalFree);
    if (!existing) return false;

    // QTemporaryDir gives the app owner private access. The elevated installer
    // and its service account also need to read the package and traverse this directory.
    BYTE systemSid[SECURITY_MAX_SID_SIZE]{}, adminsSid[SECURITY_MAX_SID_SIZE]{};
    DWORD systemSize = sizeof(systemSid), adminsSize = sizeof(adminsSid);
    if (!CreateWellKnownSid(WinLocalSystemSid, nullptr, systemSid, &systemSize) ||
        !CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, adminsSid, &adminsSize)) return false;
    EXPLICIT_ACCESSW grants[2]{};
    BuildTrusteeWithSidW(&grants[0].Trustee, systemSid);
    BuildTrusteeWithSidW(&grants[1].Trustee, adminsSid);
    for (auto& grant : grants) {
        grant.grfAccessPermissions = FILE_GENERIC_READ | FILE_GENERIC_EXECUTE;
        grant.grfAccessMode = GRANT_ACCESS;
        grant.grfInheritance = OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE;
    }
    PACL updated{};
    if (SetEntriesInAclW(2, grants, existing, &updated) != ERROR_SUCCESS) return false;
    const std::unique_ptr<void, decltype(&LocalFree)> permissions(updated, LocalFree);
    return SetNamedSecurityInfoW(path.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                 nullptr, nullptr, updated, nullptr) == ERROR_SUCCESS;
}
}

UpdateManager::UpdateManager(const QString& currentVersion, QNetworkAccessManager* network)
    : currentVersion_(QVersionNumber::fromString(currentVersion)), network_(network ? *network : defaultNetwork_) {}

void UpdateManager::setState(State state, const QString& message) {
    state_ = state;
    message_ = message;
    emit changed();
}

void UpdateManager::setProgress(int progress) {
    if (progress_ == progress) return;
    progress_ = progress;
    emit progressChanged();
}

void UpdateManager::check() {
    if (state_ == Checking || state_ == Downloading || state_ == Ready) return;
    setState(Checking, "Checking GitHub for updates…");
    auto request = requestFor(ReleaseApi, QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("Accept", "application/vnd.github+json");
    auto* reply = network_.get(request);
    reply->setReadBufferSize(MetadataLimit + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] {
        if (reply->bytesAvailable() > MetadataLimit) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 404) {
            update_ = {};
            setState(Current, "There are no published updates yet.");
        } else if (status != 200 || reply->error() != QNetworkReply::NoError) {
            setState(update_.installer.isEmpty() ? Idle : Available, "Could not check for updates. Try again later.");
        } else {
            readRelease(reply->readAll());
        }
    });
}

void UpdateManager::readRelease(const QByteArray& payload) {
    update_ = {};
    const auto release = QJsonDocument::fromJson(payload).object();
    const auto tag = release["tag_name"].toString();
    static const QRegularExpression stableTag(R"(^v([0-9]{1,5}\.[0-9]{1,5}\.[0-9]{1,5})$)");
    static const QRegularExpression digestFormat(R"(^sha256:([a-fA-F0-9]{64})$)");
    const auto version = stableTag.match(tag).captured(1);
    if (version.isEmpty() || release["draft"].toBool(true) || release["prerelease"].toBool(true)) {
        setState(Idle, "GitHub did not return a stable release.");
        return;
    }
    if (QVersionNumber::fromString(version) <= currentVersion_) {
        setState(Current, "You’re up to date.");
        return;
    }
    const auto name = QString("Cam-Subject-Tracker-%1-win-x64.msi").arg(version);
    const QUrl installer(DownloadRoot + tag + '/' + name);
    for (const auto assetValue : release["assets"].toArray()) {
        const auto asset = assetValue.toObject();
        const auto digest = digestFormat.match(asset["digest"].toString()).captured(1);
        const auto bytes = asset["size"].toInteger();
        if (asset["name"].toString() == name && asset["state"].toString() == "uploaded" &&
            QUrl(asset["browser_download_url"].toString()) == installer && !digest.isEmpty() &&
            bytes > 0 && bytes <= InstallerLimit) {
            update_ = {version, installer, QByteArray::fromHex(digest.toLatin1()), bytes};
            setState(Available, QString("Version %1 is available.").arg(version));
            return;
        }
    }
    setState(Idle, "The new release does not have a verified Windows x64 installer yet.");
}

void UpdateManager::download() {
    if (state_ != Available) return;
    downloadDir_ = std::make_unique<QTemporaryDir>();
    if (!downloadDir_->isValid()) {
        setState(Available, "Could not create a folder for the update.");
        return;
    }
    if (!allowInstallerRead(downloadDir_->path())) {
        downloadDir_.reset();
        setState(Available, "Could not give Windows Installer access to the update folder.");
        return;
    }
    installerPath_ = downloadDir_->filePath(update_.installer.fileName());
    file_ = std::make_unique<QSaveFile>(installerPath_);
    if (!file_->open(QIODevice::WriteOnly)) {
        file_.reset();
        setState(Available, "Could not save the update.");
        return;
    }
    bytesWritten_ = 0;
    writeFailed_ = false;
    hash_.reset();
    setProgress(0);
    setState(Downloading, "Downloading the Windows installer…");
    auto* reply = network_.get(requestFor(update_.installer, QNetworkRequest::NoLessSafeRedirectPolicy));
    reply->setReadBufferSize(256 * 1024);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        saveChunk(reply);
        if (writeFailed_) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError && !writeFailed_ && reply->bytesAvailable())
            saveChunk(reply);
        const bool received = reply->error() == QNetworkReply::NoError &&
                              reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
                              !writeFailed_;
        const bool verified = received && bytesWritten_ == update_.bytes && hash_.result() == update_.digest;
        const bool saved = verified && file_->commit();
        file_.reset();
        if (saved) {
            setState(Ready, "Installer verified. Close any apps using the virtual camera before installing.");
        } else {
            downloadDir_.reset();
            setProgress(0);
            setState(Available, received && !verified ? "The installer did not match the release checksum."
                                                      : "Could not download the installer. Try again.");
        }
    });
}

void UpdateManager::saveChunk(QNetworkReply* reply) {
    if (writeFailed_) return;
    const auto chunk = reply->readAll();
    if (chunk.size() > update_.bytes - bytesWritten_ || file_->write(chunk) != chunk.size()) {
        writeFailed_ = true;
        return;
    }
    hash_.addData(chunk);
    bytesWritten_ += chunk.size();
    setProgress(int(bytesWritten_ * 100 / update_.bytes));
}

void UpdateManager::install() {
    if (state_ != Ready) return;
    wchar_t systemPath[MAX_PATH]{};
    const auto length = GetSystemDirectoryW(systemPath, MAX_PATH);
    if (!length || length >= MAX_PATH) {
        setState(Ready, "Could not find Windows Installer.");
        return;
    }
    const auto executable = (QString::fromWCharArray(systemPath) + "/msiexec.exe").toStdWString();
    const auto arguments = ("/i \"" + QDir::toNativeSeparators(installerPath_) + "\" /norestart").toStdWString();
    SHELLEXECUTEINFOW launch{};
    launch.cbSize = sizeof(launch);
    launch.lpVerb = L"runas";
    launch.lpFile = executable.c_str();
    launch.lpParameters = arguments.c_str();
    launch.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&launch)) {
        setState(Ready, GetLastError() == ERROR_CANCELLED ? "Installation was canceled."
                                                         : "Could not start Windows Installer.");
        return;
    }
    downloadDir_->setAutoRemove(false);
    QCoreApplication::quit();
}
