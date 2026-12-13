// SPDX-License-Identifier: BSD-3-Clause
// The back swipe of a page that declares its scroller, where the scroller is not under the
// finger: on a bar above the list, or over it. Flutter's strip lies over the whole page.
#include "pagenavigator.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QTest>

#include <memory>

namespace NativeExtras {

static const char *const kPage = R"(
import QtQuick
import NativeExtras.Navigation
import NativeExtras.Physics

Item {
    id: page
    property bool over: false // the bar lies over the list, else above it
    property bool pressThrough: true
    property bool allowed: true
    property int refusals: 0
    property int barClicks: 0
    property int rowClicks: 0
    property bool handles: false
    property int handleMoves: 0
    property alias contentY: list.contentY
    property PlatformScroller scroller: PlatformScroller {
        target: list
        pressThrough: page.pressThrough
        onTapped: page.rowClicks++
    }
    PageNavigator.canPop: allowed
    PageNavigator.onPopRefused: refusals++
    ListView {
        id: list
        y: page.over ? 0 : 60
        width: 400; height: 600 - y
        model: 100
        delegate: Item {
            width: 400; height: 60
            MouseArea {
                anchors.fill: parent
                enabled: page.pressThrough
                onClicked: page.rowClicks++
            }
            // follows its finger sideways and keeps it
            MouseArea {
                width: 20; height: 60
                visible: page.handles
                preventStealing: true
                PlatformScroller.pressAtOnce: true
                onPositionChanged: page.handleMoves++
            }
        }
    }
    Rectangle {
        width: 400; height: 60
        MouseArea { anchors.fill: parent; onClicked: page.barClicks++ }
    }
}
)";

class BarSwipeTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { m_device = QTest::createTouchDevice(); }
    void init();
    void cleanup();
    void swipe_data();
    void swipe();
    void tapOnTheBar();
    void verticalDragOnTheBar();
    void fingerOnTheListKeepsItsTouch();
    void handleInTheListKeepsItsFinger();
    void refused();
    void nextSwipeWhileAPageGoes_data();
    void nextSwipeWhileAPageGoes();

private:
    void make(bool over, bool pressThrough);
    void press(bool touch, QPoint at);
    void move(bool touch, QPoint at);
    void release(bool touch, QPoint at);
    double x() const { return m_second->mapToScene({}).x(); }
    int count(const char *name) const { return m_second->property(name).toInt(); }

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_navigator;
    QPointer<QQuickItem> m_second;
};

void BarSwipeTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    m_page->setData(kPage, QUrl("barswipetest.qml"));
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->componentComplete();
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void BarSwipeTest::cleanup()
{
    m_navigator.reset();
    m_page.reset();
    m_view.reset();
}

void BarSwipeTest::make(bool over, bool pressThrough)
{
    const QVariantMap properties { { "over", over }, { "pressThrough", pressThrough } };
    QVERIFY2(m_navigator->push(m_page.get(), properties, true), qPrintable(m_page->errorString()));
    m_second = m_navigator->push(m_page.get(), properties, true);
    QVERIFY(m_second);
    QTest::qWait(20); // laid out
}

void BarSwipeTest::press(bool touch, QPoint at)
{
    if (touch)
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
    else
        QTest::mousePress(m_view.get(), Qt::LeftButton, {}, at);
}

void BarSwipeTest::move(bool touch, QPoint at)
{
    if (touch)
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    else
        QTest::mouseMove(m_view.get(), at);
    QTest::qWait(8);
}

void BarSwipeTest::release(bool touch, QPoint at)
{
    QTest::qWait(60); // at rest: the position decides
    if (touch)
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
    else
        QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, at);
}

void BarSwipeTest::swipe_data()
{
    QTest::addColumn<bool>("touch");
    QTest::addColumn<bool>("over");
    QTest::addColumn<bool>("pressThrough");
    QTest::addColumn<int>("y");
    for (bool touch : { true, false }) {
        for (bool over : { false, true }) {
            for (bool through : { true, false }) {
                for (int y : { 30, 300 }) {
                    QTest::addRow("%s, %s, bar %s the list, %s", touch ? "touch" : "mouse",
                                  y < 60 ? "on the bar" : "on the list", over ? "over" : "above",
                                  through ? "pressThrough" : "taps")
                            << touch << over << through << y;
                }
            }
        }
    }
}

// the page follows the finger from the slop on, and goes; nothing under it is clicked
void BarSwipeTest::swipe()
{
    QFETCH(bool, touch);
    QFETCH(bool, over);
    QFETCH(bool, pressThrough);
    QFETCH(int, y);
    make(over, pressThrough);
    press(touch, QPoint(8, y));
    for (int x = 12; x <= 300; x += 12)
        move(touch, QPoint(x, y));
    QVERIFY(m_navigator->userGestureInProgress());
    QVERIFY2(x() > 240 && x() < 300, qPrintable(QString::number(x())));
    QCOMPARE(count("barClicks") + count("rowClicks"), 0);
    release(touch, QPoint(300, y));
    QTRY_COMPARE(m_navigator->depth(), 1);
    QTRY_VERIFY(!m_navigator->userGestureInProgress());
}

void BarSwipeTest::tapOnTheBar()
{
    make(true, true);
    for (bool touch : { true, false }) {
        press(touch, QPoint(8, 30));
        release(touch, QPoint(8, 30));
    }
    QTRY_COMPARE(count("barClicks"), 2);
    QCOMPARE(x(), 0.0);
}

void BarSwipeTest::verticalDragOnTheBar()
{
    make(false, true);
    press(true, QPoint(8, 10));
    for (int y = 14; y <= 50; y += 4)
        move(true, QPoint(8, y));
    for (int x = 20; x <= 200; x += 12)
        move(true, QPoint(x, 50));
    QVERIFY(!m_navigator->userGestureInProgress());
    release(true, QPoint(200, 50));
    QCOMPARE(m_navigator->depth(), 2);
}

// the scroller decides about its own touches: once it scrolls, no swipe begins
void BarSwipeTest::fingerOnTheListKeepsItsTouch()
{
    make(false, true);
    press(true, QPoint(8, 400));
    for (int y = 390; y >= 300; y -= 10)
        move(true, QPoint(8, y));
    QVERIFY(m_second->property("contentY").toReal() > 0);
    for (int x = 20; x <= 300; x += 20)
        move(true, QPoint(x, 300));
    QVERIFY(!m_navigator->userGestureInProgress());
    QCOMPARE(x(), 0.0);
    release(true, QPoint(300, 300));
}

// the scroller leaves the touch to such an item, and the navigator does not take it either
void BarSwipeTest::handleInTheListKeepsItsFinger()
{
    make(false, true);
    m_second->setProperty("handles", true);
    press(true, QPoint(8, 300));
    for (int x = 12; x <= 300; x += 12)
        move(true, QPoint(x, 300));
    QVERIFY(!m_navigator->userGestureInProgress());
    QVERIFY(count("handleMoves") > 20);
    release(true, QPoint(300, 300));
    QCOMPARE(m_navigator->depth(), 2);
}

void BarSwipeTest::refused()
{
    make(false, true);
    m_second->setProperty("allowed", false);
    press(true, QPoint(8, 30));
    for (int x = 12; x <= 300; x += 12)
        move(true, QPoint(x, 30));
    QCOMPARE(count("refusals"), 1);
    QCOMPARE(x(), 0.0);
    release(true, QPoint(300, 30));
    QCOMPARE(m_navigator->depth(), 2);
    QCOMPARE(count("barClicks"), 0);
}

void BarSwipeTest::nextSwipeWhileAPageGoes_data()
{
    QTest::addColumn<bool>("over");
    QTest::addColumn<int>("y");
    QTest::newRow("on the list") << false << 300;
    QTest::newRow("on the bar above it") << false << 30;
    QTest::newRow("on the bar over it") << true << 30;
}

// while the page swiped away still goes, the next one follows a finger from the touch down on
void BarSwipeTest::nextSwipeWhileAPageGoes()
{
    QFETCH(bool, over);
    QFETCH(int, y);
    make(over, true);
    QQuickItem *third = m_navigator->push(m_page.get(), { { "over", over } }, true);
    QVERIFY(third);
    QTest::qWait(20);
    press(true, QPoint(8, 300));
    for (int x = 12; x <= 300; x += 12)
        move(true, QPoint(x, 300));
    release(true, QPoint(300, 300));
    QTRY_COMPARE(m_navigator->depth(), 2);
    QVERIFY(m_navigator->userGestureInProgress());
    press(true, QPoint(8, y));
    QCOMPARE(m_navigator->m_edgeTouch.state, PageNavigator::EdgeTouch::Dragging);
    for (int x = 18; x <= 330; x += 12)
        move(true, QPoint(x, y));
    release(true, QPoint(330, y));
    QTRY_COMPARE(m_navigator->depth(), 1);
    QTRY_VERIFY(!m_navigator->userGestureInProgress());
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::BarSwipeTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "barswipetest.moc"
