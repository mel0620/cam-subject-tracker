#include <QGuiApplication>
#include "Monitor.hpp"
#include "CameraInput.hpp"
#include "Appearance.hpp"
#include "DirectorHotkeys.hpp"
#include "UpdateManager.hpp"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSysInfo>
#include <QTimer>
#include <QStandardPaths>
#include <QFontDatabase>
#include <QDir>
#include <QIcon>
#include <QMouseEvent>
#include <QQuickItem>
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
    if (exerciseOutput || (smokeTest && arguments.contains("--pattern"))) {
        qputenv("CST_PROBE_CHANNEL", "DesktopTest." + QByteArray::number(GetCurrentProcessId()));
        QStandardPaths::setTestModeEnabled(true);
    }
    qmlRegisterType<Monitor>("CamTracker", 1, 0, "OutputMonitor");
    qmlRegisterUncreatableType<UpdateManager>("CamTracker", 1, 0, "UpdateState", "Use the app update manager");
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
    UpdateManager updates(app.applicationVersion());
    QTimer updateTimer;
    if (!smokeTest && !exerciseOutput) {
        QTimer::singleShot(3000, &updates, &UpdateManager::check);
        QObject::connect(&updateTimer, &QTimer::timeout, &updates, &UpdateManager::check);
        updateTimer.start(6 * 60 * 60 * 1000);
    }
    QQmlApplicationEngine engine;
    auto *context = engine.rootContext();
    context->setContextProperty("uiFont", uiFont);
    context->setContextProperty("cameraInput",&input);
    context->setContextProperty("directorHotkeys",&directorHotkeys);
    context->setContextProperty("appearance",&appearance);
    context->setContextProperty("updates", &updates);
    context->setContextProperty("appVersion", app.applicationVersion());
    context->setContextProperty("systemName", QSysInfo::prettyProductName());
    context->setContextProperty("graphicsName", EnumDisplayDevicesW(nullptr, 0, &adapter, 0)
        ? QString::fromWCharArray(adapter.DeviceString) : QStringLiteral("Unavailable"));
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    if (exerciseOutput) {
        auto* root = engine.rootObjects().front();
        auto* monitor = root->findChild<Monitor*>("monitor");
        auto* moreMenu = root->findChild<QObject*>("moreMenu");
        auto* outputBadge = root->findChild<QObject*>("outputBadge");
        auto* window = qobject_cast<QQuickWindow*>(root);
        auto* unavailable = root->findChild<QQuickItem*>("selectSubjectButton");
        if (!monitor || !moreMenu || !outputBadge || !window || !unavailable) return 2;
        QTimer::singleShot(150, &app, [window, unavailable] {
            const auto point = unavailable->mapToScene({unavailable->width()/2, unavailable->height()/2});
            QMouseEvent hover(QEvent::MouseMove, point, window->mapToGlobal(point.toPoint()),
                              Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(window, &hover);
            if (unavailable->property("available").toBool() || !unavailable->property("disabledHovered").toBool() ||
                window->cursor().shape() != Qt::ForbiddenCursor) QCoreApplication::exit(19);
        });
        if (!QMetaObject::invokeMethod(moreMenu, "themeSelected", Q_ARG(QString, "light")) ||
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
        auto* updatePopup = root->findChild<QObject*>("updatePopup");
        if (!updatePopup || !QMetaObject::invokeMethod(updatePopup, "open") ||
            !updatePopup->property("visible").toBool()) return 14;
        QMetaObject::invokeMethod(updatePopup, "close");
        auto* donatePopup = root->findChild<QObject*>("donatePopup");
        if (!donatePopup || !QMetaObject::invokeMethod(donatePopup, "open") ||
            !donatePopup->property("visible").toBool() ||
            donatePopup->property("internationalLink").toUrl() != QUrl("https://buymeacoffee.com/rommelcuneta")) return 17;
        auto* donationContent = donatePopup->property("contentItem").value<QObject*>();
        auto* donationQr = donationContent ? donationContent->findChild<QObject*>("donationQr") : nullptr;
        const QStringList codes{"maya.jpg", "gcash.jpg", "maribank.jpg"};
        for (int i = 0; i < codes.size(); ++i) {
            const auto resource = "/assets/donate/" + codes[i];
            if (!donationQr || !donatePopup->setProperty("selectedMethod", i) ||
                donationQr->property("source").toUrl() != QUrl("qrc:" + resource) ||
                QImage(':' + resource).isNull()) return 18;
        }
        QMetaObject::invokeMethod(donatePopup, "close");
        const auto activity = std::make_shared<cst::ConsumerActivity>(
            qEnvironmentVariable("CST_PROBE_CHANNEL").toStdWString(), cst::ConsumerActivity::Role::Report);
        auto* checkStatus = new QTimer(&app);
        QObject::connect(checkStatus, &QTimer::timeout, &app,
            [monitor, moreMenu, outputBadge, activity, phase = 0]() mutable {
                if (!monitor->message().isEmpty()) { QCoreApplication::exit(3); return; }
                if (phase == 1 || phase == 2) activity->reportFrame();
                const auto label = outputBadge->property("label").toString();
                const auto disconnected = monitor->registered() ? "Output disconnected" : "Virtual camera unavailable";
                if (phase == 0 && monitor->live()) {
                    if (label != disconnected || monitor->outputConnected()) { QCoreApplication::exit(10); return; }
                    phase = 1;
                } else if (phase == 1 && monitor->outputConnected()) {
                    if (label != "Output connected") { QCoreApplication::exit(11); return; }
                    phase = 2;
                    QMetaObject::invokeMethod(moreMenu, "patternToggled", Qt::QueuedConnection);
                } else if (phase == 2 && !monitor->live() && !monitor->publishing()) {
                    if (label != "Output on standby") { QCoreApplication::exit(12); return; }
                    phase = 3;
                } else if (phase == 3 && !monitor->outputConnected()) {
                    QCoreApplication::exit(label == disconnected ? 0 : 13);
                }
            });
        checkStatus->start(50);
        QMetaObject::invokeMethod(moreMenu, "patternToggled", Qt::QueuedConnection);
        QTimer::singleShot(8000, &app, [] { QCoreApplication::exit(4); });
    }
    if (smokeTest) {
        const int snapshotIndex = arguments.indexOf("--snapshot");
        if (arguments.contains("--check-update-feed")) {
            QObject::connect(&updates, &UpdateManager::changed, &app, [&updates] {
                if (updates.state() == UpdateManager::Checking) return;
                QCoreApplication::exit(updates.state() == UpdateManager::Current ||
                                       updates.state() == UpdateManager::Available ? 0 : 15);
            });
            QTimer::singleShot(0, &updates, &UpdateManager::check);
            QTimer::singleShot(25000, &app, [] { QCoreApplication::exit(16); });
        } else if (arguments.contains("--check-layout")) {
            // The preview and shot bar must be fully visible before any scrolling.
            auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().front());
            if (!window) return 5;
            const QList<QSize> sizes{{1230,820}, {900,560}, {889,560}, {600,760}, {520,560},
                                     {1366,697}, {1920,1009}, {2560,1369}, {3440,1369}};
            auto* step = new QTimer(&app);
            QObject::connect(step, &QTimer::timeout, &app, [window, sizes, index = -1]() mutable {
                const QRectF frame(QPointF(), QSizeF(window->size()));
                for (const char* name : {"stage", "shotBar"}) {
                    const auto* item = window->findChild<QQuickItem*>(name);
                    if (!item || (index >= 0 && !frame.contains(item->mapRectToScene(item->boundingRect())))) {
                        qWarning("%s is outside the window at %d x %d", name, window->width(), window->height());
                        QCoreApplication::exit(20);
                        return;
                    }
                }
                if (index >= 0 && window->width() >= 1200) {
                    // Side by side, the controls line up with the preview and the panel sits next to it.
                    const auto area = [window](const char* name) {
                        const auto* item = window->findChild<QQuickItem*>(name);
                        return item ? item->mapRectToScene(item->boundingRect()) : QRectF();
                    };
                    const auto stage = area("stage"), bar = area("shotBar"), panel = area("sidePanel");
                    if (std::abs(bar.left()-stage.left()) > 1.5 || std::abs(bar.right()-stage.right()) > 1.5 ||
                        std::abs(panel.left()-stage.right()-20) > 1.5 ||
                        // The preview grows until it runs out of width or height.
                        (panel.width() > 321 && window->height()-bar.bottom() > 24)) {
                        qWarning("Controls do not line up with the preview at %d x %d", window->width(), window->height());
                        QCoreApplication::exit(21);
                        return;
                    }
                }
                if (++index == sizes.size()) QCoreApplication::exit(0);
                else window->resize(sizes[index]);
            });
            step->start(200);
        } else if (snapshotIndex < 0) {
            QTimer::singleShot(250, &app, &QGuiApplication::quit);
        } else {
            auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().front());
            if (!window || arguments.value(snapshotIndex + 1).isEmpty()) return 5;
            if (arguments.contains("--compact")) window->resize(600, 760);
            const int sizeIndex = arguments.indexOf("--size");
            if (sizeIndex >= 0) {
                const auto size = arguments.value(sizeIndex + 1).split('x');
                if (size.size() != 2) return 5;
                window->resize(size[0].toInt(), size[1].toInt());
            }
            if (arguments.contains("--pattern"))
                QMetaObject::invokeMethod(window->findChild<QObject*>("moreMenu"), "patternToggled");
            if (arguments.contains("--more-menu"))
                QTimer::singleShot(300, window, [window] {
                    QMetaObject::invokeMethod(window->findChild<QObject*>("moreButton"), "clicked");
                });
            const int sectionIndex = arguments.indexOf("--section");
            if (sectionIndex >= 0) {
                auto* section = window->findChild<QObject*>(arguments.value(sectionIndex + 1));
                if (!section) return 9;
                section->setProperty("expanded", true);
            }
            if (arguments.contains("--quality-panel") || arguments.contains("--donate-panel")) {
                const char* name = arguments.contains("--donate-panel") ? "donatePopup" : "videoQualityPopup";
                auto* popup=window->findChild<QObject*>(name);
                if (!popup || !QMetaObject::invokeMethod(popup,"open")) return 9;
            }
            QTimer::singleShot(600, &app, [window, file = arguments.value(snapshotIndex + 1)] {
                QCoreApplication::exit(window->grabWindow().save(file) ? 0 : 6);
            });
        }
    }
    return app.exec();
}
