// SPDX-License-Identifier: BSD-3-Clause
// PageScroller: pages side by side with a vertical list in each, as Flutter's TabBarView. The
// numbers are those of Flutter 3.47.9 for the same moves over pages of 400 at a device pixel
// ratio of 3: a finger and a tap on a tab with TargetPlatform.iOS and android, a trackpad with
// TargetPlatform.macOS.
#include "pagescroller.h"
#include "pagenavigator.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlEngineExtensionPlugin>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>
#include <QWheelEvent>

#include <memory>

// the scenes make their scrollers in QML
Q_IMPORT_QML_PLUGIN(NativeExtras_PhysicsPlugin)
Q_IMPORT_QML_PLUGIN(NativeExtras_NavigationPlugin)

namespace NativeExtras {

static const char *const kScene = R"(
import QtQuick
import NativeExtras.Navigation
import NativeExtras.Physics

PageScroller {
    id: root
    property bool pressThrough: true
    property bool strip: false  // a list that scrolls sideways in the rows at 120
    property bool slider: false // an item that follows its finger and keeps it there
    property int header: 0      // beside the pages
    property alias count: pages.model
    property bool empty: false  // pages with nothing that takes a press
    property int clicks: 0
    property int taps: 0
    property int cancels: 0
    property int slides: 0
    property int rows: 50
    property bool alwaysScrollable: true
    property bool button: false // beside the list, which is hidden then
    property alias stripX: stripList.contentX
    width: 400; height: 600
    target: pages
    ListView {
        id: pages
        anchors.fill: parent
        anchors.topMargin: root.header
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        interactive: false
        cacheBuffer: 10000
        model: 3
        delegate: Item {
            property alias list: list
            property alias scroller: scroller
            width: ListView.view.width; height: ListView.view.height
            MouseArea {
                anchors.fill: parent
                visible: root.button
                onClicked: root.clicks++
                onCanceled: root.cancels++
            }
            ListView {
                id: list
                anchors.fill: parent
                visible: !root.empty && !root.button
                interactive: false
                model: root.rows
                delegate: MouseArea {
                    width: 400; height: 60
                    enabled: root.pressThrough
                    onClicked: root.clicks++
                    onCanceled: root.cancels++
                }
                PlatformScroller {
                    id: scroller
                    target: list
                    pressThrough: root.pressThrough
                    tapEnabled: !root.pressThrough
                    alwaysScrollable: root.alwaysScrollable
                    onTapped: root.taps++
                }
            }
        }
    }
    Item {
        parent: pages.count > 0 && pages.itemAtIndex(0)
                ? pages.itemAtIndex(0).list.contentItem : null
        width: 400; height: 60; y: 120; z: 1
        visible: root.strip || root.slider
        ListView {
            id: stripList
            anchors.fill: parent
            visible: root.strip
            orientation: ListView.Horizontal
            model: 20
            delegate: MouseArea { width: 100; height: 60 }
        }
        MouseArea {
            anchors.fill: parent
            visible: root.slider
            preventStealing: true
            PlatformScroller.pressAtOnce: true
            onPositionChanged: root.slides++
        }
    }
}
)";

// ten pages that tell when they are built, a short cacheBuffer
static const char *const kBuildScene = R"(
import QtQuick
import NativeExtras.Physics

PageScroller {
    id: root
    signal built(int index)
    width: 400; height: 600
    target: pages
    ListView {
        id: pages
        anchors.fill: parent
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        interactive: false
        cacheBuffer: 100
        model: 10
        delegate: Rectangle {
            required property int index
            width: 400; height: 600
            Component.onCompleted: root.built(index)
        }
    }
}
)";

using Steps = QList<std::pair<int, double>>; // how many, how far each

class PageScrollerTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { m_device = QTest::createTouchDevice(); }
    void init();
    void cleanup();
    void likeFlutter_data();
    void likeFlutter();
    void tabLikeFlutter();
    void trackpadLikeFlutter_data();
    void trackpadLikeFlutter();
    void caughtLikeFlutter_data();
    void caughtLikeFlutter();
    void trackpadRestsLikeFlutter();
    void fingerAfterATrackpad();

    void swipeTurnsThePage_data();
    void swipeTurnsThePage();
    void swipeUpScrollsTheList();
    void diagonalIsTheLists_data();
    void diagonalIsTheLists();
    void mouse();
    void pressedRowIsCanceled();
    void tap();
    void pageThatTakesNothing();
    void pageWithAButton();
    void listThatCannotScroll_data();
    void listThatCannotScroll();
    void stylus();
    void lostGrab_data();
    void lostGrab();
    void goToUnderAHeldPress();
    void onlyOnePage();
    void besideThePages();
    void stripKeepsItsFinger();
    void sliderKeepsItsFinger();
    void fingerOnMovingPages();
    void tapOnTheDecidedPage();
    void tapOnTheDecidedPageOfGoTo();
    void decidedPageTakenAgain();
    void mouseOnTheDecidedPage();
    void secondFinger();
    void goToTells();
    void goToLeavesTheFinger();
    void newWidthKeepsThePage_data();
    void newWidthKeepsThePage();
    void trackpadMomentum_data();
    void trackpadMomentum();
    void oneAtATime();
    void mouseWheel();
    void backSwipe_data();
    void backSwipe();
    void pagesInPages();
    void startedInAHandler();
    void goneInAHandler_data();
    void goneInAHandler();
    void buildsAheadOfTheMove_data();
    void buildsAheadOfTheMove();

private:
    void touch(const char *what, QPoint at);
    QPoint swipe(QPoint from, QPointF way, int ms, bool mouse = false);
    void pen(QEvent::Type type, int x, Qt::MouseButton button, Qt::MouseButtons buttons);
    void wheel(Qt::ScrollPhase phase, QPoint delta, quint64 timestamp);
    QString run(int frames); // the positions after so many frames by hand, 16 ms apart
    double contentX() const { return m_pages->property("contentX").toDouble(); }
    double listY(int page) const;
    int count(const char *name) const { return m_scroller->property(name).toInt(); }

    QPointingDevice *m_device = nullptr;
    QPointingDevice m_pen { "pen", 77, QInputDevice::DeviceType::Stylus,
                            QPointingDevice::PointerType::Pen,
                            QInputDevice::Capability::Position, 1, 2 };
    QPointingDevice m_trackpad { "trackpad", 7, QInputDevice::DeviceType::TouchPad,
                                 QPointingDevice::PointerType::Finger,
                                 QInputDevice::Capability::PixelScroll, 2, 0 };
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_component;
    QPointer<PageScroller> m_scroller;
    QQuickItem *m_pages = nullptr;
    double m_frame = 0;
};

void PageScrollerTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_component = std::make_unique<QQmlComponent>(m_view->engine());
    m_component->setData(kScene, QUrl("pagescrollertest.qml"));
    m_scroller = qobject_cast<PageScroller *>(m_component->create());
    QVERIFY2(m_scroller, qPrintable(m_component->errorString()));
    m_pages = m_scroller->target();
    m_scroller->setParentItem(m_view->contentItem());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    m_frame = 0;
}

void PageScrollerTest::cleanup()
{
    delete m_scroller;
    m_component.reset();
    m_view.reset();
}

double PageScrollerTest::listY(int page) const
{
    QQuickItem *item = nullptr;
    QMetaObject::invokeMethod(m_pages, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item),
                              Q_ARG(int, page));
    return item ? item->property("list").value<QQuickItem *>()->property("contentY").toDouble()
                : qQNaN();
}

void PageScrollerTest::touch(const char *what, QPoint at)
{
    QTest::qWait(8);
    auto event = QTest::touchEvent(m_view.get(), m_device);
    if (*what == 'p')
        event.press(0, at);
    else if (*what == 'm')
        event.move(0, at);
    else
        event.release(0, at);
}

// 60 points a second, as a finger arrives on an iPhone's slower screen
QPoint PageScrollerTest::swipe(QPoint from, QPointF way, int ms, bool mouse)
{
    if (mouse)
        QTest::mousePress(m_view.get(), Qt::LeftButton, {}, from);
    else
        QTest::touchEvent(m_view.get(), m_device).press(0, from);
    QElapsedTimer clock;
    clock.start();
    const int steps = qRound(ms / (1000.0 / 60));
    QPoint at = from;
    for (int i = 1; i <= steps; ++i) {
        QTest::qWait(qMax(1, int(i * 1000 / 60 - clock.elapsed())));
        at = from + (way * i / steps).toPoint();
        if (mouse)
            QTest::mouseMove(m_view.get(), at);
        else
            QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    if (mouse)
        QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, at);
    else
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
    return at;
}

// a wheel event of Qt's macOS backend (qnsview_mouse.mm)
void PageScrollerTest::wheel(Qt::ScrollPhase phase, QPoint delta, quint64 timestamp)
{
    const QPointF pos(200, 300);
    QWheelEvent event(pos, m_view->mapToGlobal(pos), delta, delta * 2, Qt::NoButton,
                      Qt::NoModifier, phase, false, Qt::MouseEventSynthesizedBySystem,
                      &m_trackpad);
    event.setTimestamp(timestamp);
    QCoreApplication::sendEvent(m_view.get(), &event);
}

QString PageScrollerTest::run(int frames)
{
    QStringList positions;
    for (int i = 0; i < frames; ++i) {
        m_frame += 16;
        m_scroller->frameTick(m_frame);
        positions.append(QString::number(contentX(), 'f', 3));
    }
    return positions.join(' ');
}

static void compare(const QString &actual, const QString &expected)
{
    const QStringList a = actual.split(' '), e = expected.split(' ');
    QCOMPARE(a.size(), e.size());
    for (qsizetype i = 0; i < e.size(); ++i) {
        QVERIFY2(qAbs(a[i].toDouble() - e[i].toDouble()) < 0.0015,
                 qPrintable(QString("%1: %2").arg(i).arg(actual)));
    }
}

// ---------------------------------------------------------------- Flutter's numbers

void PageScrollerTest::likeFlutter_data()
{
    QTest::addColumn<bool>("android");
    QTest::addColumn<int>("page");
    QTest::addColumn<Steps>("steps");
    QTest::addColumn<int>("interval");
    QTest::addColumn<int>("rest"); // before the lift
    QTest::addColumn<double>("lifted");
    QTest::addColumn<QString>("after"); // the frames after the lift
    QTest::addColumn<double>("end");
    const auto add = [](const char *name, int page, Steps steps, int interval, int rest,
                        double iosLifted, const char *ios, double iosEnd, double androidLifted,
                        const char *android, double androidEnd) {
        QTest::addRow("iOS, %s", name) << false << page << steps << interval << rest << iosLifted
                                       << QString(ios) << iosEnd;
        QTest::addRow("Android, %s", name) << true << page << steps << interval << rest
                                           << androidLifted << QString(android) << androidEnd;
    };
    add("swipe", 0, { { 20, -10 } }, 16, 0,
        171.167, "183.953 200.401 218.416 236.659 254.308 270.888", 400,
        180, "192.594 208.579 225.983 243.551 260.513 276.426", 400);
    add("uneven", 0, { { 6, -6 }, { 6, -14 }, { 6, -9 } }, 16, 0,
        145.167, "157.737 175.107 194.698 214.852 234.538 253.150", 400,
        150, "162.465 179.582 198.839 218.623 237.933 256.180", 400);
    add("short flick", 0, { { 4, -12 } }, 16, 0,
        13.167, "30.950 56.581 85.953 116.420 146.329 174.697", 400,
        24, "41.548 66.610 95.234 124.873 153.939 181.489", 400);
    add("slow, less than half", 0, { { 15, -10 } }, 16, 200,
        121.167, "118.532 112.170 103.799 94.541 85.117 75.970", 0,
        130, "127.173 120.348 111.366 101.433 91.322 81.508", 0);
    add("slow, more than half", 0, { { 28, -10 } }, 16, 200,
        251.167, "254.403 262.217 272.501 283.872 295.448 306.684", 400,
        260, "263.044 270.394 280.068 290.764 301.653 312.222", 400);
    add("back", 1, { { 20, 10 } }, 16, 0,
        228.833, "216.047 199.599 181.584 163.341 145.692 129.112", 0,
        220, "207.406 191.421 174.017 156.449 139.487 123.574", 0);
    add("beyond the first", 0, { { 20, 10 } }, 16, 0, 0, "0 0", 0, 0, "0 0", 0);
    add("beyond the last", 2, { { 20, -10 } }, 16, 0, 800, "800 800", 800, 800, "800 800", 800);
    // what was pulled beyond the edge is not given back first
    add("beyond the first and back", 0, { { 10, 10 }, { 10, -10 } }, 16, 0,
        100, "97.826 92.575 85.666 78.026 70.248 62.699", 0,
        100, "114.333 134.519 157.450 181.131 204.315 226.267", 400);
    add("turning back", 0, { { 26, -10 }, { 5, 8 } }, 16, 0,
        191.167, "180.762 167.178 152.206 136.993 122.243 108.368", 0,
        200, "185.888 169.845 153.272 137.042 121.673 107.444", 0);
    add("fast", 0, { { 35, -11 } }, 8, 0,
        353.167, "371.368 383.582 391.666 396.914 400.229 402.234", 400,
        363, "380.988 392.685 400.090 404.587 407.136 408.399", 400);
}

void PageScrollerTest::likeFlutter()
{
    QFETCH(bool, android);
    QFETCH(int, page);
    QFETCH(int, interval);
    QFETCH(int, rest);
    QFETCH(double, lifted);
    QFETCH(QString, after);
    QFETCH(double, end);
    QFETCH(Steps, steps);
    m_scroller->m_testMode = true;
    m_scroller->m_testDpr = 3;
    m_scroller->m_testClamping = android;
    m_scroller->goTo(page, 0);
    QCOMPARE(m_scroller->page(), double(page));
    QSignalSpy settled(m_scroller, &PageScroller::settled);
    QPointF at(200, 300);
    double t = 1000;
    m_scroller->press(at, t, 0, false);
    for (const auto &[count, dx] : steps) {
        for (int i = 0; i < count; ++i) {
            t += interval;
            at.rx() += dx;
            m_scroller->move(at, t, nullptr);
        }
    }
    QVERIFY(m_scroller->dragging());
    QVERIFY2(qAbs(contentX() - lifted) < 0.001, qPrintable(QString::number(contentX())));
    m_scroller->release(t + rest);
    QVERIFY(!m_scroller->dragging());
    QCOMPARE(m_scroller->moving(), end != lifted); // at the edge there is nowhere to go
    m_scroller->frameTick(m_frame);
    compare(run(int(after.split(' ').size())), after);
    run(100);
    QCOMPARE(contentX(), end);
    QCOMPARE(m_scroller->page(), end / 400);
    QVERIFY(!m_scroller->moving());
    QCOMPARE(settled, QList<QVariantList> { { int(end / 400) } });
}

void PageScrollerTest::tabLikeFlutter()
{
    m_scroller->m_testMode = true;
    m_scroller->goTo(1, 300);
    m_scroller->frameTick(m_frame);
    compare(run(20), "14.410 42.524 83.094 130.233 177.083 220.560 256.696 287.039 312.480 "
                     "333.153 350.196 364.203 375.091 383.748 390.334 394.897 398.060 399.633 "
                     "400.000 400.000");
}

void PageScrollerTest::trackpadLikeFlutter_data()
{
    QTest::addColumn<QList<QPoint>>("deltas");
    QTest::addColumn<int>("rest");
    QTest::addColumn<double>("x");
    QTest::addColumn<double>("y");
    QTest::addColumn<QString>("after");
    const QString quick = "106.406 127.997 151.870 175.812 198.672 219.906 239.307 256.853";
    QTest::newRow("sideways") << QList<QPoint>(12, { -10, 0 }) << 0 << 91.167 << 0.0 << quick;
    QTest::newRow("slow") << QList<QPoint>(12, { -10, 0 }) << 200 << 91.167 << 0.0
                          << "88.808 83.444 76.772 69.735 62.836 56.331 50.334 44.879";
    QTest::newRow("almost sideways") << QList<QPoint>(12, { -10, -1 }) << 0 << 91.167 << 0.0
                                     << quick;
    QTest::newRow("diagonal") << QList<QPoint>(12, { -10, -10 }) << 0 << 0.0 << 91.167 << "0";
    QTest::newRow("up") << QList<QPoint>(12, { 0, -10 }) << 0 << 0.0 << 91.167 << "0";
}

void PageScrollerTest::trackpadLikeFlutter()
{
    QFETCH(QList<QPoint>, deltas);
    QFETCH(int, rest);
    QFETCH(double, x);
    QFETCH(double, y);
    QFETCH(QString, after);
    m_scroller->m_testMode = true;
    m_scroller->m_testDpr = 3;
    quint64 t = 1000;
    wheel(Qt::ScrollBegin, {}, t);
    for (QPoint delta : deltas)
        wheel(Qt::ScrollUpdate, delta, t += 16);
    QVERIFY2(qAbs(contentX() - x) < 0.001, qPrintable(QString::number(contentX())));
    QVERIFY2(qAbs(listY(0) - y) < 0.001, qPrintable(QString::number(listY(0))));
    QCOMPARE(m_scroller->dragging(), x > 0);
    wheel(Qt::ScrollEnd, {}, t + rest);
    QVERIFY(!m_scroller->dragging());
    m_scroller->frameTick(m_frame);
    compare(run(int(after.split(' ').size())), after);
}

void PageScrollerTest::caughtLikeFlutter_data()
{
    QTest::addColumn<bool>("android");
    QTest::addColumn<double>("lifted");
    QTest::addColumn<QString>("after");
    QTest::newRow("iOS") << false << 261.826 << "281.369 298.014 312.227 324.392 334.823 343.781";
    QTest::newRow("Android") << true << 275.551
                             << "284.506 294.587 304.948 315.064 324.624 333.463";
}

// pages on their way are caught and thrown again: on iOS a part of the speed is carried over
void PageScrollerTest::caughtLikeFlutter()
{
    QFETCH(bool, android);
    QFETCH(double, lifted);
    QFETCH(QString, after);
    m_scroller->m_testMode = true;
    m_scroller->m_testDpr = 3;
    m_scroller->m_testClamping = android;
    double t = 1000;
    const auto go = [this, &t](double x, int steps, double dx) {
        QPointF at(x, 300);
        m_scroller->press(at, t, 0, false);
        for (int i = 0; i < steps; ++i)
            m_scroller->move(at += QPointF(dx, 0), t += 16, nullptr);
    };
    go(320, 20, -10);
    m_scroller->release(t);
    m_scroller->frameTick(m_frame);
    run(4);
    t += 64;
    // on the page they leave: Flutter's positions do not depend on the place, and the page
    // they go to takes a finger as resting pages do (deliberate deviation, tapOnTheDecidedPage)
    QVERIFY(contentX() + 60 < 400);
    go(60, 4, -8);
    QVERIFY2(qAbs(contentX() - lifted) < 0.001, qPrintable(QString::number(contentX())));
    m_scroller->release(t);
    m_scroller->frameTick(m_frame);
    compare(run(6), after);
}

void PageScrollerTest::trackpadRestsLikeFlutter()
{
    m_scroller->m_testMode = true;
    m_scroller->m_testDpr = 3;
    quint64 t = 1000;
    wheel(Qt::ScrollBegin, {}, t);
    for (int i = 0; i < 12; ++i)
        wheel(Qt::ScrollUpdate, { -10, 0 }, t += 16);
    wheel(Qt::ScrollEnd, {}, t);
    m_scroller->frameTick(m_frame);
    compare(run(3), "106.406 127.997 151.870");
    wheel(Qt::ScrollBegin, {}, t += 48);
    compare(run(3), "151.870 151.870 151.870");
    wheel(Qt::ScrollEnd, {}, t += 48);
    m_scroller->frameTick(m_frame);
    compare(run(6), "147.941 139.005 127.891 116.168 104.676 93.839");
}

// it has iOS's physics again
void PageScrollerTest::fingerAfterATrackpad()
{
    trackpadRestsLikeFlutter();
    m_scroller->goTo(0, 0);
    m_scroller->m_testClamping = false;
    QPointF at(320, 300);
    double t = 5000;
    m_scroller->press(at, t, 0, false);
    for (int i = 0; i < 20; ++i)
        m_scroller->move(at -= QPointF(10, 0), t += 16, nullptr);
    m_scroller->release(t);
    m_scroller->frameTick(m_frame);
    compare(run(6), "183.953 200.401 218.416 236.659 254.308 270.888");
}

// ---------------------------------------------------------------- whose finger it is

void PageScrollerTest::swipeTurnsThePage_data()
{
    QTest::addColumn<int>("round");
    QTest::addColumn<bool>("pressThrough");
    for (bool through : { true, false }) {
        for (int i = 0; i < 12; ++i)
            QTest::addRow("%s %d", through ? "pressThrough" : "taps", i) << i << through;
    }
}

void PageScrollerTest::swipeTurnsThePage()
{
    QFETCH(int, round);
    QFETCH(bool, pressThrough);
    m_scroller->setProperty("pressThrough", pressThrough);
    // a finger never goes quite level
    swipe(QPoint(320 - 3 * round, 100 + 35 * round), QPointF(-200, round - 6), 350);
    QTRY_COMPARE(contentX(), 400.0);
    QCOMPARE(listY(0), 0.0);
    QCOMPARE(count("clicks") + count("taps"), 0);
}

void PageScrollerTest::swipeUpScrollsTheList()
{
    swipe(QPoint(200, 450), QPointF(-30, -200), 350);
    QVERIFY2(listY(0) > 100, qPrintable(QString::number(listY(0))));
    QCOMPARE(contentX(), 0.0);
}

void PageScrollerTest::diagonalIsTheLists_data()
{
    QTest::addColumn<bool>("pressThrough");
    QTest::newRow("pressThrough") << true;
    QTest::newRow("taps") << false;
}

// both pass the slop with the same move
void PageScrollerTest::diagonalIsTheLists()
{
    QFETCH(bool, pressThrough);
    m_scroller->setProperty("pressThrough", pressThrough);
    swipe(QPoint(350, 500), QPointF(-200, -200), 350);
    QVERIFY2(listY(0) > 100, qPrintable(QString::number(listY(0))));
    QCOMPARE(contentX(), 0.0);
}

void PageScrollerTest::mouse()
{
    swipe(QPoint(320, 300), QPointF(-200, 3), 350, true);
    QCOMPARE(contentX(), 0.0);
    swipe(QPoint(320, 500), QPointF(3, -200), 350, true);
    QCOMPARE(listY(0), 0.0);
    QVERIFY(!m_scroller->moving());
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, QPoint(320, 300));
    const int clicks = count("clicks");
    QVERIFY(clicks > 0);
    // what is in moving pages ignores it, and they go on; here the page they leave
    swipe(QPoint(320, 300), QPointF(-200, 0), 350);
    QVERIFY(m_scroller->moving());
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, QPoint(20, 300));
    QVERIFY(m_scroller->moving());
    QTRY_COMPARE(contentX(), 400.0);
    QCOMPARE(count("clicks"), clicks);
}

void PageScrollerTest::pressedRowIsCanceled()
{
    touch("press", QPoint(320, 300));
    QTest::qWait(200); // the row has the press
    for (int x = 310; x >= 200; x -= 10)
        touch("move", QPoint(x, 300));
    QVERIFY(m_scroller->dragging());
    QCOMPARE(count("cancels"), 1);
    // up and down now is the pages', too
    for (int y = 310; y <= 400; y += 10)
        touch("move", QPoint(200, y));
    QVERIFY(m_scroller->dragging());
    QCOMPARE(listY(0), 0.0);
    touch("release", QPoint(200, 400));
    QTRY_VERIFY(!m_scroller->moving());
    QCOMPARE(count("clicks"), 0);
}

void PageScrollerTest::tap()
{
    touch("press", QPoint(200, 300));
    touch("release", QPoint(200, 300));
    QTRY_COMPARE(count("clicks"), 1);
    m_scroller->setProperty("pressThrough", false);
    touch("press", QPoint(200, 300));
    touch("release", QPoint(200, 300));
    QCOMPARE(count("taps"), 1);
    QCOMPARE(count("clicks"), 1);
}

void PageScrollerTest::pageThatTakesNothing()
{
    m_scroller->setProperty("empty", true);
    swipe(QPoint(320, 300), QPointF(-200, 0), 350);
    QTRY_COMPARE(contentX(), 400.0);
    swipe(QPoint(320, 300), QPointF(-200, 0), 350, true);
    QVERIFY(!m_scroller->moving());
    QCOMPARE(contentX(), 400.0);
}

void PageScrollerTest::pageWithAButton()
{
    m_scroller->setProperty("button", true);
    touch("press", QPoint(200, 300));
    touch("release", QPoint(200, 300));
    QCOMPARE(count("clicks"), 1);
    swipe(QPoint(320, 300), QPointF(-200, 0), 350);
    QTRY_COMPARE(contentX(), 400.0);
    QCOMPARE(count("clicks"), 1);
    QCOMPARE(count("cancels"), 1);
}

void PageScrollerTest::listThatCannotScroll_data()
{
    diagonalIsTheLists_data();
}

// no vertical drag in the arena: a diagonal one is the pages'
void PageScrollerTest::listThatCannotScroll()
{
    QFETCH(bool, pressThrough);
    m_scroller->setProperty("pressThrough", pressThrough);
    m_scroller->setProperty("alwaysScrollable", false);
    m_scroller->setProperty("rows", 10);
    QTest::qWait(20);
    swipe(QPoint(350, 590), QPointF(-200, -220), 350);
    QTRY_COMPARE(contentX(), 400.0);
    QCOMPARE(listY(0), 0.0);
}

// a stylus, which Qt Quick's items get as a mouse with another pointer type
void PageScrollerTest::pen(QEvent::Type type, int x, Qt::MouseButton button,
                           Qt::MouseButtons buttons)
{
    const QPoint at(x, 300);
    QMouseEvent event(type, at, m_view->mapToGlobal(at), button, buttons, Qt::NoModifier, &m_pen);
    QCoreApplication::sendEvent(m_view.get(), &event);
}

void PageScrollerTest::stylus()
{
    const auto drag = [&](int from, int to, Qt::MouseButton button) {
        for (int x = from; x >= to; x -= 10) {
            QTest::qWait(8);
            pen(QEvent::MouseMove, x, Qt::NoButton, button);
        }
    };
    m_scroller->setProperty("empty", true);
    pen(QEvent::MouseButtonPress, 320, Qt::RightButton, Qt::RightButton);
    drag(310, 200, Qt::RightButton);
    QVERIFY(!m_scroller->moving());
    pen(QEvent::MouseButtonRelease, 200, Qt::RightButton, Qt::NoButton);
    pen(QEvent::MouseButtonPress, 320, Qt::LeftButton, Qt::LeftButton);
    drag(310, 260, Qt::LeftButton);
    QVERIFY(m_scroller->dragging());
    // another button that comes and goes during a drag
    pen(QEvent::MouseButtonPress, 260, Qt::RightButton, Qt::LeftButton | Qt::RightButton);
    pen(QEvent::MouseButtonRelease, 260, Qt::RightButton, Qt::LeftButton);
    QVERIFY(m_scroller->dragging());
    pen(QEvent::MouseButtonRelease, 260, Qt::LeftButton, Qt::NoButton);
    QVERIFY(!m_scroller->dragging());
}

void PageScrollerTest::lostGrab_data()
{
    QTest::addColumn<bool>("stylus");
    QTest::newRow("touch") << false;
    QTest::newRow("stylus") << true;
}

// the pages do not stay between two
void PageScrollerTest::lostGrab()
{
    QFETCH(bool, stylus);
    if (stylus)
        pen(QEvent::MouseButtonPress, 320, Qt::LeftButton, Qt::LeftButton);
    else
        touch("press", QPoint(320, 300));
    for (int x = 310; x >= 260; x -= 10) {
        QTest::qWait(8);
        if (stylus)
            pen(QEvent::MouseMove, x, Qt::NoButton, Qt::LeftButton);
        else
            touch("move", QPoint(x, 300));
    }
    QVERIFY(m_scroller->dragging());
    if (stylus)
        m_scroller->ungrabMouse();
    else
        m_scroller->ungrabTouchPoints();
    QVERIFY(!m_scroller->dragging());
    QTRY_VERIFY(!m_scroller->moving());
    QCOMPARE(m_scroller->page(), std::round(m_scroller->page()));
    if (stylus)
        pen(QEvent::MouseButtonRelease, 260, Qt::LeftButton, Qt::NoButton);
    else
        touch("release", QPoint(260, 300));
}

// the list sends the press again after 100 ms; it is none on moving pages
void PageScrollerTest::goToUnderAHeldPress()
{
    touch("press", QPoint(320, 300));
    m_scroller->goTo(1, 300);
    QTRY_COMPARE(contentX(), 400.0);
    QVERIFY(!m_scroller->moving());
    touch("release", QPoint(320, 300));
}

// nothing to turn: the list has the finger for itself, also one that goes sideways
void PageScrollerTest::onlyOnePage()
{
    m_scroller->setProperty("count", 1);
    QTest::qWait(20);
    QSignalSpy dragging(m_scroller, &PageScroller::draggingChanged);
    swipe(QPoint(320, 300), QPointF(-200, 3), 350);
    QCOMPARE(dragging.size(), 0);
    swipe(QPoint(200, 450), QPointF(0, -200), 350);
    QVERIFY(listY(0) > 100);
}

void PageScrollerTest::besideThePages()
{
    m_scroller->setProperty("header", 100);
    QTest::qWait(20);
    for (bool mouse : { false, true }) {
        swipe(QPoint(320, 50), QPointF(-200, 0), 350, mouse);
        QCOMPARE(contentX(), 0.0);
        QVERIFY(!m_scroller->moving());
    }
}

void PageScrollerTest::stripKeepsItsFinger()
{
    m_scroller->setProperty("strip", true);
    swipe(QPoint(320, 150), QPointF(-200, 0), 350);
    QVERIFY(m_scroller->property("stripX").toDouble() > 100);
    QCOMPARE(contentX(), 0.0);
    // at its start, too
    QTest::qWait(1000);
    m_scroller->setProperty("stripX", 0);
    m_scroller->goTo(1, 0);
    m_scroller->goTo(0, 0);
    swipe(QPoint(100, 150), QPointF(200, 0), 350);
    QCOMPARE(contentX(), 0.0);
    QVERIFY(!m_scroller->moving());
    // beside it the pages turn
    swipe(QPoint(320, 250), QPointF(-200, 0), 350);
    QTRY_COMPARE(contentX(), 400.0);
}

void PageScrollerTest::sliderKeepsItsFinger()
{
    m_scroller->setProperty("slider", true);
    swipe(QPoint(320, 150), QPointF(-200, 0), 350);
    QVERIFY(count("slides") > 10);
    QCOMPARE(contentX(), 0.0);
    QVERIFY(!m_scroller->moving());
}

// it holds them, goes on with them from there, and what is in them hears nothing
void PageScrollerTest::fingerOnMovingPages()
{
    m_scroller->goTo(1, 2000);
    QTRY_VERIFY(contentX() > 100);
    // on the page they leave (page 1 begins at 400 - contentX)
    touch("press", QPoint(20, 300));
    const double held = contentX();
    QVERIFY(m_scroller->dragging());
    QTest::qWait(150);
    QCOMPARE(contentX(), held);
    for (int y = 290; y >= 200; y -= 10)
        touch("move", QPoint(20, y));
    QCOMPARE(contentX(), held);
    QCOMPARE(listY(0), 0.0);
    touch("release", QPoint(20, 200));
    QTRY_COMPARE(contentX(), held < 200 ? 0.0 : 400.0);
    QCOMPARE(count("clicks"), 0);
}

void PageScrollerTest::secondFinger()
{
    touch("press", QPoint(320, 300));
    for (int x = 300; x >= 240; x -= 20)
        touch("move", QPoint(x, 300));
    const double before = contentX();
    QVERIFY(before > 0);
    QTest::touchEvent(m_view.get(), m_device).stationary(0).press(1, QPoint(100, 400));
    for (int x = 120; x <= 200; x += 20)
        QTest::touchEvent(m_view.get(), m_device).stationary(0).move(1, QPoint(x, 400));
    QCOMPARE(contentX(), before);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, QPoint(100, 400));
    QTest::mouseMove(m_view.get(), QPoint(50, 400));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, QPoint(50, 400));
    QCOMPARE(contentX(), before);
    QVERIFY(m_scroller->dragging());
    QTest::touchEvent(m_view.get(), m_device).stationary(0).release(1, QPoint(200, 400));
    QVERIFY(m_scroller->dragging());
    touch("release", QPoint(240, 300));
    QVERIFY(!m_scroller->dragging());
}

// ---------------------------------------------------------------- the rest of the interface

void PageScrollerTest::goToTells()
{
    QSignalSpy settled(m_scroller, &PageScroller::settled);
    QSignalSpy moving(m_scroller, &PageScroller::movingChanged);
    m_scroller->goTo(1, 100);
    QVERIFY(m_scroller->moving());
    QVERIFY(!m_scroller->dragging());
    QTRY_VERIFY(!m_scroller->moving());
    QCOMPARE(m_scroller->page(), 1.0);
    QCOMPARE(moving.size(), 2);
    m_scroller->goTo(2, 0);
    QCOMPARE(m_scroller->page(), 2.0);
    QCOMPARE(settled, (QList<QVariantList> { { 1 }, { 2 } }));
    m_scroller->goTo(2, 300); // there already
    QVERIFY(!m_scroller->moving());
    QCOMPARE(settled.size(), 3);
    // a move of the application is seen, too
    m_pages->setProperty("contentX", 200);
    QCOMPARE(m_scroller->page(), 0.5);
}

// a tap on a tab while a finger drags the pages
void PageScrollerTest::goToLeavesTheFinger()
{
    touch("press", QPoint(320, 300));
    for (int x = 300; x >= 200; x -= 20)
        touch("move", QPoint(x, 300));
    QSignalSpy settled(m_scroller, &PageScroller::settled);
    m_scroller->goTo(2, 400);
    QVERIFY(!m_scroller->dragging());
    for (int x = 220; x <= 300; x += 10)
        touch("move", QPoint(x, 300));
    QVERIFY(m_scroller->moving());
    touch("release", QPoint(300, 300));
    QVERIFY(m_scroller->page() < 1.9);
    QTRY_COMPARE(contentX(), 800.0);
    QTRY_COMPARE(settled, (QList<QVariantList> { { 2 } }));
    swipe(QPoint(80, 300), QPointF(200, 0), 350);
    QTRY_COMPARE(contentX(), 400.0);
}

void PageScrollerTest::newWidthKeepsThePage_data()
{
    QTest::addColumn<int>("width");
    QTest::addColumn<bool>("moving");
    QTest::newRow("wider") << 700 << false;
    QTest::newRow("narrower") << 300 << false;
    QTest::newRow("wider on the way") << 700 << true;
}

void PageScrollerTest::newWidthKeepsThePage()
{
    QFETCH(int, width);
    QFETCH(bool, moving);
    m_scroller->goTo(moving ? 1 : 2, 0);
    if (moving) {
        m_scroller->goTo(2, 2000);
        QTRY_VERIFY(contentX() > 450);
    }
    QSignalSpy page(m_scroller, &PageScroller::pageChanged);
    m_scroller->setWidth(width - 20); // before the list has laid out once more
    m_scroller->setWidth(width);
    // the list may move the origin of its content instead
    QQuickItem *last = nullptr;
    QMetaObject::invokeMethod(m_pages, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, last),
                              Q_ARG(int, 2));
    QTRY_COMPARE(last->mapToScene({}).x(), 0.0);
    QTest::qWait(50);
    QCOMPARE(last->mapToScene({}).x(), 0.0);
    QCOMPARE(last->width(), double(width));
    QCOMPARE(m_scroller->page(), 2.0);
    QVERIFY(!m_scroller->moving());
    QCOMPARE(page.size(), moving ? 1 : 0);
    swipe(QPoint(80, 300), QPointF(200, 0), 350);
    QTRY_COMPARE(m_scroller->page(), 1.0);
}

void PageScrollerTest::trackpadMomentum_data()
{
    QTest::addColumn<bool>("lift"); // reported before the momentum (see PlatformScroller)
    QTest::newRow("after the lift") << true;
    QTest::newRow("instead of the lift") << false;
}

// the system's momentum is dropped, and the pages go on as without it
void PageScrollerTest::trackpadMomentum()
{
    QFETCH(bool, lift);
    m_scroller->m_testMode = true;
    quint64 t = 1000;
    wheel(Qt::ScrollBegin, {}, t);
    for (int i = 0; i < 12; ++i)
        wheel(Qt::ScrollUpdate, { -10, 0 }, t += 16);
    if (lift) {
        wheel(Qt::ScrollEnd, {}, t);
        m_scroller->frameTick(m_frame);
        run(1);
        wheel(Qt::ScrollBegin, {}, t += 16);
    } else {
        m_scroller->frameTick(m_frame);
    }
    for (int i = 0; i < 5; ++i)
        wheel(Qt::ScrollMomentum, { -30, 0 }, t += 16);
    QVERIFY(!m_scroller->dragging());
    QVERIFY(m_scroller->moving());
    const double before = contentX();
    QVERIFY2(before < 110, qPrintable(QString::number(before)));
    if (!lift)
        m_scroller->frameTick(m_frame);
    run(1);
    const double step = contentX() - before;
    QVERIFY2(step > 10 && step < 30, qPrintable(QString::number(step)));
    wheel(Qt::ScrollEnd, {}, t += 16);
    run(100);
    QCOMPARE(contentX(), 400.0);
    QCOMPARE(listY(0), 0.0);
}

// a finger or a trackpad
void PageScrollerTest::oneAtATime()
{
    m_scroller->m_testMode = true;
    quint64 t = 1000;
    wheel(Qt::ScrollBegin, {}, t);
    for (int i = 0; i < 5; ++i)
        wheel(Qt::ScrollUpdate, { -10, 0 }, t += 16);
    const double before = contentX();
    QVERIFY(before > 0);
    touch("press", QPoint(320, 300));
    QVERIFY(m_scroller->dragging());
    wheel(Qt::ScrollUpdate, { -30, 0 }, t += 16);
    QCOMPARE(contentX(), before);
    wheel(Qt::ScrollEnd, {}, t += 16);
    QVERIFY(m_scroller->dragging());
    wheel(Qt::ScrollBegin, {}, t += 16);
    wheel(Qt::ScrollUpdate, { -30, 0 }, t += 16);
    wheel(Qt::ScrollEnd, {}, t += 16);
    QCOMPARE(contentX(), before);
    QVERIFY(m_scroller->dragging());
    touch("release", QPoint(320, 300));
    QVERIFY(!m_scroller->dragging());
}

void PageScrollerTest::mouseWheel()
{
    wheel(Qt::NoScrollPhase, { 0, -100 }, 1000);
    QCOMPARE(listY(0), 100.0);
    QCOMPARE(contentX(), 0.0);
}

void PageScrollerTest::backSwipe_data()
{
    QTest::addColumn<bool>("known"); // the page tells the navigator its scroller
    QTest::addColumn<bool>("mouse");
    for (bool known : { false, true }) {
        for (bool mouse : { false, true })
            QTest::addRow("%s, %s", known ? "known" : "unknown", mouse ? "mouse" : "touch")
                    << known << mouse;
    }
}

// from the edge it goes back on every page, from elsewhere the pages turn
void PageScrollerTest::backSwipe()
{
    QFETCH(bool, known);
    QFETCH(bool, mouse);
    delete m_scroller;
    QQmlComponent component(m_view->engine());
    component.setData("import NativeExtras.Navigation\n"
                      "PageNavigator { width: 400; height: 600;"
                      " pageTransition: PageNavigator.SlideTransition }",
                      QUrl("pagescrollertest3.qml"));
    const std::unique_ptr<PageNavigator> navigator(
            qobject_cast<PageNavigator *>(component.create()));
    QVERIFY2(navigator, qPrintable(component.errorString()));
    navigator->setParentItem(m_view->contentItem());
    QQmlComponent page(m_view->engine());
    const QByteArray scroller = known ? "root.target.itemAtIndex(0).scroller" : "null";
    page.setData(QByteArray(kScene)
                         .replace("PageScroller {\n    id: root",
                                  "Item {\n  property alias pages: root\n"
                                  "  property PlatformScroller scroller: null\n"
                                  "  Component.onCompleted: scroller = "
                                          + scroller + "\nPageScroller {\n    id: root")
                 + "}",
                 QUrl("pagescrollertest2.qml"));
    QVERIFY2(navigator->push(&page, {}, true), qPrintable(page.errorString()));
    QQuickItem *second = navigator->push(&page, {}, true);
    QVERIFY(second);
    m_scroller = second->property("pages").value<PageScroller *>();
    m_pages = m_scroller->target();
    m_scroller->goTo(1, 0);
    QTest::qWait(20); // laid out
    swipe(QPoint(100, 300), QPointF(200, 0), 350, mouse);
    QTRY_COMPARE(contentX(), 0.0);
    QCOMPARE(navigator->depth(), 2);
    m_scroller->goTo(1, 0);
    QSignalSpy dragging(m_scroller, &PageScroller::draggingChanged);
    swipe(QPoint(8, 300), QPointF(300, 0), 350, mouse);
    QCOMPARE(dragging.size(), 0);
    QCOMPARE(contentX(), 400.0);
    QTRY_COMPARE(navigator->depth(), 1);
}

// the inner ones have the finger, also at their end
void PageScrollerTest::pagesInPages()
{
    auto *inner = qobject_cast<PageScroller *>(m_component->create());
    QVERIFY(inner);
    QQuickItem *first = nullptr;
    QMetaObject::invokeMethod(m_pages, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, first),
                              Q_ARG(int, 0));
    inner->setParent(first);
    inner->setParentItem(first);
    QTest::qWait(20);
    swipe(QPoint(320, 300), QPointF(-200, 3), 350);
    QTRY_COMPARE(inner->page(), 1.0);
    QCOMPARE(contentX(), 0.0);
    inner->goTo(2, 0);
    swipe(QPoint(320, 300), QPointF(-200, 3), 350);
    QTest::qWait(50);
    QCOMPARE(inner->page(), 2.0);
    QCOMPARE(contentX(), 0.0);
}

void PageScrollerTest::startedInAHandler()
{
    QSignalSpy settled(m_scroller, &PageScroller::settled);
    connect(m_scroller, &PageScroller::pageChanged, this, [this] {
        if (m_scroller->page() == 1.0)
            m_scroller->goTo(2, 100);
    });
    m_scroller->goTo(1, 100);
    QTRY_COMPARE(contentX(), 800.0);
    QTRY_VERIFY(!m_scroller->moving());
    QCOMPARE(settled, (QList<QVariantList> { { 2 } }));
}

void PageScrollerTest::goneInAHandler_data()
{
    QTest::addColumn<int>("signal");
    QTest::addColumn<int>("duration");
    for (int duration : { 0, 50 }) {
        QTest::addRow("moving, %d ms", duration) << 0 << duration;
        QTest::addRow("settled, %d ms", duration) << 1 << duration;
    }
}

// not for pageChanged: the target, which goes with this item, emits its own signal then
void PageScrollerTest::goneInAHandler()
{
    QFETCH(int, signal);
    QFETCH(int, duration);
    const auto remove = [this] { delete m_scroller; };
    if (signal == 0)
        connect(m_scroller, &PageScroller::movingChanged, this, remove);
    else
        connect(m_scroller, &PageScroller::settled, this, remove);
    m_scroller->goTo(1, duration);
    if (signal == 0 && duration == 0)
        QVERIFY(m_scroller); // it never moved
    else
        QTRY_VERIFY(!m_scroller);
}

// Once the finger has lifted and the pages go on to the next one, a tap there reaches its row at
// once and the pages go on. Flutter's ignore pointers until the spring is done (deliberate
// deviation, PageScroller::onDecidedPage).
void PageScrollerTest::tapOnTheDecidedPage()
{
    swipe(QPoint(350, 300), QPointF(-150, 0), 200);
    QTest::qWait(100);
    QVERIFY(m_scroller->moving());
    QVERIFY(contentX() > 20 && contentX() < 390); // x 380 lies on page 1
    const double before = contentX();
    touch("press", QPoint(380, 300));
    QVERIFY(!m_scroller->dragging());
    QTest::qWait(40);
    touch("release", QPoint(380, 300));
    QVERIFY(contentX() > before); // not held
    QTRY_COMPARE(count("clicks"), 1);
    QTRY_VERIFY(!m_scroller->moving());
    QCOMPARE(contentX(), 400.0);
    QCOMPARE(count("cancels"), 0);
}

// the same on the way of goTo(), a tap on a tab
void PageScrollerTest::tapOnTheDecidedPageOfGoTo()
{
    m_scroller->goTo(1, 2000);
    QTRY_VERIFY(contentX() > 100);
    const double before = contentX();
    touch("press", QPoint(380, 300));
    QVERIFY(!m_scroller->dragging());
    QTest::qWait(40);
    touch("release", QPoint(380, 300));
    QVERIFY(contentX() > before);
    QTRY_COMPARE(count("clicks"), 1);
    QTRY_COMPARE(contentX(), 400.0);
}

// a finger there that goes 18 lp sideways takes the pages again, and its row is canceled
void PageScrollerTest::decidedPageTakenAgain()
{
    swipe(QPoint(350, 300), QPointF(-150, 0), 200);
    QTest::qWait(100);
    QVERIFY(m_scroller->moving());
    touch("press", QPoint(380, 300));
    QTest::qWait(120); // the list's held press has reached the row
    QVERIFY(!m_scroller->dragging());
    for (int x = 370; x >= 300; x -= 10)
        touch("move", QPoint(x, 300));
    QVERIFY(m_scroller->dragging());
    const double taken = contentX();
    touch("move", QPoint(250, 300));
    QCOMPARE(contentX(), taken + 50);
    touch("release", QPoint(250, 300));
    QTRY_VERIFY(!m_scroller->moving());
    QCOMPARE(count("clicks"), 0);
}

// a mouse's press there reaches the row, too; on the page they leave it does not
void PageScrollerTest::mouseOnTheDecidedPage()
{
    m_scroller->goTo(1, 2000);
    QTRY_VERIFY(contentX() > 100);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, QPoint(20, 300));
    QCOMPARE(count("clicks"), 0);
    QVERIFY(m_scroller->moving());
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, QPoint(380, 300));
    QCOMPARE(count("clicks"), 1);
    QVERIFY(m_scroller->moving());
    QTRY_COMPARE(contentX(), 400.0);
}

// Pages driven to a page two away: the list builds the second page before the frame that
// shows it, on both sides (cacheBuffer 100), and its velocity follows the move and is 0 once
// the pages settle. The scroller writes contentX, which tells Qt no velocity of its own: Qt
// then builds ahead on the right only (QQuickListView::viewportMoved).
void PageScrollerTest::buildsAheadOfTheMove_data()
{
    QTest::addColumn<int>("to");
    QTest::addRow("left") << 3;
    QTest::addRow("right") << 7;
}

void PageScrollerTest::buildsAheadOfTheMove()
{
    QFETCH(int, to);
    cleanup();
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_component = std::make_unique<QQmlComponent>(m_view->engine());
    m_component->setData(kBuildScene, QUrl("pagescrollertest.qml"));
    m_scroller = qobject_cast<PageScroller *>(m_component->create());
    QVERIFY2(m_scroller, qPrintable(m_component->errorString()));
    m_pages = m_scroller->target();
    m_scroller->setParentItem(m_view->contentItem());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    m_scroller->m_testMode = true;
    m_scroller->goTo(5, 0);
    m_pages->ensurePolished();
    QTest::qWait(20);
    QSignalSpy built(m_scroller, SIGNAL(built(int)));
    const auto velocity = [this] { return m_pages->property("horizontalVelocity").toDouble(); };
    m_scroller->goTo(to, 600);
    QVERIFY(m_scroller->moving());
    // the frame that builds the second page on the way, and the frame that first shows it
    int builtAt = -1, shownAt = -1;
    double wrongVelocity = qQNaN(); // a velocity while moving that is not the move's side
    for (int n = 0; n < 100 && m_scroller->moving(); ++n) {
        QTest::qWait(8);
        m_frame += 16;
        m_scroller->frameTick(m_frame);
        m_pages->ensurePolished();
        if (builtAt < 0 && built.contains(QVariantList { to }))
            builtAt = n;
        if (shownAt < 0 && std::abs(contentX() - to * 400.0) < 400.0)
            shownAt = n;
        if (m_scroller->moving() && n > 0 && !(to < 5 ? velocity() < 0 : velocity() > 0))
            wrongVelocity = velocity();
    }
    QVERIFY(!m_scroller->moving());
    QCOMPARE(contentX(), to * 400.0);
    QVERIFY(shownAt >= 0);
    QVERIFY2(builtAt >= 0 && builtAt < shownAt,
             qPrintable(QString("built in frame %1, shown in frame %2").arg(builtAt).arg(shownAt)));
    QVERIFY2(qIsNaN(wrongVelocity), qPrintable(QString::number(wrongVelocity)));
    QCOMPARE(velocity(), 0.0);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::PageScrollerTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "pagescrollertest.moc"
