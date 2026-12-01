#include "UpdateManager.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QTest>
#include <QTimer>
#include <cstring>

namespace {
class Reply final : public QNetworkReply {
public:
    Reply(const QNetworkRequest& request, QByteArray payload, int status, QObject* parent)
        : QNetworkReply(parent), payload_(std::move(payload)) {
        setRequest(request);
        setUrl(request.url());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        if (status == 404) setError(ContentNotFoundError, "No releases");
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        QTimer::singleShot(0, this, [this] {
            emit readyRead();
            if (isFinished()) return;
            setFinished(true);
            emit finished();
        });
    }

    void abort() override {
        if (isFinished()) return;
        setError(OperationCanceledError, "Download canceled");
        setFinished(true);
        emit finished();
    }

    qint64 bytesAvailable() const override { return payload_.size() - offset_ + QIODevice::bytesAvailable(); }

protected:
    qint64 readData(char* data, qint64 maximum) override {
        const auto size = qMin<qint64>(payload_.size() - offset_, maximum);
        if (!size) return -1;
        std::memcpy(data, payload_.constData() + offset_, size);
        offset_ += size;
        return size;
    }

private:
    QByteArray payload_;
    qint64 offset_{};
};

class Feed final : public QNetworkAccessManager {
public:
    const QByteArray originalInstaller = "installer test bytes";
    QByteArray installer = originalInstaller;
    QByteArray metadata;
    int status = 200;
    QUrl lastRequest;

    void publish(const QString& version, bool draft = false, bool trustedAsset = true, bool hasDigest = true) {
        const auto name = QString("Cam-Subject-Tracker-%1-win-x64.msi").arg(version);
        const auto url = QString("https://github.com/%1/cam-subject-tracker/releases/download/v%2/%3")
            .arg(trustedAsset ? "mel0620" : "another-account", version, name);
        const auto sha256 = QCryptographicHash::hash(originalInstaller, QCryptographicHash::Sha256).toHex();
        const QJsonObject file = {
            {"name", name}, {"browser_download_url", url}, {"state", "uploaded"},
            {"size", originalInstaller.size()}, {"digest", hasDigest ? "sha256:" + QString::fromLatin1(sha256) : QString{}}
        };
        metadata = QJsonDocument(QJsonObject{
            {"tag_name", "v" + version}, {"draft", draft}, {"prerelease", false}, {"assets", QJsonArray{file}}
        }).toJson();
    }

protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest& request, QIODevice*) override {
        lastRequest = request.url();
        if (lastRequest.host() == "api.github.com") return new Reply(request, metadata, status, this);
        return new Reply(request, installer, 200, this);
    }
};
}

class UpdateManagerTest final : public QObject {
    Q_OBJECT
private slots:
    void verifiesDownloadAndRetriesCorruption() {
        Feed feed;
        feed.publish("0.5.10");
        UpdateManager updates("0.5.9", &feed);
        updates.check();
        QTRY_COMPARE(updates.state(), UpdateManager::Available);
        QCOMPARE(updates.version(), "0.5.10");
        feed.installer[0] = 'X';
        updates.download();
        QTRY_COMPARE(updates.state(), UpdateManager::Available);
        QVERIFY(updates.message().contains("checksum"));
        feed.installer = feed.originalInstaller;
        updates.download();
        QTRY_COMPARE(updates.state(), UpdateManager::Ready);
        QCOMPARE(updates.progress(), 100);
        QCOMPARE(feed.lastRequest.host(), "github.com");
    }

    void filtersNonUpgradesAndUnverifiedAssets() {
        Feed feed;
        UpdateManager updates("0.5.5", &feed);
        feed.publish("0.5.5");
        updates.check();
        QTRY_COMPARE(updates.state(), UpdateManager::Current);
        feed.publish("0.5.4");
        updates.check();
        QTRY_COMPARE(updates.state(), UpdateManager::Current);
        feed.publish("0.5.6", true);
        updates.check();
        QTRY_COMPARE(updates.state(), UpdateManager::Idle);
        feed.publish("0.5.6", false, false);
        updates.check();
        QTRY_COMPARE(updates.state(), UpdateManager::Idle);
        feed.publish("0.5.6", false, true, false);
        updates.check();
        QTRY_COMPARE(updates.state(), UpdateManager::Idle);
        feed.status = 404;
        updates.check();
        QTRY_COMPARE(updates.state(), UpdateManager::Current);
    }
};

QTEST_GUILESS_MAIN(UpdateManagerTest)
#include "update_manager_test.moc"
