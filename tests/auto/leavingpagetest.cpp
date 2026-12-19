// SPDX-License-Identifier: BSD-3-Clause
// Presses while pages move: a page that is popped, and every page while a back swipe's finger
// moves it or a page settles back, ignores them, and they reach what lies below (ModalRoute's
// IgnorePointer, widgets/routes.dart). Once a swipe's pop is decided, the uncovered page is live.
#include "pagenavigator.h"
#include "platformscroller.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <memory>

namespace NativeExtras {

// Every page counts what it gets: a MouseArea on the left, a TapHandler on the right.
static const char *const kPage = R"(
import QtQuick

Item {
    property int presses: 0
    property int clicks: 0
    property int cancels: 0
    property int longPresses: 0
    readonly property alias held: handler.pressed
    MouseArea {
        x: 100; width: 100; height: 600
        onPressed: parent.presses++
        onClicked: parent.clicks++
        onCanceled: parent.cancels++
    }
    Item {
        x: 250; width: 300; height: 600
        TapHandler {
            id: handler
            onPressedChanged: if (pressed) parent.parent.presses++
            onTapped: parent.parent.clicks++
            onLongPressed: parent.parent.longPresses++
        }
    }
}
)";

static const char *const kListPage = R"(
import QtQuick
import NativeExtras.Physics

Item {
    property int clicks: 0
    property PlatformScroller scroller: PlatformScroller { target: list; pressThrough: true }
    ListView {
        id: list
        anchors.fill: parent
        model: 100
        delegate: MouseArea { width: 400; height: 60; onClicked: list.parent.clicks++ }
    }
})";

class LeavingPageTest : public QObject
{
    Q_OBJECT
public slots:
    void noteClick() { ++m_clicks; }
    void popAll() { m_navigator->popToRoot(); }
    void pushAnother() { m_navigator->push(m_page.get(), {}, true); }
    void goBack() { m_navigator->goBack(); }
    void slideAnotherIn() { m_navigator->push(m_page.get()); }

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void popped_data();
    void popped();
    void secondTapOnBack_data();
    void secondTapOnBack();
    void poppedInsideAnotherNavigator();
    void dragBeyondTheEndOfAPop();
    void parallaxIsDrawn();
    void poppedBesideItsScroller();
    void pushedTakesPresses();
    void pressHeldDuringAChange_data();
    void pressHeldDuringAChange();
    void pressHeldOnAHandler_data();
    void pressHeldOnAHandler();
    void fingerHeldOnAList();
    void tapThatChangesThePage();
    void pressThatChangesThePage();
    void fingerBesideTheNavigator_data();
    void fingerBesideTheNavigator();
    void secondFingerChangesThePage();
    void tapWhileAFingerRestsBeside();
    void twoFingersLiftTogether_data();
    void twoFingersLiftTogether();
    void pressHeldUnderAnOverlay_data();
    void pressHeldUnderAnOverlay();
    void pressInAnotherWindow();
    void leavesInItsPlace_data();
    void leavesInItsPlace();
    void leavesWithItsFrameOnly();
    void nothingChanges();
    void canceledPressChangesThePage();
    void changeDuringABackSwipe();
    void wheelAndHover_data();
    void wheelAndHover();
    void wheelAndHoverDuringABackSwipe();
    void nothingIsClippedWithoutAPointer();
    void duringABackSwipe();
    void listDuringABackSwipe();
    void scrollerTheNavigatorDoesNotKnow();
    void releasedSwipeUncoversALivePage();
    void backButtonUncoversALivePage();
    void canceledSwipeKeepsThePageBelowOut();
    void running();

private:
    void press(bool touch, QPoint at);
    void release(bool touch, QPoint at);
    QQuickItem *pushPage(const char *qml, const char *name);
    int count(QQuickItem *page, const char *what) const { return page->property(what).toInt(); }
    // a list page (kListPage) under a page of kPage; returns the list page
    QQuickItem *listBelowAPage();
    // a second finger's drag upward on the list page's list at x 60: 8 moves 8 ms apart; returns
    // by how much it scrolled
    double dragListBelow(QQuickItem *listPage);
    QQuickItem *m_top = nullptr;

    QPointingDevice *m_device = nullptr;
    void makeNavigator();
    std::unique_ptr<QObject> addDrawer();

    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_navigator;
    QQuickItem *m_first = nullptr;
    QQuickItem *m_second = nullptr;
    int m_clicks = 0;
};

void LeavingPageTest::initTestCase()
{
    m_device = QTest::createTouchDevice();
}

void LeavingPageTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    m_page->setData(kPage, QUrl("leavingpagetest.qml"));
    makeNavigator();
    QVERIFY2(m_first && m_second, qPrintable(m_page->errorString()));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void LeavingPageTest::makeNavigator()
{
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_first = m_navigator->push(m_page.get(), {}, true);
    m_second = m_navigator->push(m_page.get(), {}, true);
}

// Qt Quick Controls' overlay takes the window's presses itself while a Drawer exists
std::unique_ptr<QObject> LeavingPageTest::addDrawer()
{
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\nimport QtQuick.Controls.Basic\nItem { Drawer { } }",
                      QUrl("leavingpagetest10.qml"));
    std::unique_ptr<QObject> made(component.create());
    if (auto *item = qobject_cast<QQuickItem *>(made.get()))
        item->setParentItem(m_view->contentItem());
    else
        qWarning() << component.errorString();
    return made;
}

void LeavingPageTest::cleanup()
{
    m_navigator.reset();
    m_page.reset();
    m_view.reset();
}

void LeavingPageTest::press(bool touch, QPoint at)
{
    if (touch)
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
    else
        QTest::mousePress(m_view.get(), Qt::LeftButton, {}, at);
}

void LeavingPageTest::release(bool touch, QPoint at)
{
    if (touch)
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
    else
        QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, at);
}

void LeavingPageTest::popped_data()
{
    QTest::addColumn<bool>("touch");
    QTest::addColumn<int>("x");
    QTest::newRow("touch, MouseArea") << true << 150;
    QTest::newRow("touch, TapHandler") << true << 300;
    QTest::newRow("mouse, MouseArea") << false << 150;
    QTest::newRow("mouse, TapHandler") << false << 300;
}

// the leaving page is still over the whole window, the press goes to the page it uncovers
void LeavingPageTest::popped()
{
    QFETCH(bool, touch);
    QFETCH(int, x);
    QVERIFY(m_navigator->pop());
    press(touch, QPoint(x, 300));
    QCOMPARE(count(m_second, "presses"), 0);
    QCOMPARE(count(m_first, "presses"), 1);
    release(touch, QPoint(x, 300));
    QCOMPARE(count(m_second, "clicks"), 0);
    QCOMPARE(count(m_first, "clicks"), 1);
}

// A Back button at the left edge, and beside it what passes under the finger while the page moves
static const char *const kBarPage = R"(
import QtQuick

Rectangle {
    id: page
    property int strays: 0
    signal back()
    color: "white"
    MouseArea { width: 56; height: 56; onClicked: page.back() }
    MouseArea { x: 56; width: 344; height: 56; onPressed: page.strays++ }
    Item {
        y: 100; width: 56; height: 56
        TapHandler { onTapped: page.back() }
    }
    Item {
        x: 56; y: 100; width: 344; height: 56
        TapHandler { onPressedChanged: if (pressed) page.strays++ }
    }
    Flickable {
        objectName: "list"
        y: 200; width: 400; height: 400
        contentHeight: 2000
    }
    Rectangle { x: 200; y: 250; width: 200; height: 50; color: "red" }
}
)";

void LeavingPageTest::secondTapOnBack_data()
{
    QTest::addColumn<bool>("touch");
    QTest::addColumn<int>("y");
    QTest::addColumn<int>("wait");
    for (int wait : { 50, 100, 200 }) {
        QTest::addRow("touch, MouseArea, %d ms", wait) << true << 28 << wait;
        QTest::addRow("touch, TapHandler, %d ms", wait) << true << 128 << wait;
        QTest::addRow("mouse, MouseArea, %d ms", wait) << false << 28 << wait;
    }
}

// the page that comes back takes the tap where its button will be, not where it is drawn
void LeavingPageTest::secondTapOnBack()
{
    QFETCH(bool, touch);
    QFETCH(int, y);
    QFETCH(int, wait);
    QQuickItem *pages[] = { pushPage(kBarPage, "leavingpagetest14.qml"),
                            pushPage(kBarPage, "leavingpagetest14.qml") };
    for (QQuickItem *page : pages) {
        QVERIFY(page);
        connect(page, SIGNAL(back()), this, SLOT(goBack()));
    }
    const QPoint at(28, y);
    press(touch, at);
    release(touch, at);
    QCOMPARE(m_navigator->currentItem(), pages[0]);
    QTest::qWait(wait);
    QVERIFY(m_navigator->running());
    press(touch, at);
    QTest::qWait(30); // the page moves on under the finger
    release(touch, at);
    QCOMPARE(count(pages[0], "strays"), 0);
    QCOMPARE(m_navigator->currentItem(), m_second);
}

// The outer navigator sees a press after the inner one has let it through. A mouse that has not
// moved yet: after that the leaving page is veiled and not even asked.
void LeavingPageTest::poppedInsideAnotherNavigator()
{
    PageNavigator inner;
    QQmlEngine::setContextForObject(&inner, m_view->engine()->rootContext());
    inner.setPageTransition(PageNavigator::SlideTransition);
    inner.setSize(QSizeF(400, 600));
    inner.setParentItem(m_second);
    QQuickItem *below = inner.push(m_page.get(), {}, true);
    QQuickItem *above = inner.push(m_page.get(), {}, true);
    QVERIFY(inner.pop());
    const QPoint at(150, 300);
    QMouseEvent press(QEvent::MouseButtonPress, at, m_view->mapToGlobal(at), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(m_view.get(), &press);
    QCOMPARE(count(above, "presses"), 0);
    QCOMPARE(count(below, "presses"), 1);
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, at);
}

// a finger that goes down while the page comes back and drags on when it has arrived
void LeavingPageTest::dragBeyondTheEndOfAPop()
{
    QQuickItem *page = pushPage(kBarPage, "leavingpagetest14.qml");
    QVERIFY(page && pushPage(kBarPage, "leavingpagetest14.qml"));
    auto *list = page->findChild<QQuickItem *>("list");
    QVERIFY(m_navigator->pop());
    QTest::qWait(50);
    QVERIFY(m_navigator->running());
    press(true, QPoint(390, 500)); // beyond the right edge of what is drawn
    QTRY_VERIFY(!m_navigator->running());
    for (int y = 490; y >= 400; y -= 10) {
        QTest::qWait(8);
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(390, y));
    }
    const qreal moved = list->property("contentY").toReal();
    QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(390, 380));
    QCOMPARE(list->property("contentY").toReal() - moved, 20.0);
    release(true, QPoint(390, 380));
}

// what takes touches at its final place is still drawn a third of the width to the left
void LeavingPageTest::parallaxIsDrawn()
{
    QQuickItem *page = pushPage(kBarPage, "leavingpagetest14.qml");
    QVERIFY(page);
    QVERIFY(pushPage("import QtQuick\nItem { }", "leavingpagetest15.qml"));
    const auto redFrom = [this] {
        const QImage image = m_view->grabWindow();
        const qreal scale = image.width() / 400.0;
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, int(275 * scale));
            if (c.red() > 150 && c.green() < 60)
                return x / scale;
        }
        return -1.0;
    };
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(5, 400));
    for (int x = 25; x <= 305; x += 20)
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(x, 400));
    QVERIFY(m_navigator->userGestureInProgress());
    QQuickItem *frame = page; // the route's, a child of the navigator
    while (frame->parentItem() != m_navigator.get())
        frame = frame->parentItem();
    const qreal below = frame->property("pageX").toReal();
    QVERIFY(below < -20);
    QVERIFY2(qAbs(redFrom() - (200 + below)) <= 1, qPrintable(QString::number(redFrom())));
    QCOMPARE(page->mapToScene({}).x(), 0.0);
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(305, 400));
    QTRY_VERIFY(!m_navigator->running());
    QVERIFY2(qAbs(redFrom() - 200) <= 1, qPrintable(QString::number(redFrom())));
}

// a page with a scroller over a part of it: the scroller ignores presses by itself, the rest
// of the page has to as well
void LeavingPageTest::poppedBesideItsScroller()
{
    QQmlComponent page(m_view->engine());
    page.setData(QByteArray(kPage).replace("property int presses: 0", R"(
        property int presses: 0
        property PlatformScroller scroller: PlatformScroller { target: list; pressThrough: true }
        ListView { id: list; y: 400; width: 400; height: 200 })")
                         .replace("import QtQuick", "import QtQuick\nimport NativeExtras.Physics")
                         .replace("height: 600", "height: 400"),
                 QUrl("leavingpagetest2.qml"));
    QQuickItem *third = m_navigator->push(&page, {}, true);
    QVERIFY2(third, qPrintable(page.errorString()));
    QVERIFY(m_navigator->pop());
    press(true, QPoint(150, 100));
    release(true, QPoint(150, 100));
    QCOMPARE(count(third, "presses"), 0);
    QCOMPARE(count(m_second, "clicks"), 1);
}

// Only the page on top gets them, from the start of a change.
static const char *const kWheelPage = R"(
import QtQuick

Item {
    property int turns: 0
    property alias hovered: hover.hovered
    Item {
        width: 600; height: 600
        HoverHandler { id: hover }
        WheelHandler { onWheel: parent.parent.turns++ }
    }
}
)";

void LeavingPageTest::wheelAndHover_data()
{
    QTest::addColumn<bool>("push");
    QTest::addColumn<PageNavigator::PageTransition>("transition");
    QTest::newRow("push, slide") << true << PageNavigator::SlideTransition;
    QTest::newRow("pop, slide") << false << PageNavigator::SlideTransition;
    QTest::newRow("push, fade") << true << PageNavigator::FadeTransition;
    QTest::newRow("pop, fade") << false << PageNavigator::FadeTransition;
}

void LeavingPageTest::wheelAndHover()
{
    QFETCH(bool, push);
    QFETCH(PageNavigator::PageTransition, transition);
    m_navigator->setPageTransition(transition);
    QQuickItem *below = pushPage(kWheelPage, "leavingpagetest7.qml");
    QQuickItem *above = pushPage(kWheelPage, "leavingpagetest7.qml");
    QVERIFY(below && above);
    if (push) {
        QVERIFY(m_navigator->pop(true));
        auto *component = new QQmlComponent(m_view->engine(), m_page.get());
        component->setData(kWheelPage, QUrl("leavingpagetest7.qml"));
        above = m_navigator->push(component);
    } else {
        QVERIFY(m_navigator->pop());
    }
    QQuickItem *current = push ? above : below;
    QQuickItem *other = push ? below : above;
    QTRY_VERIFY(current->mapToScene({}).x() < 250 && other->mapToScene({}).x() < 250);
    QVERIFY(m_navigator->running());
    const QPoint at(300, 300);
    QTest::mouseMove(m_view.get(), at - QPoint(20, 0)); // not where the last test left it
    QTest::mouseMove(m_view.get(), at);
    QVERIFY(current->property("hovered").toBool());
    QVERIFY(!other->property("hovered").toBool());
    QTest::wheelEvent(m_view.get(), at, QPoint(0, 120));
    QCOMPARE(count(current, "turns"), 1);
    QCOMPARE(count(other, "turns"), 0);
    QVERIFY(m_navigator->running());
    QVERIFY(other->isEnabled() && other->isVisible());
    if (push) { // and has them again once it is back
        QVERIFY(m_navigator->pop());
        QTRY_VERIFY(!m_navigator->running());
        QTest::mouseMove(m_view.get(), at + QPoint(5, 0));
        QVERIFY(other->property("hovered").toBool());
        QTest::wheelEvent(m_view.get(), at, QPoint(0, 120));
        QCOMPARE(count(other, "turns"), 1);
    }
}

void LeavingPageTest::wheelAndHoverDuringABackSwipe()
{
    QQuickItem *below = pushPage(kWheelPage, "leavingpagetest7.qml");
    QQuickItem *above = pushPage(kWheelPage, "leavingpagetest7.qml");
    QVERIFY(below && above);
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(5, 300));
    for (int x = 15; x <= 60; x += 15)
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(x, 300));
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::wheelEvent(m_view.get(), QPoint(300, 300), QPoint(0, 120));
    QCOMPARE(count(below, "turns") + count(above, "turns"), 0);
    for (int x = 50; x >= 10; x -= 10) { // back again, so that the page stays
        QTest::qWait(20);
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(x, 300));
    }
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(10, 300));
    QTRY_VERIFY(!m_navigator->running());
    QCOMPARE(m_navigator->currentItem(), above);
    QTest::wheelEvent(m_view.get(), QPoint(300, 300), QPoint(0, 120));
    QCOMPARE(count(above, "turns"), 1);
    QCOMPARE(count(below, "turns"), 0);
}

// what keeps the wheel and hovering away costs drawing time, so fingers alone do not bring it
void LeavingPageTest::nothingIsClippedWithoutAPointer()
{
    int clipped = 0;
    const auto watch = [this, &clipped](QQuickItem *page) {
        for (QQuickItem *item = page; item != m_navigator.get(); item = item->parentItem())
            connect(item, &QQuickItem::clipChanged, this, [&clipped] { ++clipped; });
    };
    watch(m_first);
    watch(m_second);
    watch(m_navigator->push(m_page.get()));
    QTRY_VERIFY(!m_navigator->running());
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(200, 300));
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(200, 300));
    QVERIFY(m_navigator->pop());
    QTRY_VERIFY(!m_navigator->running());
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(5, 300));
    for (int x = 15; x <= 300; x += 15)
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(x, 300));
    QVERIFY(m_navigator->userGestureInProgress());
    for (int x = 290; x >= 10; x -= 20) {
        QTest::qWait(8);
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(x, 300));
    }
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(10, 300));
    QTRY_VERIFY(!m_navigator->running());
    QCOMPARE(m_navigator->currentItem(), m_second);
    // beside the pages, where no item takes the finger
    m_navigator->setHeight(500);
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(200, 550));
    QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(220, 550));
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(220, 550));
    QCOMPARE(clipped, 0);
    QTest::wheelEvent(m_view.get(), QPointF(200, 300), QPoint(0, 120));
    QVERIFY(clipped > 0);
}

// a page that comes in takes presses at once
void LeavingPageTest::pushedTakesPresses()
{
    QQuickItem *third = m_navigator->push(m_page.get());
    QTRY_VERIFY(m_navigator->depth() == 3 && third->mapToScene({}).x() < 90);
    const QPoint at(third->mapToScene({}).toPoint().x() + 150, 300);
    press(true, at);
    QCOMPARE(count(third, "presses"), 1);
    release(true, at);
    QCOMPARE(count(m_second, "presses"), 0);
}

QQuickItem *LeavingPageTest::pushPage(const char *qml, const char *name)
{
    auto *component = new QQmlComponent(m_view->engine(), m_page.get());
    component->setData(qml, QUrl(name));
    QQuickItem *page = m_navigator->push(component, {}, true);
    if (!page)
        qWarning("%s", qPrintable(component->errorString()));
    return page;
}

// Neither the finger nor the mouse clicks what it held when the page changed, whether the event
// loop ran before it lifts or not.
void LeavingPageTest::pressHeldDuringAChange_data()
{
    QTest::addColumn<bool>("touch");
    QTest::addColumn<QString>("change");
    QTest::addColumn<bool>("wait");
    for (bool touch : { true, false }) {
        for (const char *change : { "push", "pop", "pop at once", "replace all" }) {
            for (bool wait : { true, false }) {
                QTest::addRow("%s, %s, %s", change, touch ? "touch" : "mouse",
                              wait ? "held on" : "lifted at once")
                        << touch << QString(change) << wait;
            }
        }
    }
}

void LeavingPageTest::pressHeldDuringAChange()
{
    QFETCH(bool, touch);
    QFETCH(QString, change);
    QFETCH(bool, wait);
    const QPointer<QQuickItem> old(m_second);
    connect(old, SIGNAL(clicksChanged()), this, SLOT(noteClick()));
    m_clicks = 0;
    press(touch, QPoint(150, 300));
    QCOMPARE(count(old, "presses"), 1);
    if (change == "push")
        QVERIFY(m_navigator->push(m_page.get()));
    else if (change == "replace all")
        QVERIFY(m_navigator->replaceAll(m_page.get()));
    else
        QVERIFY(m_navigator->pop(change == "pop at once"));
    if (wait)
        QTest::qWait(20);
    release(touch, QPoint(150, 300));
    QTest::qWait(20);
    QCOMPARE(m_clicks, 0);
    if (old)
        QCOMPARE(count(old, "cancels"), 1);
    QCOMPARE(count(m_navigator->currentItem(), "presses"), 0);
    // the next press is one like any other
    QTRY_VERIFY(!m_navigator->running());
    press(touch, QPoint(150, 300));
    release(touch, QPoint(150, 300));
    QCOMPARE(count(m_navigator->currentItem(), "clicks"), 1);
}

void LeavingPageTest::pressHeldOnAHandler_data()
{
    QTest::addColumn<bool>("touch");
    QTest::addColumn<bool>("wait");
    for (bool touch : { true, false }) {
        QTest::addRow("%s, held on", touch ? "touch" : "mouse") << touch << true;
        QTest::addRow("%s, lifted at once", touch ? "touch" : "mouse") << touch << false;
    }
}

void LeavingPageTest::pressHeldOnAHandler()
{
    QFETCH(bool, touch);
    QFETCH(bool, wait);
    press(touch, QPoint(300, 300));
    QCOMPARE(count(m_second, "presses"), 1);
    QQuickItem *over = m_navigator->push(m_page.get(), {}, true);
    if (wait) {
        QTest::qWait(1000); // past a long press
        QVERIFY(!m_second->property("held").toBool());
    }
    release(touch, QPoint(300, 300));
    QCOMPARE(count(m_second, "clicks"), 0);
    QVERIFY(!m_second->property("held").toBool());
    QCOMPARE(count(m_second, "longPresses"), 0);
    QCOMPARE(count(over, "presses"), 0);
    QVERIFY(m_navigator->pop(true));
    press(touch, QPoint(300, 300));
    release(touch, QPoint(300, 300));
    QCOMPARE(count(m_second, "clicks"), 1);
}

// The list's scroller still holds the press back, or has given it to the row.
void LeavingPageTest::fingerHeldOnAList()
{
    QQuickItem *page = pushPage(kListPage, "leavingpagetest4.qml");
    QVERIFY(page);
    for (int held : { 10, 150 }) {
        press(true, QPoint(150, 300));
        QTest::qWait(held);
        QQuickItem *over = m_navigator->push(m_page.get(), {}, true);
        release(true, QPoint(150, 300));
        QTest::qWait(150);
        QCOMPARE(count(page, "clicks"), 0);
        QCOMPARE(count(over, "presses"), 0);
        QVERIFY(m_navigator->pop(true));
    }
    press(true, QPoint(150, 300));
    release(true, QPoint(150, 300));
    QTRY_COMPARE(count(page, "clicks"), 1);
}

// The usual case: the finger or the button is up already.
void LeavingPageTest::tapThatChangesThePage()
{
    connect(m_second, SIGNAL(clicksChanged()), this, SLOT(pushAnother()));
    for (bool touch : { true, false }) {
        press(touch, QPoint(150, 300));
        release(touch, QPoint(150, 300));
        QCOMPARE(m_navigator->depth(), 3);
        QTest::qWait(20);
        QCOMPARE(count(m_second, "cancels"), 0);
        QVERIFY(m_navigator->pop(true));
    }
    QCOMPARE(count(m_second, "clicks"), 2);
}

void LeavingPageTest::pressThatChangesThePage()
{
    connect(m_second, SIGNAL(pressesChanged()), this, SLOT(pushAnother()));
    for (bool touch : { true, false }) {
        press(touch, QPoint(150, 300));
        QCOMPARE(m_navigator->depth(), 3);
        release(touch, QPoint(150, 300));
        QVERIFY(m_navigator->pop(true));
    }
    QCOMPARE(count(m_second, "clicks"), 0);
    QCOMPARE(count(m_second, "cancels"), 2);
}

void LeavingPageTest::fingerBesideTheNavigator_data()
{
    QTest::addColumn<bool>("late"); // the navigator comes when there is a scroller already
    QTest::newRow("navigator first") << false;
    QTest::newRow("scroller first") << true;
}

// in a bar, say
void LeavingPageTest::fingerBesideTheNavigator()
{
    QFETCH(bool, late);
    PlatformScroller scroller;
    if (late) {
        m_navigator.reset();
        scroller.setParentItem(m_view->contentItem());
        scroller.setPressThrough(true);
        makeNavigator();
    }
    m_navigator->setHeight(400);
    QQmlComponent bar(m_view->engine());
    bar.setData(R"(
import QtQuick
MouseArea {
    property int clicks: 0
    y: 400; width: 400; height: 200
    onClicked: clicks++
})", QUrl("leavingpagetest5.qml"));
    const std::unique_ptr<QObject> made(bar.create());
    auto *item = qobject_cast<QQuickItem *>(made.get());
    QVERIFY(item);
    item->setParentItem(m_view->contentItem());
    // a tap before, which the list's scroller holds back and sends again after its end
    QQuickItem *page = pushPage(kListPage, "leavingpagetest4.qml");
    QVERIFY(page);
    press(true, QPoint(150, 300));
    QTest::qWait(20);
    release(true, QPoint(150, 300));
    QTRY_COMPARE(count(page, "clicks"), 1);
    press(true, QPoint(150, 500));
    QVERIFY(m_navigator->push(m_page.get()));
    QTest::qWait(20);
    release(true, QPoint(150, 500));
    QCOMPARE(count(item, "clicks"), 1);
}

// in a bar, while the first one holds something in the page
void LeavingPageTest::secondFingerChangesThePage()
{
    m_navigator->setHeight(400);
    QQmlComponent bar(m_view->engine());
    bar.setData(R"(
import QtQuick
MouseArea { y: 400; width: 400; height: 200 })", QUrl("leavingpagetest6.qml"));
    const std::unique_ptr<QObject> made(bar.create());
    auto *item = qobject_cast<QQuickItem *>(made.get());
    QVERIFY(item);
    item->setParentItem(m_view->contentItem());
    auto touch = [this] { return QTest::touchEvent(m_view.get(), m_device); };
    for (int x : { 150, 300 }) { // the MouseArea and the TapHandler
        touch().press(0, QPoint(x, 300));
        touch().stationary(0).press(1, QPoint(150, 500));
        pushAnother();
        touch().stationary(0).release(1, QPoint(150, 500));
        touch().release(0, QPoint(x, 300));
        QCOMPARE(count(m_second, "clicks"), 0);
        QVERIFY(!m_second->property("held").toBool());
        QVERIFY(m_navigator->pop(true));
    }
    QCOMPARE(count(m_second, "presses"), 2);
}

// Fingers that have lifted are over: there is nothing to cancel, and the one in the bar keeps
// its press.
void LeavingPageTest::tapWhileAFingerRestsBeside()
{
    m_navigator->setHeight(400);
    QQmlComponent bar(m_view->engine());
    bar.setData(R"(
import QtQuick
MouseArea {
    property int clicks: 0
    y: 400; width: 400; height: 200
    onClicked: clicks++
})", QUrl("leavingpagetest13.qml"));
    const std::unique_ptr<QObject> made(bar.create());
    auto *item = qobject_cast<QQuickItem *>(made.get());
    QVERIFY(item);
    item->setParentItem(m_view->contentItem());
    auto touch = [this] { return QTest::touchEvent(m_view.get(), m_device); };
    touch().press(0, QPoint(150, 500));
    touch().stationary(0).press(1, QPoint(350, 300));
    touch().stationary(0).release(1, QPoint(350, 300));
    QCOMPARE(count(m_second, "clicks"), 1);
    connect(m_second, SIGNAL(clicksChanged()), this, SLOT(slideAnotherIn()));
    touch().stationary(0).press(2, QPoint(350, 300));
    touch().stationary(0).release(2, QPoint(350, 300));
    QCOMPARE(m_navigator->depth(), 3);
    touch().release(0, QPoint(150, 500));
    QCOMPARE(count(item, "clicks"), 1);
}

void LeavingPageTest::twoFingersLiftTogether_data()
{
    QTest::addColumn<bool>("drawer");
    QTest::newRow("no overlay") << false;
    QTest::newRow("under an overlay") << true;
}

// with one event: the first one's tap changes the page, so the second one's is none
void LeavingPageTest::twoFingersLiftTogether()
{
    QFETCH(bool, drawer);
    const std::unique_ptr<QObject> overlay = drawer ? addDrawer() : nullptr;
    QQuickItem *page = pushPage(R"(
import QtQuick
Item {
    id: page
    property int taps: 0
    Repeater {
        model: 2
        Item {
            x: 200 * index; width: 200; height: 600
            TapHandler { onTapped: page.taps++ }
        }
    }
})", "leavingpagetest9.qml");
    QVERIFY(page);
    const int depth = m_navigator->depth();
    connect(page, SIGNAL(tapsChanged()), this, SLOT(slideAnotherIn()));
    auto touch = [this] { return QTest::touchEvent(m_view.get(), m_device); };
    touch().press(0, QPoint(100, 300));
    touch().stationary(0).press(1, QPoint(300, 300));
    touch().release(0, QPoint(100, 300)).release(1, QPoint(300, 300));
    QCOMPARE(count(page, "taps"), 1);
    QCOMPARE(m_navigator->depth(), depth + 1);
}

void LeavingPageTest::pressHeldUnderAnOverlay_data()
{
    popped_data();
}

void LeavingPageTest::pressHeldUnderAnOverlay()
{
    QFETCH(bool, touch);
    QFETCH(int, x);
    const std::unique_ptr<QObject> overlay = addDrawer();
    press(touch, QPoint(x, 300));
    QCOMPARE(count(m_second, "presses"), 1);
    QVERIFY(m_navigator->push(m_page.get()));
    release(touch, QPoint(x, 300));
    QCOMPARE(count(m_second, "clicks"), 0);
    QVERIFY(!m_second->property("held").toBool());
}

// is not this navigator's
void LeavingPageTest::pressInAnotherWindow()
{
    QQuickView other;
    other.resize(400, 600);
    PageNavigator navigator;
    QQmlEngine::setContextForObject(&navigator, m_view->engine()->rootContext());
    navigator.setSize(QSizeF(400, 600));
    navigator.setParentItem(other.contentItem());
    QVERIFY(navigator.push(m_page.get(), {}, true));
    other.show();
    QVERIFY(QTest::qWaitForWindowExposed(&other));
    for (bool touch : { true, false }) {
        press(touch, QPoint(150, 300));
        QVERIFY(navigator.push(m_page.get()));
        release(touch, QPoint(150, 300));
    }
    QCOMPARE(count(m_second, "clicks"), 2);
    QCOMPARE(count(m_second, "cancels"), 0);
}

void LeavingPageTest::leavesInItsPlace_data()
{
    QTest::addColumn<bool>("immediate");
    QTest::addColumn<bool>("popup");
    for (bool popup : { false, true }) {
        const char *where = popup ? "popup" : "page";
        QTest::addRow("%s, at once", where) << true << popup;
        QTest::addRow("%s, after the transition", where) << false << popup;
    }
}

// The rows of a Repeater outlive what they were made by for a moment, and their bindings run as
// long as they hear of a change.
void LeavingPageTest::leavesInItsPlace()
{
    QFETCH(bool, immediate);
    QFETCH(bool, popup);
    const QByteArray table = R"(
Column {
    id: root
    property bool narrow: true
    Repeater {
        model: 3
        Item { width: 10; height: visible ? (root.narrow ? 20 : 30) : (root.narrow ? 1 : 2) }
    }
})";
    QPointer<QQuickItem> page = pushPage(
            "import QtQuick\nimport QtQuick.Controls.Basic\nItem { "
            + (popup ? "Popup { visible: true; contentItem: " + table + "}" : table) + "}",
            "leavingpagetest11.qml");
    QVERIFY(page);
    QTest::qWait(50);
    const QSignalSpy warnings(m_view->engine(), &QQmlEngine::warnings);
    QVERIFY(m_navigator->pop(immediate));
    QTRY_VERIFY(!page);
    QTest::qWait(50);
    QCOMPARE(warnings.size(), 0);
}

// a page that has another owner by then is not the navigator's to delete
void LeavingPageTest::leavesWithItsFrameOnly()
{
    QObject owner;
    QPointer<QQuickItem> page = pushPage("import QtQuick\nItem { }", "leavingpagetest12.qml");
    QVERIFY(page);
    const QPointer<QObject> frame = page->parent();
    page->setParent(&owner);
    QVERIFY(m_navigator->pop(true));
    QTRY_VERIFY(!frame);
    QVERIFY(page);
}

void LeavingPageTest::nothingChanges()
{
    press(true, QPoint(150, 300));
    QVERIFY(m_navigator->popTo(m_second));
    release(true, QPoint(150, 300));
    QCOMPARE(count(m_second, "clicks"), 1);
}

void LeavingPageTest::canceledPressChangesThePage()
{
    for (bool push : { true, false }) {
        QQuickItem *page = m_navigator->push(m_page.get(), {}, true);
        QVERIFY(page);
        connect(page, SIGNAL(cancelsChanged()), this, SLOT(popAll()));
        press(true, QPoint(150, 300));
        if (push)
            QVERIFY(m_navigator->push(m_page.get()));
        else
            QVERIFY(m_navigator->pop());
        release(true, QPoint(150, 300));
        QCOMPARE(m_navigator->depth(), 1);
        QCOMPARE(m_navigator->currentItem(), m_first);
        QCOMPARE(count(m_first, "presses"), 0);
    }
}

// the page stays under the finger that moves it
void LeavingPageTest::changeDuringABackSwipe()
{
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(5, 300));
    for (int x = 15; x <= 60; x += 15)
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(x, 300));
    QVERIFY(m_navigator->userGestureInProgress());
    QVERIFY(m_navigator->push(m_page.get()));
    QTest::qWait(600); // let go, it would be at rest by then
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(60, 300));
    QTRY_VERIFY(!m_navigator->userGestureInProgress());
}

// neither page takes a second finger while the first one swipes back
void LeavingPageTest::duringABackSwipe()
{
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(5, 300));
    for (int x = 15; x <= 60; x += 15)
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(x, 300));
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::touchEvent(m_view.get(), m_device).stationary(0).press(1, QPoint(350, 200));
    QTest::touchEvent(m_view.get(), m_device).stationary(0).release(1, QPoint(350, 200));
    QCOMPARE(count(m_second, "presses"), 0);
    QCOMPARE(count(m_first, "presses"), 0);
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(60, 300));
}

// the same with a list, whose rows are left to its scroller
void LeavingPageTest::listDuringABackSwipe()
{
    QQuickItem *page = pushPage(kListPage, "leavingpagetest8.qml");
    QVERIFY(page);
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(5, 300));
    for (int x = 15; x <= 60; x += 15)
        QTest::touchEvent(m_view.get(), m_device).move(0, QPoint(x, 300));
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::touchEvent(m_view.get(), m_device).stationary(0).press(1, QPoint(350, 200));
    QTest::touchEvent(m_view.get(), m_device).stationary(0).release(1, QPoint(350, 200));
    QCOMPARE(count(page, "clicks"), 0);
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(60, 300));
}

// A page whose list has a scroller that the page does not declare, made after the page (by C++
// code, say). The navigator's own strip competes with it, and the page ignores presses as a
// whole.
void LeavingPageTest::scrollerTheNavigatorDoesNotKnow()
{
    QQmlComponent page(m_view->engine());
    page.setData(R"(
import QtQuick

Item {
    property int clicks: 0
    property alias list: list
    ListView {
        id: list
        anchors.fill: parent
        model: 100
        delegate: Item {
            width: 400; height: 60
            MouseArea { anchors.fill: parent; onClicked: list.parent.clicks++ }
        }
    }
})",
                 QUrl("leavingpagetest3.qml"));
    QQuickItem *third = m_navigator->push(&page);
    QVERIFY2(third, qPrintable(page.errorString()));
    auto *list = third->property("list").value<QQuickItem *>();
    auto *scroller = new PlatformScroller;
    scroller->setParent(list);
    scroller->setPhysics(PlatformScroller::Bouncing);
    scroller->setTarget(list);
    scroller->setPressThrough(true);
    const auto contentY = [list] { return list->property("contentY").toDouble(); };
    const auto drag = [this](QPoint from, QPoint step) {
        QTest::touchEvent(m_view.get(), m_device).press(0, from);
        for (int i = 1; i <= 8; ++i) {
            QTest::qWait(8);
            QTest::touchEvent(m_view.get(), m_device).move(0, from + i * step);
        }
        return from + 8 * step;
    };

    // a tap on the page while it comes in hits the row under the finger
    QTRY_VERIFY(third->mapToScene({}).x() < 90);
    const QPoint row(300, 30);
    press(true, row);
    release(true, row);
    QCOMPARE(third->property("clicks").toInt(), 1);
    QTRY_COMPARE(third->mapToScene({}).x(), 0.0);

    // up from the edge strip: the list scrolls, no back swipe
    QPoint at = drag(QPoint(8, 400), QPoint(0, -12));
    QVERIFY(contentY() > 50);
    QVERIFY(!m_navigator->userGestureInProgress());
    QTest::qWait(60); // at rest, so that nothing is flung
    release(true, at);
    QTRY_VERIFY(!scroller->scrolling());

    // to the right from the edge strip: the back swipe, the list stays
    const double before = contentY();
    at = drag(QPoint(8, 400), QPoint(12, 0));
    QVERIFY(m_navigator->userGestureInProgress());
    QCOMPARE(contentY(), before);
    QTest::qWait(60);
    release(true, at); // less than half way: the page stays
    QTRY_VERIFY(!m_navigator->userGestureInProgress());
    QCOMPARE(m_navigator->depth(), 3);
    QCOMPARE(third->property("clicks").toInt(), 1);

    // popped: neither a tap nor a drag reaches the list
    QVERIFY(m_navigator->pop());
    at = drag(QPoint(300, 400), QPoint(0, -5));
    QCOMPARE(contentY(), before);
    release(true, at);
    QCOMPARE(third->property("clicks").toInt(), 1);
}

// from the start of a push, a pop or a back swipe until the pages are at rest
QQuickItem *LeavingPageTest::listBelowAPage()
{
    QQuickItem *listPage = pushPage(kListPage, "leavingpagetest11.qml");
    m_top = m_navigator->push(m_page.get(), {}, true);
    return m_top ? listPage : nullptr;
}

double LeavingPageTest::dragListBelow(QQuickItem *listPage)
{
    QQuickItem *list = nullptr;
    for (QQuickItem *child : listPage->childItems()) {
        if (child->inherits("QQuickListView"))
            list = child;
    }
    if (!list)
        return -1;
    const double before = list->property("contentY").toDouble();
    QPoint finger(60, 450);
    QTest::touchEvent(m_view.get(), m_device).press(1, finger);
    for (int i = 0; i < 8; ++i) {
        QTest::qWait(8);
        finger -= QPoint(0, 12);
        QTest::touchEvent(m_view.get(), m_device).move(1, finger);
    }
    QTest::touchEvent(m_view.get(), m_device).release(1, finger);
    return list->property("contentY").toDouble() - before;
}

// A back swipe that is let go past its middle pops the page. While the page slides out, the page
// it uncovers takes a new finger at once: its list scrolls. The leaving page takes nothing.
// (Flutter keeps every page out until the slide ends, as userGestureInProgress stays on until
// then: cupertino/route.dart, _CupertinoBackGestureController.dragEnd. Here the uncovered page
// is live as soon as the pop is decided, as after a pop by the back button.)
void LeavingPageTest::releasedSwipeUncoversALivePage()
{
    QQuickItem *listPage = listBelowAPage();
    QVERIFY(listPage);
    QPoint finger(5, 300);
    QTest::touchEvent(m_view.get(), m_device).press(0, finger);
    for (int i = 0; i < 16; ++i) {
        QTest::qWait(8);
        finger += QPoint(15, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, finger);
    }
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::touchEvent(m_view.get(), m_device).release(0, finger);
    QCOMPARE(m_navigator->depth(), 3); // the pop is decided
    QVERIFY(m_navigator->running());
    const double scrolled = dragListBelow(listPage);
    QVERIFY2(scrolled > 40, qPrintable(QStringLiteral("scrolled by %1").arg(scrolled)));
    QVERIFY(m_navigator->running()); // still during the slide
    // the leaving page, at the right, takes no tap
    const QPoint onLeaving(390, 200);
    QTest::touchEvent(m_view.get(), m_device).press(2, onLeaving);
    QTest::touchEvent(m_view.get(), m_device).release(2, onLeaving);
    QCOMPARE(count(m_top, "presses"), 0);
    QCOMPARE(count(m_top, "clicks"), 0);
}

// a pop by the back button: the same, without a gesture
void LeavingPageTest::backButtonUncoversALivePage()
{
    QQuickItem *listPage = listBelowAPage();
    QVERIFY(listPage);
    QVERIFY(m_navigator->pop());
    QVERIFY(m_navigator->running());
    const double scrolled = dragListBelow(listPage);
    QVERIFY2(scrolled > 40, qPrintable(QStringLiteral("scrolled by %1").arg(scrolled)));
    QVERIFY(m_navigator->running());
    QTest::touchEvent(m_view.get(), m_device).press(2, QPoint(390, 200));
    QTest::touchEvent(m_view.get(), m_device).release(2, QPoint(390, 200));
    QCOMPARE(count(m_top, "presses"), 0);
}

// A back swipe let go before its middle and slowly: the page settles back. Until it is in place,
// the page below takes nothing, as in Flutter.
void LeavingPageTest::canceledSwipeKeepsThePageBelowOut()
{
    QQuickItem *listPage = listBelowAPage();
    QVERIFY(listPage);
    QPoint finger(5, 300);
    QTest::touchEvent(m_view.get(), m_device).press(0, finger);
    for (int i = 0; i < 8; ++i) {
        QTest::qWait(8);
        finger += QPoint(15, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, finger);
    }
    QTest::qWait(150); // the finger rests: no fling
    QTest::touchEvent(m_view.get(), m_device).stationary(0);
    QTest::qWait(50);
    QTest::touchEvent(m_view.get(), m_device).release(0, finger);
    QCOMPARE(m_navigator->depth(), 4); // the page stays
    QVERIFY(m_navigator->running());
    const double scrolled = dragListBelow(listPage);
    QCOMPARE(scrolled, 0.0);
    QCOMPARE(listPage->property("clicks").toInt(), 0);
}

void LeavingPageTest::running()
{
    const auto running = [this] { return m_navigator->property("running"); };
    QSignalSpy changed(m_navigator.get(), SIGNAL(runningChanged()));
    QVERIFY(changed.isValid());
    QCOMPARE(running(), QVariant(false)); // pushed without an animation

    QQuickItem *third = m_navigator->push(m_page.get());
    QCOMPARE(running(), QVariant(true));
    QCOMPARE(changed.count(), 1);
    QTRY_COMPARE(running(), QVariant(false));
    QCOMPARE(third->mapToScene({}).x(), 0.0);
    QCOMPARE(changed.count(), 2); // once each, not with every frame

    QVERIFY(m_navigator->pop());
    QCOMPARE(running(), QVariant(true));
    QTRY_COMPARE(running(), QVariant(false));
    QCOMPARE(m_second->mapToScene({}).x(), 0.0);
    QCOMPARE(changed.count(), 4);

    QPoint at(8, 300);
    press(true, at);
    for (int i = 0; i < 8; ++i) {
        QTest::qWait(8);
        at += QPoint(12, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    QTest::qWait(60); // the finger rests: no animation, but the page is not at rest
    QCOMPARE(running(), QVariant(true));
    release(true, at);
    QCOMPARE(running(), QVariant(true));
    QTRY_COMPARE(running(), QVariant(false));
    QCOMPARE(changed.count(), 6);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::LeavingPageTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "leavingpagetest.moc"
