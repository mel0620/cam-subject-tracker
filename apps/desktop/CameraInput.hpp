#pragma once
#include <QObject>
#include <QVariantList>
#include <QTimer>
#include <QElapsedTimer>
#include <QProcess>
#include <windows.h>
#include <cfgmgr32.h>
#include <powrprof.h>

class CameraInput final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(QVariantList modes READ modes NOTIFY changed)
    Q_PROPERTY(QString preferred READ preferred NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
public:
    enum class Startup { Normal, Disabled, Temporary };
    explicit CameraInput(Startup startup,QObject* parent=nullptr);
    ~CameraInput();
    QVariantList devices() const { return devices_; }
    QVariantList modes() const { return modes_; }
    QString preferred() const { return link_; }
    QString mode() const { return mode_; }
    QString status() const { return status_; }
    bool active() const { return active_; }
    bool automatic() const { return auto_; }
    void setAutomatic(bool enabled);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectCamera(const QString& link);
    Q_INVOKABLE void selectMode(const QString& mode);
    Q_INVOKABLE void reconnect();
    Q_INVOKABLE void stop();
signals:
    void changed();
private:
    static DWORD CALLBACK notification(HCMNOTIFICATION,void*,CM_NOTIFY_ACTION,PCM_NOTIFY_EVENT_DATA,DWORD);
    static ULONG CALLBACK powerNotification(void*,ULONG,void*);
    void start();
    void closeWorker();
    void schedule();
    void save();
    QString settingsPath() const;
    QString exe_,link_,hardwareKey_,mode_="auto",status_="Select an input camera",lastError_;
    QVariantList devices_,modes_;
    QProcess scan_;
    QProcess* worker_{};
    QTimer periodic_,retry_,debounce_,watch_;
    QElapsedTimer health_;
    HCMNOTIFICATION notification_{};
    HPOWERNOTIFY power_{};
    bool active_{},auto_=true,testing_{},live_{};
    int attempts_{};
};
