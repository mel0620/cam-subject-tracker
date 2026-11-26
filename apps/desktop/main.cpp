#include <QGuiApplication>
#include "Monitor.hpp"
#include "CameraInput.hpp"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSysInfo>
#include <QTimer>
#include <QStandardPaths>
#include <windows.h>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("Cam Subject Tracker");
    app.setApplicationVersion(CST_VERSION);
    const bool exerciseOutput = app.arguments().contains("--test-output");
    if (exerciseOutput) {
        qputenv("CST_PROBE_CHANNEL", "DesktopTest." + QByteArray::number(GetCurrentProcessId()));
        QStandardPaths::setTestModeEnabled(true);
    }
    qmlRegisterType<Monitor>("CamTracker", 1, 0, "OutputMonitor");
    DISPLAY_DEVICEW adapter{};
    adapter.cb = sizeof(adapter);
    CameraInput input(exerciseOutput || app.arguments().contains("--smoke-test")
        ? CameraInput::Startup::Disabled : CameraInput::Startup::Normal);
    QQmlApplicationEngine engine;
    auto *context = engine.rootContext();
    context->setContextProperty("cameraInput",&input);
    context->setContextProperty("appVersion", app.applicationVersion());
    context->setContextProperty("systemName", QSysInfo::prettyProductName());
    context->setContextProperty("graphicsName", EnumDisplayDevicesW(nullptr, 0, &adapter, 0)
        ? QString::fromWCharArray(adapter.DeviceString) : QStringLiteral("Unavailable"));
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    if (exerciseOutput) {
        auto* root = engine.rootObjects().front();
        auto* monitor = root->findChild<Monitor*>("monitor");
        auto* button = root->findChild<QObject*>("patternButton");
        if (!monitor || !button) return 2;
        QObject::connect(monitor, &Monitor::statusChanged, &app,
            [monitor, button, seenLive = false]() mutable {
                if (!monitor->message().isEmpty()) QCoreApplication::exit(3);
                if (!seenLive && monitor->live()) {
                    seenLive = true;
                    QMetaObject::invokeMethod(button, "clicked", Qt::QueuedConnection);
                } else if (seenLive && !monitor->live() && !monitor->publishing()) {
                    QCoreApplication::exit(0);
                }
            });
        QMetaObject::invokeMethod(button, "clicked", Qt::QueuedConnection);
        QTimer::singleShot(8000, &app, [] { QCoreApplication::exit(4); });
    }
    if (app.arguments().contains("--smoke-test")) QTimer::singleShot(250, &app, &QGuiApplication::quit);
    return app.exec();
}
