#include <QGuiApplication>
#include "Monitor.hpp"
#include "CameraInput.hpp"
#include "Appearance.hpp"
#include "DirectorHotkeys.hpp"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSysInfo>
#include <QTimer>
#include <QStandardPaths>
#include <QFontDatabase>
#include <QDir>
#include <QIcon>
#include <QQuickWindow>
#include <windows.h>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("Cam Subject Tracker");
    app.setApplicationVersion(CST_VERSION);
    app.setWindowIcon(QIcon(":/assets/app-icon.png"));
    const auto fontId = QFontDatabase::addApplicationFont(":/assets/Geist-Regular.ttf");
    QFontDatabase::addApplicationFont(":/assets/Geist-Medium.ttf");
    QFontDatabase::addApplicationFont(":/assets/Geist-SemiBold.ttf");
    const QString uiFont = QFontDatabase::applicationFontFamilies(fontId).value(0, app.font().family());
    const auto arguments = app.arguments();
    const bool smokeTest = arguments.contains("--smoke-test");
    const bool exerciseOutput = app.arguments().contains("--test-output");
    if (exerciseOutput) {
        qputenv("CST_PROBE_CHANNEL", "DesktopTest." + QByteArray::number(GetCurrentProcessId()));
        QStandardPaths::setTestModeEnabled(true);
    }
    qmlRegisterType<Monitor>("CamTracker", 1, 0, "OutputMonitor");
    DISPLAY_DEVICEW adapter{};
    adapter.cb = sizeof(adapter);
    CameraInput input(exerciseOutput || smokeTest
        ? CameraInput::Startup::Disabled : CameraInput::Startup::Normal);
    DirectorHotkeys directorHotkeys(input);
    const QDir appData(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    const int themeIndex = arguments.indexOf("--theme");
    const auto previewTheme = smokeTest || exerciseOutput
        ? (themeIndex >= 0 ? arguments.value(themeIndex + 1, "slate") : QStringLiteral("slate")) : QString{};
    Appearance appearance(appData.filePath("appearance.ini"), previewTheme);
    QQmlApplicationEngine engine;
    auto *context = engine.rootContext();
    context->setContextProperty("uiFont", uiFont);
    context->setContextProperty("cameraInput",&input);
    context->setContextProperty("directorHotkeys",&directorHotkeys);
    context->setContextProperty("appearance",&appearance);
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
        auto* themeMenu = root->findChild<QObject*>("themeMenu");
        if (!monitor || !button || !themeMenu) return 2;
        if (!QMetaObject::invokeMethod(themeMenu, "activated", Q_ARG(int, 2)) ||
            appearance.theme() != "light") return 7;
        const QRectF testZone(0.12,0.14,0.7,0.68);
        input.setStageZone(testZone);
        input.setMaxZoom(2);
        input.setVideoQuality("contrast",35);
        input.setVideoQuality("noiseReduction",45);
        input.saveProfile("Test service");
        input.clearStageZone();
        input.setMaxZoom(1.25);
        input.resetVideoQuality();
        input.loadProfile("Test service");
        if (input.stageZone()!=testZone || input.maxZoom()!=2 || input.profileName()!="Test service" ||
            input.videoQuality().value("contrast").toInt()!=35 ||
            input.videoQuality().value("noiseReduction").toInt()!=45 ||
            input.audioOffset(1250,1100).toInt()!=150 || input.audioOffset(1100,1250).toInt()!=-150) return 8;
        auto* qualityPopup=root->findChild<QObject*>("videoQualityPopup");
        if (!qualityPopup || !QMetaObject::invokeMethod(qualityPopup,"open") ||
            !qualityPopup->property("visible").toBool()) return 9;
        QMetaObject::invokeMethod(qualityPopup,"close");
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
    if (smokeTest) {
        const int snapshotIndex = arguments.indexOf("--snapshot");
        if (snapshotIndex < 0) {
            QTimer::singleShot(250, &app, &QGuiApplication::quit);
        } else {
            auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().front());
            if (!window || arguments.value(snapshotIndex + 1).isEmpty()) return 5;
            if (arguments.contains("--compact")) window->resize(600, 760);
            if (arguments.contains("--quality-panel")) {
                auto* popup=window->findChild<QObject*>("videoQualityPopup");
                if (!popup || !QMetaObject::invokeMethod(popup,"open")) return 9;
            }
            QTimer::singleShot(600, &app, [window, file = arguments.value(snapshotIndex + 1)] {
                QCoreApplication::exit(window->grabWindow().save(file) ? 0 : 6);
            });
        }
    }
    return app.exec();
}
