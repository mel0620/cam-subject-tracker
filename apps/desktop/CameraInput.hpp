#pragma once
#include <QObject>
#include <QVariantList>
#include <QTimer>
#include <QElapsedTimer>
#include <QProcess>
#include <QTemporaryDir>
#include <windows.h>
#include <cfgmgr32.h>
#include <powrprof.h>

class CameraInput final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(QStringList audioInputs READ audioInputs NOTIFY changed)
    Q_PROPERTY(QVariantList modes READ modes NOTIFY changed)
    Q_PROPERTY(QString preferred READ preferred NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(bool tracking READ tracking WRITE setTracking NOTIFY trackingChanged)
    Q_PROPERTY(double maxZoom READ maxZoom WRITE setMaxZoom NOTIFY trackingChanged)
    Q_PROPERTY(double movementThreshold READ movementThreshold WRITE setMovementThreshold NOTIFY trackingChanged)
    Q_PROPERTY(bool centerSubject READ centerSubject WRITE setCenterSubject NOTIFY trackingChanged)
    Q_PROPERTY(double appliedZoom READ appliedZoom NOTIFY trackingChanged)
    Q_PROPERTY(QString trackingStatus READ trackingStatus NOTIFY trackingChanged)
    Q_PROPERTY(QVariantList boxes READ boxes NOTIFY trackingChanged)
    Q_PROPERTY(bool picking READ picking WRITE setPicking NOTIFY trackingChanged)
    Q_PROPERTY(bool pickerReady READ pickerReady NOTIFY trackingChanged)
    Q_PROPERTY(bool subjectLocked READ subjectLocked NOTIFY trackingChanged)
    Q_PROPERTY(bool selectionPending READ selectionPending NOTIFY trackingChanged)
    Q_PROPERTY(int subjectCapacity READ subjectCapacity CONSTANT)
    Q_PROPERTY(QString pickerNotice READ pickerNotice NOTIFY trackingChanged)
public:
    enum class Startup { Normal, Disabled, Temporary };
    explicit CameraInput(Startup startup,QObject* parent=nullptr);
    ~CameraInput();
    QVariantList devices() const { return devices_; }
    QStringList audioInputs() const;
    QVariantList modes() const { return modes_; }
    QString preferred() const { return link_; }
    QString mode() const { return mode_; }
    QString status() const { return status_; }
    bool active() const { return active_; }
    bool automatic() const { return auto_; }
    bool tracking() const { return tracking_; }
    double maxZoom() const { return maxZoom_; }
    double movementThreshold() const { return movementThreshold_; }
    bool centerSubject() const { return centerSubject_; }
    double appliedZoom() const { return appliedZoom_; }
    QString trackingStatus() const { return trackingStatus_; }
    QVariantList boxes() const { return boxes_; }
    bool picking() const { return picking_; }
    bool pickerReady() const { return pickerReady_; }
    bool subjectLocked() const { return subjectLocked_; }
    bool selectionPending() const { return selectionPending_; }
    int subjectCapacity() const;
    QString pickerNotice() const { return pickerNotice_; }
    void setAutomatic(bool enabled);
    void setTracking(bool enabled);
    void setMaxZoom(double zoom);
    void setMovementThreshold(double threshold);
    void setCenterSubject(bool enabled);
    void setPicking(bool enabled);
    Q_INVOKABLE void lockPerson(int frame, int index);
    Q_INVOKABLE void resetSubject();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectCamera(const QString& link);
    Q_INVOKABLE void selectMode(const QString& mode);
    Q_INVOKABLE void reconnect();
    Q_INVOKABLE void stop();
signals:
    void changed();
    void trackingChanged();
private:
    static DWORD CALLBACK notification(HCMNOTIFICATION,void*,CM_NOTIFY_ACTION,PCM_NOTIFY_EVENT_DATA,DWORD);
    static ULONG CALLBACK powerNotification(void*,ULONG,void*);
    void start();
    void closeWorker();
    void schedule();
    void save();
    void writeControls();
    void clearTracking();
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
    QTemporaryDir controls_;
    bool tracking_{true};
    double maxZoom_{1.65}, appliedZoom_{1};
    double movementThreshold_{1.0};
    bool centerSubject_{};
    int revision_{}, selection_{}, personFrame_{-1}, personIndex_{-1};
    bool picking_{}, pickerReady_{}, subjectLocked_{}, selectionPending_{};
    QString trackingStatus_, pickerNotice_;
    QVariantList boxes_;
};
