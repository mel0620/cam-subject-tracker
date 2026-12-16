#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QVariantMap>
#include <memory>

class SubjectBoxTest : public QObject {
    Q_OBJECT
    static QQuickItem* findItem(QQuickItem* root, const QString& name) {
        if (!root || root->objectName() == name) return root;
        for (auto* child : root->childItems())
            if (auto* match = findItem(child, name)) return match;
        return nullptr;
    }
    static std::unique_ptr<QObject> create(QQmlEngine& engine, const QByteArray& body) {
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nimport QtQuick.Controls.Basic\nimport \"Palettes.js\" as Palettes\n" + body,
                          QUrl("qrc:/TestComponent.qml"));
        std::unique_ptr<QObject> object(component.create());
        if (!object) qWarning() << component.errorString();
        return object;
    }
    static QPoint centerOf(QQuickItem* item) {
        return item->mapToScene({item->width()/2, item->height()/2}).toPoint();
    }
private slots:
    void unavailableActionKeepsItsHintAndRejectsClicks() {
        QQuickWindow window;
        window.resize(320,240);
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import QtQuick.Controls.Basic
            import "Palettes.js" as Palettes
            AppButton {
                colors: Palettes.get("slate")
                fontName: "Segoe UI"
                text: "Stop"
                available: false
                disabledReason: "Choose a camera to start the feed."
                readonly property bool hintVisible: ToolTip.visible
                readonly property string shownHint: ToolTip.text
            }
        )", QUrl("qrc:/TestAppButton.qml"));
        std::unique_ptr<QObject> button(component.create());
        QVERIFY2(button, qPrintable(component.errorString()));
        auto* item = qobject_cast<QQuickItem*>(button.get());
        QVERIFY(item);
        item->setParentItem(window.contentItem());
        item->setPosition({40,60});
        item->setSize({120,36});
        QSignalSpy clicks(item, SIGNAL(clicked()));
        QVERIFY(clicks.isValid());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::mouseMove(&window, QPoint(100,78));
        QTRY_COMPARE(window.cursor().shape(), Qt::ForbiddenCursor);
        QTRY_VERIFY(item->property("hintVisible").toBool());
        QCOMPARE(item->property("shownHint").toString(), "Choose a camera to start the feed.");
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, QPoint(100,78));
        QCOMPARE(clicks.size(), 0);
        QVERIFY(item->setProperty("available", true));
        QTRY_VERIFY(!item->property("hintVisible").toBool());
        QTest::mouseMove(&window, QPoint(10,10));
        QTest::mouseMove(&window, QPoint(101,78));
        QTRY_COMPARE(window.cursor().shape(), Qt::PointingHandCursor);
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, QPoint(101,78));
        QCOMPARE(clicks.size(), 1);
    }

    void segmentsSelectByMouseAndKeyboard() {
        QQuickWindow window;
        window.resize(400,120);
        QQmlEngine engine;
        auto object = create(engine, R"(
            SegmentedControl {
                id: control
                colors: Palettes.get("slate")
                fontName: "Segoe UI"
                segments: ["Wide", "Medium", "Close"]
                currentIndex: 1
                width: 300
                disabledReason: "Turn on Auto track first."
                readonly property bool hintVisible: ToolTip.visible
                onActivated: index => control.currentIndex = index
            }
        )");
        auto* item = qobject_cast<QQuickItem*>(object.get());
        QVERIFY(item);
        item->setParentItem(window.contentItem());
        QSignalSpy activated(item, SIGNAL(activated(int)));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.requestActivate();
        QTRY_VERIFY(window.isActive());

        QTest::mouseClick(&window, Qt::LeftButton, {}, centerOf(findItem(item,"segment2")));
        QCOMPARE(item->property("currentIndex").toInt(), 2);
        // Arrow keys move focus only. A live shot changes on Space or Enter.
        QTest::keyClick(&window, Qt::Key_Left);
        QCOMPARE(activated.size(), 1);
        QTest::keyClick(&window, Qt::Key_Space);
        QCOMPARE(item->property("currentIndex").toInt(), 1);
        QTest::keyClick(&window, Qt::Key_Left);
        QTest::keyClick(&window, Qt::Key_Return);
        QCOMPARE(item->property("currentIndex").toInt(), 0);
        QCOMPARE(activated.size(), 3);

        item->setProperty("available", false);
        const auto middle = centerOf(findItem(item,"segment1"));
        QTest::mouseMove(&window, middle);
        QTRY_COMPARE(window.cursor().shape(), Qt::ForbiddenCursor);
        QTRY_VERIFY(item->property("hintVisible").toBool());
        QTest::mouseClick(&window, Qt::LeftButton, {}, middle);
        QCOMPARE(activated.size(), 3);
    }

    void shotBarShowsTheShotOnOutput_data() {
        QTest::addColumn<bool>("ready");
        QTest::addColumn<QString>("mode");
        QTest::addColumn<int>("activeShot");
        QTest::addColumn<bool>("tracking");
        QTest::addColumn<int>("segment");
        QTest::addColumn<QString>("status");
        QTest::addColumn<QString>("holdText");
        QTest::newRow("automatic") << true << "" << -1 << true << 0 << "Automatic" << "Hold shot";
        QTest::newRow("tracking off") << true << "" << -1 << false << 0
            << "Auto track is off. Showing the full wide shot." << "Hold shot";
        QTest::newRow("first preset") << true << "preset" << 0 << true << 1 << "Preset active" << "Hold shot";
        QTest::newRow("last preset") << true << "preset" << 2 << true << 3 << "Preset active" << "Hold shot";
        QTest::newRow("held") << true << "hold" << -1 << true << -1 << "Shot held" << "Resume tracking";
        QTest::newRow("not live") << false << "preset" << 1 << true << -1
            << "Start the camera and wait for live video." << "Hold shot";
    }

    void shotBarShowsTheShotOnOutput() {
        QFETCH(bool, ready);
        QFETCH(QString, mode);
        QFETCH(int, activeShot);
        QFETCH(bool, tracking);
        QFETCH(int, segment);
        QFETCH(QString, status);
        QFETCH(QString, holdText);
        QQmlEngine engine;
        auto object = create(engine, R"(
            ShotBar {
                colors: Palettes.get("slate")
                fontName: "Segoe UI"
                shotNames: ["Wide Stage", "Pulpit", "Center Stage"]
                width: 800
            }
        )");
        auto* bar = qobject_cast<QQuickItem*>(object.get());
        QVERIFY(bar);
        bar->setProperty("ready", ready);
        bar->setProperty("shotMode", mode);
        bar->setProperty("activeShot", activeShot);
        bar->setProperty("tracking", tracking);
        QCOMPARE(findItem(bar,"shotSegments")->property("currentIndex").toInt(), segment);
        QCOMPARE(findItem(bar,"shotSegments")->property("available").toBool(), ready);
        QCOMPARE(findItem(bar,"shotStatus")->property("text").toString(), status);
        QCOMPARE(findItem(bar,"holdButton")->property("text").toString(), holdText);
        QCOMPARE(findItem(bar,"holdButton")->property("available").toBool(), ready);
        QCOMPARE(findItem(bar,"savePresetButton")->property("available").toBool(), ready);
    }

    void shotBarReportsRequests() {
        QQmlEngine engine;
        auto object = create(engine, R"(
            ShotBar {
                colors: Palettes.get("slate")
                fontName: "Segoe UI"
                shotNames: ["Wide Stage", "Pulpit", "Center Stage"]
                width: 800
                ready: true
            }
        )");
        auto* bar = qobject_cast<QQuickItem*>(object.get());
        QVERIFY(bar);
        QSignalSpy recall(bar, SIGNAL(recallRequested(int)));
        QSignalSpy resume(bar, SIGNAL(resumeRequested()));
        QSignalSpy hold(bar, SIGNAL(holdRequested()));
        auto* segments = findItem(bar,"shotSegments");
        QMetaObject::invokeMethod(segments, "activated", Q_ARG(int, 2));
        QCOMPARE(recall.size(), 1);
        QCOMPARE(recall.front().front().toInt(), 1);
        QMetaObject::invokeMethod(segments, "activated", Q_ARG(int, 0));
        QCOMPARE(resume.size(), 1);
        QMetaObject::invokeMethod(findItem(bar,"holdButton"), "clicked");
        QCOMPARE(hold.size(), 1);
        bar->setProperty("shotMode", "hold");
        QMetaObject::invokeMethod(findItem(bar,"holdButton"), "clicked");
        QCOMPARE(resume.size(), 2);
        QCOMPARE(hold.size(), 1);
    }

    void panelSectionOpensFromTheKeyboard() {
        QQuickWindow window;
        window.resize(320,240);
        QQmlEngine engine;
        auto object = create(engine, R"(
            PanelSection {
                colors: Palettes.get("slate")
                fontName: "Segoe UI"
                title: "Input"
                summary: "Test camera"
                width: 300
                Text { text: "Content" }
            }
        )");
        auto* section = qobject_cast<QQuickItem*>(object.get());
        QVERIFY(section);
        section->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.requestActivate();
        QTRY_VERIFY(window.isActive());
        auto* body = findItem(section,"sectionBody");
        auto* summary = findItem(section,"sectionSummary");
        QVERIFY(!body->isVisible());
        QVERIFY(summary->isVisible());
        // Hover brightens the row and draws no box between the dividers.
        auto* header = findItem(section,"sectionHeader");
        auto* background = header->property("background").value<QQuickItem*>();
        const auto resting = summary->property("color").value<QColor>();
        QTest::mouseMove(&window, centerOf(header));
        QTRY_VERIFY(summary->property("color").value<QColor>().lightness() > resting.lightness());
        QCOMPARE(background->property("color").value<QColor>().alpha(), 0);
        QTest::keyClick(&window, Qt::Key_Tab);
        QTest::keyClick(&window, Qt::Key_Space);
        QVERIFY(body->isVisible());
        QVERIFY(!summary->isVisible());
        QTest::keyClick(&window, Qt::Key_Return);
        QVERIFY(!body->isVisible());
    }

    void shortcutListShowsTheKeysThatWork() {
        QQuickWindow window;
        window.resize(320,240);
        QQmlEngine engine;
        auto object = create(engine, R"(
            ShortcutList {
                colors: Palettes.get("slate")
                fontName: "Segoe UI"
                width: 300
                shortcuts: [{ name: "Pulpit", key: "2" }, { name: "Hold shot", key: "H" }]
            }
        )");
        auto* list = qobject_cast<QQuickItem*>(object.get());
        QVERIFY(list);
        list->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* pulpit = findItem(list,"shortcut0");
        auto* hold = findItem(list,"shortcut1");
        QVERIFY(pulpit && hold);
        QCOMPARE(pulpit->property("description").toString(), QString("Pulpit: Ctrl+2"));
        QCOMPARE(hold->property("description").toString(), QString("Hold shot: Ctrl+H"));
        list->setProperty("global", true);
        QCOMPARE(hold->property("description").toString(), QString("Hold shot: Ctrl+Alt+H"));
    }

    void plainActionHasNoOutline() {
        QQmlEngine engine;
        auto object = create(engine, R"(
            Item {
                readonly property var plain: Palettes.action(Palettes.get("slate"), "plain")
                readonly property color border: plain.border
                readonly property color fill: plain.fill
            }
        )");
        QVERIFY(object);
        QCOMPARE(object->property("border").value<QColor>().alpha(), 0);
        QCOMPARE(object->property("fill").value<QColor>().alpha(), 0);
    }

    void moreMenuWorksFromTheKeyboard() {
        QQuickWindow window;
        window.resize(600,400);
        QQmlEngine engine;
        auto object = create(engine, R"(
            Item {
                id: host
                width: 600
                height: 400
                property string theme: "slate"
                property int patterns: 0
                readonly property bool open: menu.visible
                function show() { menu.popup(host, 300, 10) }
                MoreMenu {
                    id: menu
                    colors: Palettes.get("slate")
                    fontName: "Segoe UI"
                    theme: host.theme
                    onPatternToggled: host.patterns++
                    onThemeSelected: theme => host.theme = theme
                }
            }
        )");
        auto* host = qobject_cast<QQuickItem*>(object.get());
        QVERIFY(host);
        host->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.requestActivate();
        QTRY_VERIFY(window.isActive());

        QMetaObject::invokeMethod(host, "show");
        QTRY_VERIFY(host->property("open").toBool());
        QTest::keyClick(&window, Qt::Key_Down);
        QTest::keyClick(&window, Qt::Key_Return);
        QCOMPARE(host->property("patterns").toInt(), 1);
        QTRY_VERIFY(!host->property("open").toBool());

        QMetaObject::invokeMethod(host, "show");
        QTRY_VERIFY(host->property("open").toBool());
        QTest::keyClick(&window, Qt::Key_Down);
        QTest::keyClick(&window, Qt::Key_Down);
        QTest::keyClick(&window, Qt::Key_Right);
        QTest::qWait(100);
        QTest::keyClick(&window, Qt::Key_Down);
        QTest::keyClick(&window, Qt::Key_Return);
        QCOMPARE(host->property("theme").toString(), "midnight");

        QMetaObject::invokeMethod(host, "show");
        QTRY_VERIFY(host->property("open").toBool());
        QTest::keyClick(&window, Qt::Key_Escape);
        QTRY_VERIFY(!host->property("open").toBool());
    }

    void refreshBetweenPressAndReleaseKeepsTheSelectedPerson() {
        QQuickWindow window;
        window.resize(320,240);
        QQmlEngine engine;
        QQmlComponent component(&engine,QUrl(QStringLiteral("qrc:/SubjectBox.qml")));
        const QVariantMap first{{"x",0.10},{"y",0.12},{"w",0.30},{"h",0.5},
                                {"personFrame",18},{"personIndex",2}};
        const QVariantMap second{{"x",0.60},{"y",0.18},{"w",0.28},{"h",0.45},
                                 {"personFrame",19},{"personIndex",0}};
        std::unique_ptr<QObject> button(component.createWithInitialProperties({
            {"detection",first},{"accent",QColor("#58e1ae")},{"warning",QColor("#f7cc89")},
            {"outline",QColor("#0b111d")},{"showNumber",true},
        }));
        QVERIFY2(button, qPrintable(component.errorString()));
        auto* item = qobject_cast<QQuickItem*>(button.get());
        QVERIFY(item);
        item->setParentItem(window.contentItem());
        QSignalSpy selection(item,SIGNAL(subjectSelected(int,int)));
        QVERIFY(selection.isValid());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::mouseMove(&window,QPoint(67,77));
        QTRY_COMPARE(window.cursor().shape(), Qt::PointingHandCursor);
        item->setEnabled(false);
        QTest::mouseMove(&window,QPoint(68,78));
        QTRY_COMPARE(window.cursor().shape(), Qt::ArrowCursor);
        item->setEnabled(true);
        QTest::mousePress(&window,Qt::LeftButton,Qt::NoModifier,QPoint(67,77));
        QVERIFY(item->property("pressed").toBool());
        QVERIFY(item->setProperty("detection",second));
        QCoreApplication::processEvents();
        QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,QPoint(67,77));
        QCOMPARE(selection.size(),1);
        QCOMPARE(selection.front().at(0).toInt(),18);
        QCOMPARE(selection.front().at(1).toInt(),2);
    }
    void dragZoneMapsThroughLetterboxing() {
        QQuickWindow window;
        window.resize(400,200);
        QQmlEngine engine;
        QQmlComponent component(&engine,QUrl("qrc:/StageZoneEditor.qml"));
        std::unique_ptr<QObject> editor(component.createWithInitialProperties({
            {"viewport",QRectF(0.25,0,0.5,1)},{"zone",QRectF(0,0,1,1)},{"stroke",QColor("#58e1ae")},
        }));
        QVERIFY2(editor, qPrintable(component.errorString()));
        auto* item=qobject_cast<QQuickItem*>(editor.get());
        QVERIFY(item);
        item->setParentItem(window.contentItem());
        item->setSize({400,200});
        QSignalSpy changed(item,SIGNAL(zoneSelected(QRectF)));
        QVERIFY(changed.isValid());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::mousePress(&window,Qt::LeftButton,Qt::NoModifier,QPoint(150,40));
        QTest::mouseMove(&window,QPoint(270,160));
        QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,QPoint(270,160));
        QCOMPARE(changed.size(),1);
        const auto zone=changed.front().front().toRectF();
        QVERIFY(qFuzzyCompare(zone.x(),0.25));
        QVERIFY(qFuzzyCompare(zone.y(),0.20));
        QVERIFY(qFuzzyCompare(zone.width(),0.60));
        QVERIFY(qFuzzyCompare(zone.height(),0.60));
    }
};
QTEST_MAIN(SubjectBoxTest)
#include "subject_box_test.moc"
