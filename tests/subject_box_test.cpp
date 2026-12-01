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
