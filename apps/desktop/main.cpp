#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSysInfo>
#include <QTimer>
#include <windows.h>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("Cam Subject Tracker");
    app.setApplicationVersion(CST_VERSION);
    DISPLAY_DEVICEW adapter{};
    adapter.cb = sizeof(adapter);
    QQmlApplicationEngine engine;
    auto *context = engine.rootContext();
    context->setContextProperty("appVersion", app.applicationVersion());
    context->setContextProperty("systemName", QSysInfo::prettyProductName());
    context->setContextProperty("graphicsName", EnumDisplayDevicesW(nullptr, 0, &adapter, 0)
        ? QString::fromWCharArray(adapter.DeviceString) : QStringLiteral("Unavailable"));
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    if (app.arguments().contains("--smoke-test")) QTimer::singleShot(250, &app, &QGuiApplication::quit);
    return app.exec();
}
