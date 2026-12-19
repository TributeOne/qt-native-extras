// SPDX-License-Identifier: BSD-3-Clause
// A page that another one covers is offstage, as under Flutter's Offstage: it keeps its layout
// (a Qt Quick Controls Page keeps its header, so a list at its end stays there), and it draws
// nothing, takes no pointer, is no stop of the tab chain and is not there for assistive
// technology. A PlatformScroller whose list is not shown keeps its place until it is.
#include "pagenavigator.h"
#include "platformscroller.h"
#include "systemback_p.h"

#include <QAccessible>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QTest>

#include <memory>

namespace NativeExtras {

// a Page with a 56 high header over a list of rows of 72, 96 and 120
static const char *const kListPage = R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Physics

Page {
    property alias list: list
    property alias scroller: scroller
    header: ToolBar { objectName: "header"; height: 56 }
    ListView {
        id: list
        anchors.fill: parent
        model: 60
        delegate: Rectangle {
            required property int index
            width: ListView.view.width
            height: [72, 96, 120][index % 3]
            color: index % 2 ? "#ddd" : "#bbb"
        }
        PlatformScroller { id: scroller; target: list; pressThrough: true }
    }
})";

// what a covered page could still do: draw, take a press or the focus, be read out
static const char *const kPlainPage = R"(
import QtQuick

Item {
    property int presses: 0
    property alias field: field
    Rectangle { objectName: "red"; anchors.fill: parent; color: "red" }
    MouseArea { anchors.fill: parent; onPressed: parent.presses++ }
    TextInput {
        id: field
        objectName: "field"
        width: 200; height: 40
        activeFocusOnTab: true
        Accessible.role: Accessible.EditableText
        Accessible.name: "covered field"
    }
})";

class OffstageTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void listEndKept_data();
    void listEndKept();
    void listInTheMiddleKept();
    void coveredPageDrawsNothing();
    void coveredPageTakesNoInput();
    void coveredPageIsNotReadOut();
    void hiddenListKeepsItsPlace();
    void coveredNavigatorTakesNoSystemBack();

private:
    QQuickItem *push(const char *qml, bool immediate);
    static double offEnd(const QQuickItem *list);
    void toTheEnd(QQuickItem *list, bool finger);
    void backSwipe();
    QQuickItem *header(QQuickItem *page) const { return page->findChild<QQuickItem *>("header"); }

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<PageNavigator> m_navigator;
    std::vector<std::unique_ptr<QQmlComponent>> m_components;
};

void OffstageTest::initTestCase()
{
    m_device = QTest::createTouchDevice();
}

void OffstageTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(390, 700);
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(390, 700));
    m_navigator->setParentItem(m_view->contentItem());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void OffstageTest::cleanup()
{
    m_navigator.reset();
    m_components.clear();
    m_view.reset();
}

QQuickItem *OffstageTest::push(const char *qml, bool immediate)
{
    auto component = std::make_unique<QQmlComponent>(m_view->engine());
    component->setData(qml, QUrl("offstagetest.qml"));
    QQuickItem *page = m_navigator->push(component.get(), {}, immediate);
    if (!page)
        qWarning("%s", qPrintable(component->errorString()));
    m_components.push_back(std::move(component));
    if (!immediate && page) {
        QElapsedTimer clock;
        clock.start();
        while (m_navigator->running() && clock.elapsed() < 5000)
            QTest::qWait(10);
    }
    return page;
}

double OffstageTest::offEnd(const QQuickItem *list)
{
    return list->property("originY").toDouble() + list->property("contentHeight").toDouble()
            - list->height() - list->property("contentY").toDouble();
}

// to the end by a finger, as a person does, or by the application
void OffstageTest::toTheEnd(QQuickItem *list, bool finger)
{
    if (!finger) {
        QMetaObject::invokeMethod(list, "positionViewAtEnd");
        QTest::qWait(100);
        QMetaObject::invokeMethod(list, "positionViewAtEnd");
        QTRY_COMPARE(offEnd(list), 0.0);
        return;
    }
    for (int round = 0; round < 20 && offEnd(list) > 0.5; ++round) {
        QPoint at(200, 600);
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
        for (int step = 0; step < 10; ++step) {
            QTest::qWait(8);
            at.ry() -= 50;
            QTest::touchEvent(m_view.get(), m_device).move(0, at);
        }
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
        auto *scroller = list->findChild<PlatformScroller *>();
        QTRY_VERIFY_WITH_TIMEOUT(scroller && !scroller->scrolling(), 6000);
    }
    QCOMPARE(offEnd(list), 0.0);
}

void OffstageTest::backSwipe()
{
    QPoint finger(5, 300);
    QTest::touchEvent(m_view.get(), m_device).press(0, finger);
    for (int i = 0; i < 16; ++i) {
        QTest::qWait(8);
        finger += QPoint(15, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, finger);
    }
    QTest::touchEvent(m_view.get(), m_device).release(0, finger);
}

void OffstageTest::listEndKept_data()
{
    QTest::addColumn<bool>("finger");
    QTest::addColumn<bool>("swipe");
    QTest::newRow("flung, back button") << true << false;
    QTest::newRow("flung, back swipe") << true << true;
    QTest::newRow("positioned, back button") << false << false;
    QTest::newRow("positioned, back swipe") << false << true;
}

// The list's page keeps its header while it is covered, so the list's height and its end stay
void OffstageTest::listEndKept()
{
    QFETCH(bool, finger);
    QFETCH(bool, swipe);
    push(kPlainPage, true);
    QQuickItem *page = push(kListPage, false);
    QVERIFY(page);
    auto *list = page->property("list").value<QQuickItem *>();
    toTheEnd(list, finger);
    const double height = list->height();
    const double contentY = list->property("contentY").toDouble();
    push(kPlainPage, false);
    QTest::qWait(200);
    const bool headerKept = header(page)->isVisible();
    const double coveredHeight = list->height();
    const double coveredY = list->property("contentY").toDouble();
    if (swipe)
        backSwipe();
    else
        QVERIFY(m_navigator->pop());
    QTRY_VERIFY_WITH_TIMEOUT(!m_navigator->running(), 5000);
    QTest::qWait(1500);
    QCOMPARE(list->height(), height);
    QCOMPARE(offEnd(list), 0.0);
    QCOMPARE(list->property("contentY").toDouble(), contentY);
    // and while it was covered
    QVERIFY(headerKept);
    QCOMPARE(coveredHeight, height);
    QCOMPARE(coveredY, contentY);
}

void OffstageTest::listInTheMiddleKept()
{
    QQuickItem *page = push(kListPage, true);
    auto *list = page->property("list").value<QQuickItem *>();
    QMetaObject::invokeMethod(list, "positionViewAtIndex", Q_ARG(int, 20),
                              Q_ARG(int, 1 /* ListView.Beginning */));
    QTest::qWait(50);
    const double contentY = list->property("contentY").toDouble();
    QVERIFY(contentY > 500);
    push(kPlainPage, false);
    QTest::qWait(200);
    QVERIFY(m_navigator->pop());
    QTRY_VERIFY_WITH_TIMEOUT(!m_navigator->running(), 5000);
    QTest::qWait(500);
    QCOMPARE(list->property("contentY").toDouble(), contentY);
}

// Nothing of a covered page reaches the screen: the frame's subtree is blocked in the scene
// graph (opacity 0, as visible: false gives), so a page above it that draws no background
// shows the window's own color there.
void OffstageTest::coveredPageDrawsNothing()
{
    m_view->setColor(Qt::white);
    m_navigator->setProperty("pageColor", QColor(Qt::transparent));
    QQuickItem *covered = push(kPlainPage, true);
    push("import QtQuick\nItem {}", false);
    QQuickItem *frame = covered->parentItem();
    while (frame && frame->parentItem() != m_navigator.get())
        frame = frame->parentItem();
    QVERIFY(frame);
    QCOMPARE(frame->opacity() == 0.0 || !frame->isVisible(), true);
    const QImage image = m_view->grabWindow();
    QVERIFY(!image.isNull());
    const QColor seen = image.pixelColor(200, 350);
    QVERIFY2(seen.red() - seen.green() < 30, qPrintable(seen.name())); // the barrier's grey, no red
}

// no press, no stop of the tab chain, and the focus it had comes back with it
void OffstageTest::coveredPageTakesNoInput()
{
    QQuickItem *covered = push(kPlainPage, true);
    auto *field = covered->property("field").value<QQuickItem *>();
    field->forceActiveFocus();
    QVERIFY(field->hasActiveFocus());
    QQuickItem *top = push(kPlainPage, false);
    auto *topField = top->property("field").value<QQuickItem *>();
    topField->forceActiveFocus();
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(200, 400));
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(200, 400));
    QCOMPARE(covered->property("presses").toInt(), 0);
    QCOMPARE(top->property("presses").toInt(), 1);
    QQuickItem *item = topField;
    for (int i = 0; i < 20; ++i) {
        item = item->nextItemInFocusChain(true);
        QVERIFY(item);
        QVERIFY2(!covered->isAncestorOf(item), qPrintable(item->objectName()));
    }
    QVERIFY(m_navigator->pop());
    QTRY_VERIFY_WITH_TIMEOUT(!m_navigator->running(), 5000);
    QTRY_VERIFY(field->hasActiveFocus());
}

// the iOS and the macOS plugins leave out an interface that is invisible, with all below it
// (Qt 6.11.3, quiview_accessibility.mm createAccessibleContainer, qcocoaaccessibility.mm
// defaultUnignored)
static bool readOut(QAccessibleInterface *iface, const QString &name)
{
    if (!iface || iface->state().invisible)
        return false;
    if (iface->text(QAccessible::Name) == name)
        return true;
    for (int i = 0; i < iface->childCount(); ++i) {
        if (readOut(iface->child(i), name))
            return true;
    }
    return false;
}

void OffstageTest::coveredPageIsNotReadOut()
{
    push(kPlainPage, true);
    QAccessibleInterface *window = QAccessible::queryAccessibleInterface(m_view.get());
    QVERIFY(window);
    QVERIFY(readOut(window, "covered field"));
    QQuickItem *top = push("import QtQuick\nItem {}", false);
    QVERIFY(top);
    QVERIFY(!readOut(window, "covered field"));
    QVERIFY(m_navigator->pop());
    QTRY_VERIFY_WITH_TIMEOUT(!m_navigator->running(), 5000);
    QVERIFY(readOut(window, "covered field"));
}

// A Page that is hidden drops its header from its layout (QQuickPagePrivate::relayout reads the
// header's isVisible()), so its list grows while hidden and shrinks again when it is shown. No
// spring runs on the hidden list, and once shown it is at its end again.
void OffstageTest::hiddenListKeepsItsPlace()
{
    QQuickItem *page = push(kListPage, true);
    auto *list = page->property("list").value<QQuickItem *>();
    auto *scroller = page->property("scroller").value<PlatformScroller *>();
    toTheEnd(list, false);
    const double contentY = list->property("contentY").toDouble();
    const double height = list->height();
    page->setVisible(false);
    QCOMPARE(list->height(), height + 56);
    QTest::qWait(300);
    const bool sprang = scroller->scrolling();
    page->setVisible(true);
    QCOMPARE(list->height(), height);
    QTest::qWait(800);
    QVERIFY(!sprang);
    QCOMPARE(list->property("contentY").toDouble(), contentY);
    QCOMPARE(offEnd(list), 0.0);
}

// a navigator in a covered page is still visible, but the system's back goes past it
void OffstageTest::coveredNavigatorTakesNoSystemBack()
{
    QQuickItem *page = push("import QtQuick\nItem {}", true);
    // as QML completes them; the system's back waits for that
    static_cast<QQmlParserStatus *>(m_navigator.get())->componentComplete();
    PageNavigator inner;
    static_cast<QQmlParserStatus *>(&inner)->classBegin();
    static_cast<QQmlParserStatus *>(&inner)->componentComplete();
    QQmlEngine::setContextForObject(&inner, m_view->engine()->rootContext());
    inner.setSize(QSizeF(390, 700));
    inner.setParentItem(page);
    QQmlComponent plain(m_view->engine());
    plain.setData("import QtQuick\nItem {}", QUrl("offstagetest.qml"));
    inner.push(&plain, {}, true);
    inner.push(&plain, {}, true);
    QCOMPARE(SystemBack::instance()->target(), &inner); // the deepest one that can go back
    push("import QtQuick\nItem {}", false);
    QVERIFY(inner.isVisible());
    QCOMPARE(SystemBack::instance()->target(), m_navigator.get());
    QVERIFY(m_navigator->pop());
    QTRY_VERIFY_WITH_TIMEOUT(!m_navigator->running(), 5000);
    QCOMPARE(SystemBack::instance()->target(), &inner);
    inner.setParentItem(nullptr);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    QGuiApplication app(argc, argv);
    NativeExtras::OffstageTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "offstagetest.moc"
