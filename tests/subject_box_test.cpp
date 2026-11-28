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
        QTest::mousePress(&window,Qt::LeftButton,Qt::NoModifier,QPoint(67,77));
        QVERIFY(item->property("pressed").toBool());
        QVERIFY(item->setProperty("detection",second));
        QCoreApplication::processEvents();
        QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,QPoint(67,77));
        QCOMPARE(selection.size(),1);
        QCOMPARE(selection.front().at(0).toInt(),18);
        QCOMPARE(selection.front().at(1).toInt(),2);
    }
};
QTEST_MAIN(SubjectBoxTest)
#include "subject_box_test.moc"
