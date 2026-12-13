// SPDX-License-Identifier: BSD-3-Clause
// Presses while pages move: a page that is popped, and every page during a back swipe, ignores
// them, and they reach what lies below (ModalRoute's IgnorePointer, widgets/routes.dart).
#include "pagenavigator.h"
#include "platformscroller.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <memory>

namespace NativeExtras {

// Every page counts what it gets: a MouseArea on the left, a TapHandler on the right. That one
// is wider than the page, because the page a pop uncovers starts a third of its width to the
// left.
static const char *const kPage = R"(
import QtQuick

Item {
    property int presses: 0
    property int clicks: 0
    MouseArea {
        x: 100; width: 100; height: 600
        onPressed: parent.presses++
        onClicked: parent.clicks++
    }
    Item {
        x: 250; width: 300; height: 600
        TapHandler {
            onPressedChanged: if (pressed) parent.parent.presses++
            onTapped: parent.parent.clicks++
        }
    }
}
)";

class LeavingPageTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void popped_data();
    void popped();
    void poppedBesideItsScroller();
    void pushedTakesPresses();
    void fingerDownBeforeThePop();
    void duringABackSwipe();
    void scrollerTheNavigatorDoesNotKnow();
    void running();

private:
    void press(bool touch, QPoint at);
    void release(bool touch, QPoint at);
    int count(QQuickItem *page, const char *what) const { return page->property(what).toInt(); }

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_navigator;
    QQuickItem *m_first = nullptr;
    QQuickItem *m_second = nullptr;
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
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_first = m_navigator->push(m_page.get(), {}, true);
    m_second = m_navigator->push(m_page.get(), {}, true);
    QVERIFY2(m_first && m_second, qPrintable(m_page->errorString()));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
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

// a finger that is down when the page is popped stays with the page
void LeavingPageTest::fingerDownBeforeThePop()
{
    press(true, QPoint(150, 300));
    QVERIFY(m_navigator->pop());
    release(true, QPoint(150, 300));
    QCOMPARE(count(m_second, "clicks"), 1);
    QCOMPARE(count(m_first, "presses"), 0);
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
