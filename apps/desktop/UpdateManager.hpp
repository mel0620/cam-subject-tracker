#pragma once

#include <QCryptographicHash>
#include <QNetworkAccessManager>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QVersionNumber>
#include <memory>

class UpdateManager final : public QObject {
    Q_OBJECT
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)

public:
    enum State { Idle, Checking, Current, Available, Downloading, Ready };
    Q_ENUM(State)

    explicit UpdateManager(const QString& currentVersion, QNetworkAccessManager* network = nullptr);
    State state() const { return state_; }
    QString message() const { return message_; }
    QString version() const { return update_.version; }
    int progress() const { return progress_; }
    Q_INVOKABLE void check();
    Q_INVOKABLE void download();
    Q_INVOKABLE void install();

signals:
    void changed();
    void progressChanged();

private:
    friend class UpdateManagerTest;

    struct Release {
        QString version;
        QUrl installer;
        QByteArray digest;
        qint64 bytes{};
    };
    void readRelease(const QByteArray& payload);
    void saveChunk(QNetworkReply* reply);
    void setState(State state, const QString& message = {});
    void setProgress(int progress);

    const QVersionNumber currentVersion_;
    QNetworkAccessManager defaultNetwork_;
    QNetworkAccessManager& network_;
    State state_ = Idle;
    QString message_;
    Release update_;
    std::unique_ptr<QTemporaryDir> downloadDir_;
    std::unique_ptr<QSaveFile> file_;
    QString installerPath_;
    QCryptographicHash hash_{QCryptographicHash::Sha256};
    qint64 bytesWritten_{};
    bool writeFailed_{};
    int progress_{};
};
