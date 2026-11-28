#pragma once

#include "CameraInput.hpp"
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>

class DirectorHotkeys final : public QObject, private QAbstractNativeEventFilter {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
public:
    explicit DirectorHotkeys(CameraInput& camera) : camera_(camera) {
        QCoreApplication::instance()->installNativeEventFilter(this);
    }
    ~DirectorHotkeys() override {
        QCoreApplication::instance()->removeNativeEventFilter(this);
        unregisterAll();
    }
    bool enabled() const { return enabled_; }
    QString status() const { return status_; }
    void setEnabled(bool enabled) {
        if (enabled==enabled_) return;
        if (enabled) {
            constexpr int keys[]={'1','2','3','H','R'};
            for (auto key : keys) {
                if (!RegisterHotKey(nullptr, FirstId+registered_, MOD_CONTROL|MOD_ALT|MOD_NOREPEAT, key)) {
                    unregisterAll();
                    status_="A shortcut is already in use. The in-app shortcuts are still available.";
                    emit changed();
                    return;
                }
                ++registered_;
            }
        } else {
            unregisterAll();
        }
        enabled_=enabled;
        status_.clear();
        emit changed();
    }
signals:
    void changed();
private:
    static constexpr int FirstId=0x5A90;
    void unregisterAll() {
        while (registered_>0) UnregisterHotKey(nullptr,FirstId+--registered_);
    }
    bool nativeEventFilter(const QByteArray& type, void* data, qintptr*) override {
        if (!enabled_ || type!="windows_dispatcher_MSG") return false;
        const auto& event=*static_cast<const MSG*>(data);
        if (event.message!=WM_HOTKEY || event.wParam<FirstId || event.wParam>=FirstId+5) return false;
        const auto action=event.wParam-FirstId;
        if (action<3) camera_.recallShot(static_cast<int>(action));
        else if (action==3) camera_.holdShot();
        else camera_.resumeTracking();
        return true;
    }

    CameraInput& camera_;
    int registered_{};
    bool enabled_{};
    QString status_;
};
