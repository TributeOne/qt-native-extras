// SPDX-License-Identifier: BSD-3-Clause
// Tests of PlatformScroller's pressThrough mode through real events in a window: rows that
// are Qt Quick Controls get their presses (held for the press timeout under a finger, at
// once from a mouse) and lose them when the scroller's drag wins; a drag handle marked with
// PlatformScroller.pressAtOnce gets its press at once. Runs offscreen.
#include "flutterphysics.h"
#include "platformscroller.h"
#include "pressrival_p.h"
#include "touchprecision_p.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlEngineExtensionPlugin>
#include <QQmlProperty>
#include <QRegularExpression>
#include <QQuickView>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>
#include <qpa/qwindowsysteminterface.h>

#include <limits>
#include <algorithm>
#include <memory>
#include <vector>

// the scene sets PlatformScroller.pressAtOnce in QML
Q_IMPORT_QML_PLUGIN(NativeExtras_PhysicsPlugin)
Q_IMPORT_QML_PLUGIN(NativeExtras_NavigationPlugin)

namespace NativeExtras {

// Where the test windows sit on the screen. Not at the origin: an event that a window gets
// carries points whose scenePosition() is still the global one until Qt Quick delivers it,
// and a window at (0, 0) would hide a mix-up of the two.
static constexpr QPoint kWindowOffset(200, 150);

// Two lists of the same rows, the second one closed (a page that is pushed over the first
// one in the two-page case), something below them that takes presses, and two popups.
// Row i lies at y = 60 i - contentY; its button (with a smaller button inside) spans x 20 to
// 320, a slider x 340 to 580, a drag handle (a MouseArea that keeps its grab, marked with
// pressAtOnce) x 584 to 600; x 325 to 335 and 580 to 584 are blank.
static const char *const kScene = R"(
import QtQuick
import QtQuick.Controls.Basic
import NativeExtras.Physics

Item {
    id: root

    property alias list: list
    property alias upper: upper
    property alias below: below
    property alias popup: popup
    property alias popupButton: popupButton

    component Row: Item {
        id: row

        required property int index

        width: ListView.view ? ListView.view.width : 0
        height: 60

        Button {
            objectName: "button"
            x: 20
            y: 5
            width: 300
            height: 50
            text: "Row " + row.index
            focusPolicy: Qt.StrongFocus

            property var pressLog: []
            property int clicks: 0
            property int cancels: 0
            property int holds: 0

            onPressedChanged: pressLog.push(pressed)
            onClicked: clicks++
            onCanceled: cancels++
            onPressAndHold: holds++

            Button {
                objectName: "inner"
                x: 220
                y: 5
                width: 60
                height: 40

                property int clicks: 0

                onClicked: clicks++
            }
        }
        Slider {
            objectName: "slider"
            x: 340
            y: 5
            width: 240
            height: 50

            property var pressLog: []
            property int moves: 0

            onPressedChanged: pressLog.push(pressed)
            onMoved: moves++
        }
        MouseArea {
            objectName: "handle"
            x: 584
            y: 5
            width: 16
            height: 50
            preventStealing: true
            PlatformScroller.pressAtOnce: true

            property var pressLog: []
            property int moves: 0
            property int cancels: 0
            property int releases: 0

            onPressedChanged: pressLog.push(pressed)
            onPositionChanged: moves++
            onCanceled: cancels++
            onReleased: releases++
        }
    }

    width: 600
    height: 600

    MouseArea {
        id: below

        property int presses: 0

        anchors.fill: parent
        onPressed: presses++
    }
    ListView {
        id: list

        width: 600
        height: 600
        model: 100
        delegate: Row {}
        ScrollIndicator.vertical: ScrollIndicator {}
    }
    // a page in the middle of its push: over the first list, offset to the right
    ListView {
        id: upper

        x: 150
        width: 450
        height: 600
        visible: false
        model: 100
        delegate: Row {}
    }
    Popup {
        id: popup

        x: 100
        y: 100
        width: 300
        height: 300
        closePolicy: Popup.NoAutoClose

        Button {
            id: popupButton

            width: 200
            height: 200

            property var pressLog: []
            property int clicks: 0
            property int cancels: 0

            onPressedChanged: pressLog.push(pressed)
            onClicked: clicks++
            onCanceled: cancels++
        }
    }
}
)";

// A bottom sheet: a modal Drawer from the bottom edge, 400 high, opened by the app only
// (dragMargin 0), with a clear background and a MouseArea over its whole area below the
// content, as app sheets keep presses in the sheet. Its first 60 are a grip strip above a
// list of rows like kScene's (button x 20 to 320, handle x 584 to 600).
static const char *const kDrawerScene = R"(
import QtQuick
import QtQuick.Controls.Basic
import NativeExtras.Physics

Drawer {
    id: drawer

    property alias list: list

    edge: Qt.BottomEdge
    width: 600
    height: 400
    modal: true
    dragMargin: 0
    topPadding: 0
    leftPadding: 0
    rightPadding: 0
    bottomPadding: 0
    background: Item {}

    MouseArea {
        anchors.fill: parent
    }
    ListView {
        id: list

        y: 60
        width: 600
        height: 340
        model: 100
        delegate: Item {
            id: row

            required property int index

            width: 600
            height: 60

            Button {
                objectName: "button"
                x: 20
                y: 5
                width: 300
                height: 50
                text: "Row " + row.index

                property var pressLog: []
                property int clicks: 0
                property int cancels: 0

                onPressedChanged: pressLog.push(pressed)
                onClicked: clicks++
                onCanceled: cancels++
            }
            MouseArea {
                objectName: "handle"
                x: 584
                y: 5
                width: 16
                height: 50
                preventStealing: true
                PlatformScroller.pressAtOnce: true

                property var pressLog: []
                property int cancels: 0

                onPressedChanged: pressLog.push(pressed)
                onCanceled: cancels++
            }
        }
    }
}
)";

// an ancestor that takes touches from its children only at its left edge
class StripFilter : public QQuickItem, public PressRival
{
    Q_OBJECT
    Q_INTERFACES(NativeExtras::PressRival)

public:
    StripFilter() { setFiltersChildMouseEvents(true); }
    bool mayTakePressAt(QPointF scenePos) const override { return mapFromScene(scenePos).x() < 20; }
};

class PressThroughTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void touchTapIsDelayed();
    void touchPressNearEdgeIsHeld_data();
    void touchPressNearEdgeIsHeld();
    void touchSmallMoveKeepsHeldPress();
    void touchTimeoutIsPrecise();
    void touchTimeoutIsTheScrollersOwn();
    void touchLiftBeforeTimeout();
    void touchCancelWhileHeld();
    void touchDragBeforeTimeoutDropsPress();
    void touchDragAfterTimeoutCancels();
    void touchPressAndHold();
    void secondFingerTaps_data();
    void secondFingerTaps();
    void secondFingerWhileScrolling();
    void touchDuringFlingStopsIt();
    void tapOnASlowFlingReachesTheRow();
    void tapOnAFastFlingOnlyStopsIt();
    void tapOnANearlyRestingBounce();
    void turnOfABounceIgnoresTaps();
    void lateTapElsewhereLeavesTheCurve();
    void touchNestedButton();
    void touchBlankRowStaysInList();
    void blankDragKeepsFirstMove();
    void blankDragInSmallSteps();
    void stylusDrags();
    void blankTapMovesNothing();
    void blankPressOrTaker_data();
    void blankPressOrTaker();
    void blankPressWithHoverOnTheList();
    void handlerFromOutsideIsTapped();
    void heldPressPastAHandler();
    void blankPressUnderRival_data();
    void blankPressUnderRival();
    void blankPressUnderRivalInParts();
    void blankPressInNavigator();
    void blankPressInEdgeStrip();
    void keptGrabIsNotStolen();
    void indicatorWhileScrolling();
    void mouseTapIsImmediate();
    void mouseDoesNotDrag_data();
    void mouseDoesNotDrag();
    void mouseDuringAFling();
    void mouseBlankRowStaysInList();
    void mouseMovesWithoutButton();
    void mouseReleaseLost();
    void hiddenUnderTheMouse();
    void popupGetsPressesAtOnce_data();
    void popupGetsPressesAtOnce();
    void onlyTheHitScrollerTakesTheTouch();
    void edgeDragInsideWins();
    void edgeDragOutsideWins();
    void contentIgnoredSwallowsPresses();
    void oldModeUnchanged();
    void pressAtOnceGoesThroughAtOnce();
    void pressAtOnceOffWaits();
    void pressAtOnceWithoutKeptGrabIsStolen();
    void diagonalNudgeOnAButtonDoesNotClick_data();
    void diagonalNudgeOnAButtonDoesNotClick();
    void pressAtOnceSliderFollowsFastSwipe();
    void pressAtOnceSliderLosesVerticalSwipe();
    void horizontalSwipeStealsOneMoveLater();
    void horizontalSwipeReleasedBeforeDecision();
    void unmarkedSliderLosesFastSwipe();
    void pressBesideHandleGoesToTheDrag();
    void textFieldLongPressOnTime_data();
    void textFieldLongPressOnTime();
    void textFieldVerticalDragScrolls_data();
    void textFieldVerticalDragScrolls();
    void overlayHandleTakesItsDrag_data();
    void overlayHandleTakesItsDrag();
    void overlayHandleLosesVerticalSwipe();
    void sheetHandler_data();
    void sheetHandler();
    void sidewaysList_data();
    void sidewaysList();
    void sidewaysListBackAndForth();
    void sidewaysListExactHeldPress();
    void sidewaysListVerticalSwipe_data();
    void sidewaysListVerticalSwipe();
    void sidewaysListAtItsEnd();
    void sidewaysListTapped();
    void sidewaysListThatCannot_data();
    void sidewaysListThatCannot();
    void sidewaysListNotForTheMouse();
    void sidewaysListElsewhere();
    void sidewaysListInAnother();
    void sidewaysListDuringAFling();
    void sidewaysListInTheEdgeStrip();
    void benchmarkSidewaysList();
    void pressAtOnceHiddenOrDisabled_data();
    void pressAtOnceHiddenOrDisabled();
    void pressAtOnceDestroyed();
    void pressAtOnceInRecycledDelegate_data();
    void pressAtOnceInRecycledDelegate();
    void pressAtOnceOutsideTarget();
    void pressAtOnceMouseAndOldMode();
    void pressAtOnceOnMarkerItem_data();
    void pressAtOnceOnMarkerItem();
    void drawerRowPressIsHeld();
    void drawerBlankPressIsHeld();
    void drawerListDragScrolls();
    void drawerDragToCloseOutsideList();
    void drawerPressAtOnceHandle();
    void overlayMadeAfterScroller_data();
    void overlayMadeAfterScroller();
    void pointerFilterRemovedWithLastScroller();
    void pointerFilterRemovedWhenPressThroughOff();
    void scrollerChangesWindow();
    void benchmarkPointerFilter();

private:
    QQuickItem *rowItem(QQuickItem *list, int index, const char *name) const;
    QQuickItem *button(int index) const { return rowItem(m_list, index, "button"); }
    QQuickItem *handle(int index) const { return rowItem(m_list, index, "handle"); }
    PlatformScroller *addScroller(QQuickItem *list);
    static void placeWindow(QQuickView *view)
    {
        view->resize(600, 600);
        view->setPosition(kWindowOffset);
    }
    double contentY(QQuickItem *list) const { return list->property("contentY").toDouble(); }
    static int count(QObject *o, const char *name) { return o->property(name).toInt(); }
    static QVariantList pressLog(QObject *o) { return o->property("pressLog").toList(); }
    static bool pressed(QObject *o) { return o->property("pressed").toBool(); }
    // the center of row index's button (x 100: left of its inner button)
    QPoint onButton(int index, int x = 100) const
    {
        return QPoint(x, int(index * 60 + 30 - contentY(m_list)));
    }
    QPoint onHandle(int index) const { return onButton(index, 592); }
    static void setPressAtOnce(QObject *item, bool on)
    {
        QObject *attached = qmlAttachedPropertiesObject<PlatformScroller>(item);
        QVERIFY(attached);
        attached->setProperty("pressAtOnce", on);
    }
    // the items marked with pressAtOnce, in every window
    static QList<QQuickItem *> marked()
    {
        QList<QQuickItem *> items;
        for (const PlatformScrollerAttached *a : PlatformScrollerAttached::marked())
            items.append(a->m_item.data());
        return items;
    }
    // the marks of items inside scope, after the deferred deletes ran. Counted per scope:
    // the scene's lists create the rows of their cache buffer after the first frames, so
    // the size of the whole registry depends on timing.
    static int markedIn(const QQuickItem *scope)
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        int n = 0;
        for (const PlatformScrollerAttached *a : PlatformScrollerAttached::marked())
            n += a->m_item && scope->isAncestorOf(a->m_item);
        return n;
    }
    // the attached object is in the registry; compares the pointer only, so it also finds
    // an entry whose object is gone
    static bool isMarked(const PlatformScrollerAttached *attached)
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return PlatformScrollerAttached::marked().contains(attached);
    }
    // opens kDrawerScene in the window, with a scroller on its list
    void openDrawer();
    // an item of 48 by 48 centered at `center` in the window's overlay (Qt Quick Controls'),
    // as a text selection handle's touch square, with a DragHandler (target null) of drag
    // threshold 36, above the scroller's 18; it counts its activations in `activations`
    QQuickItem *addOverlayHandle(QPoint center);
    // over the whole window, a Flickable scrolled by 100 with a scroller (pressThrough) and, at
    // y 300 of its content, a TextField or a TextArea ("field") with a TapHandler ("long") whose
    // long press threshold is 0.5 s; returns the Flickable, owned by the scene
    QQuickItem *addTextPage(const QByteArray &type);
    // a DragHandler on the scene's root, an ancestor of the list, as a bottom sheet's drag
    // (qt-quick-material3's BottomSheet: target null, yAxis only, threshold 18); counts its
    // activations in `activations`; owned by the scene
    QObject *addSheetHandler(bool bothAxes = false);
    // drags from `start` in moves 8 ms apart, `steps` one after another, and gives at the
    // touch down and after each move "d" when the scroller drags, else "-", with contentY:
    // "d:12.500"; `times` gets the ms since `since` (the touch down) at each of them
    QStringList traceDrag(QPoint start, const QList<QPoint> &steps, QPoint *end,
                          const QElapsedTimer &since, QList<qint64> *times);
    // a horizontal list over row 2 of the list, with buttons of 100 by 60
    QQuickItem *addStrip(const QByteArray &more = {}, QQuickItem *parent = nullptr);
    // the center of the button (x 100) or the handle (x 592) of the drawer's row index
    QPoint inDrawer(int index, int x = 100) const
    {
        return QPoint(x, int(260 + index * 60 + 30 - contentY(m_drawerList)));
    }
    // the scrollers' event filter on the application is installed: an event to any object
    // passes through it
    static bool pointerFilterInstalled()
    {
        QObject object;
        QEvent event(QEvent::User);
        const quint64 before = PlatformScroller::pointerFilterCalls();
        QCoreApplication::sendEvent(&object, &event);
        return PlatformScroller::pointerFilterCalls() != before;
    }
    // a touch press on row index's button in view is held, then a drag steals it
    void pressHeldThenStolen(QQuickView *view, PlatformScroller *scroller, int index);
    // the scroller holds a touch press for the press timeout
    bool held() const { return m_scroller->m_heldPress != nullptr; }
    void touchPress(QPoint p) { QTest::touchEvent(m_view.get(), m_touch).press(0, p); }
    void touchMove(QPoint p) { QTest::touchEvent(m_view.get(), m_touch).move(0, p); }
    void touchRelease(QPoint p) { QTest::touchEvent(m_view.get(), m_touch).release(0, p); }
    // n moves of `step` 8 ms apart (a finger at 120 Hz); returns the end point
    QPoint touchDrag(QPoint from, QPoint step, int n);
    bool tracking(PlatformScroller *s) const
    {
        return s->m_touch.state != PlatformScroller::Touch::None;
    }
    bool dragging(PlatformScroller *s) const
    {
        return s->m_touch.state == PlatformScroller::Touch::Dragging;
    }
    bool flinging(PlatformScroller *s) const
    {
        return s->m_activity == PlatformScroller::Activity::Ballistic;
    }
    // the fling's speed at its last frame, lp/s
    double speed() const
    {
        return m_scroller->m_sim ? std::abs(m_scroller->m_sim->dx(m_scroller->m_simLastT)) : 0.0;
    }
    // waits until the fling is slower than `v` and slowing down; false if it ended first
    bool slowerThan(double v)
    {
        double before = speed();
        QElapsedTimer clock;
        clock.start();
        while (flinging(m_scroller) && clock.elapsed() < 6000) {
            const double now = speed();
            if (now < v && now < before)
                return true;
            if (now != before) // a new frame
                before = now;
            QTest::qWait(2);
        }
        return false;
    }
    // the button of the row 5 rows below the window's top now, and a point on it
    QQuickItem *buttonInView(QPoint *at) const
    {
        const int top = int(contentY(m_list));
        *at = QPoint(100, 5 * 60 + 30 - top % 60);
        return button(top / 60 + 5);
    }

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_root = nullptr;
    QQuickItem *m_list = nullptr;
    PlatformScroller *m_scroller = nullptr;
    QPointingDevice *m_touch = nullptr;
    QObject *m_drawer = nullptr;
    QQuickItem *m_drawerList = nullptr;
};

void PressThroughTest::initTestCase()
{
    m_touch = QTest::createTouchDevice();
}

void PressThroughTest::init()
{
    m_view = std::make_unique<QQuickView>();
    placeWindow(m_view.get());
    QQmlComponent component(m_view->engine());
    component.setData(kScene, QUrl("pressthroughtest.qml"));
    m_root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_root, qPrintable(component.errorString()));
    m_root->setParentItem(m_view->contentItem());
    m_list = m_root->property("list").value<QQuickItem *>();
    m_scroller = addScroller(m_list);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void PressThroughTest::cleanup()
{
    delete m_drawer;
    m_drawer = nullptr;
    m_drawerList = nullptr;
    delete m_root;
    m_root = nullptr;
    m_view.reset();
}

PlatformScroller *PressThroughTest::addScroller(QQuickItem *list)
{
    auto *scroller = new PlatformScroller;
    scroller->setParent(list);
    scroller->setPhysics(PlatformScroller::Bouncing);
    scroller->setTarget(list);
    scroller->setPressThrough(true);
    return scroller;
}

QQuickItem *PressThroughTest::rowItem(QQuickItem *list, int index, const char *name) const
{
    QQuickItem *row = nullptr;
    QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row),
                              Q_ARG(int, index));
    if (!row || !name)
        return row;
    return row->findChild<QQuickItem *>(QLatin1String(name));
}

QPoint PressThroughTest::touchDrag(QPoint from, QPoint step, int n)
{
    QPoint p = from;
    for (int i = 0; i < n; ++i) {
        QTest::qWait(8);
        p += step;
        touchMove(p);
    }
    return p;
}

// ---------------------------------------------------------------- touch

void PressThroughTest::touchTapIsDelayed()
{
    QQuickItem *b = button(2);
    QVERIFY(b);
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    touchPress(onButton(2));
    QVERIFY(!pressed(b));
    QTest::qWait(int(flutter::kPressTimeoutMs / 2));
    QVERIFY(!pressed(b)); // not before the press timeout
    QTRY_VERIFY(pressed(b));
    touchMove(onButton(2) + QPoint(0, 4)); // within the slop: still a tap
    touchRelease(onButton(2) + QPoint(0, 4));
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 1);
    QCOMPARE(count(b, "cancels"), 0);
    QVERIFY(b->hasActiveFocus()); // Qt.StrongFocus: a press focuses
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(!tracking(m_scroller));
}

// A press near the list's right or bottom edge, where its global position lies beyond the
// window's size, is held like any other press.
void PressThroughTest::touchPressNearEdgeIsHeld_data()
{
    QTest::addColumn<QByteArray>("name");
    QTest::addColumn<int>("index");
    QTest::addColumn<int>("x");
    QTest::newRow("right edge, on a slider") << QByteArray("slider") << 2 << 450;
    QTest::newRow("bottom edge, on a button") << QByteArray("button") << 8 << 100;
}

void PressThroughTest::touchPressNearEdgeIsHeld()
{
    QFETCH(QByteArray, name);
    QFETCH(int, index);
    QFETCH(int, x);
    QCOMPARE(m_view->position(), kWindowOffset);
    QQuickItem *item = rowItem(m_list, index, name.constData());
    QVERIFY(item);
    const QPoint p = onButton(index, x);
    QVERIFY(!QRect(QPoint(), m_view->size()).contains(m_view->mapToGlobal(p)));
    touchPress(p);
    QVERIFY(held());
    QVERIFY(!pressed(item));
    QTest::qWait(int(flutter::kPressTimeoutMs / 2));
    QVERIFY(!pressed(item)); // not before the press timeout
    QTRY_VERIFY(pressed(item));
    touchRelease(p);
    QVERIFY(!pressed(item));
    QVERIFY(!tracking(m_scroller));
}

// A move within the slop keeps the held press: the scroller measures it from the press,
// not from the window's place on the screen.
void PressThroughTest::touchSmallMoveKeepsHeldPress()
{
    QCOMPARE(m_view->position(), kWindowOffset);
    QQuickItem *b = button(2);
    QVERIFY(b);
    touchPress(onButton(2));
    QVERIFY(held());
    QTest::qWait(8);
    const QPoint moved = onButton(2) + QPoint(0, 3);
    touchMove(moved);
    QVERIFY(!dragging(m_scroller));
    QVERIFY(held());
    QTRY_VERIFY(pressed(b));
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    touchRelease(moved);
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 1);
    QCOMPARE(count(b, "cancels"), 0);
    QCOMPARE(contentY(m_list), 0.0);
}

// Never before the timeout. How late it may come is up to the machine's load, so that is only
// printed.
void PressThroughTest::touchTimeoutIsPrecise()
{
    QQuickItem *b = button(2);
    double earliest = 1e9, latest = 0;
    for (int i = 0; i < 12; ++i) {
        QTest::qWait(3 * i); // coarse timers are moved to common points in time
        QElapsedTimer clock;
        clock.start();
        QTest::touchEvent(m_view.get(), m_touch).press(0, onButton(2));
        while (!pressed(b) && clock.elapsed() < 1000)
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 1);
        const double ms = clock.nsecsElapsed() / 1e6;
        QTest::touchEvent(m_view.get(), m_touch).release(0, onButton(2));
        earliest = std::min(earliest, ms);
        latest = std::max(latest, ms);
    }
    qInfo("the press came after %.1f to %.1f ms", earliest, latest);
    QVERIFY(earliest >= flutter::kPressTimeoutMs);
}

// An app may hold presses longer than Flutter's press timeout (UIScrollView holds them until
// its own timer fires): pressTimeout is the scroller's, in ms, 100 by default
void PressThroughTest::touchTimeoutIsTheScrollersOwn()
{
    QCOMPARE(m_scroller->property("pressTimeout").toDouble(), flutter::kPressTimeoutMs);
    QSignalSpy changed(m_scroller, SIGNAL(pressTimeoutChanged()));
    m_scroller->setProperty("pressTimeout", 150.0);
    QCOMPARE(changed.size(), 1);
    m_scroller->setProperty("pressTimeout", 150.0);
    QCOMPARE(changed.size(), 1);
    QQuickItem *b = button(2);
    QElapsedTimer clock;
    clock.start();
    touchPress(onButton(2));
    QTest::qWait(int(flutter::kPressTimeoutMs) + 25);
    QVERIFY(!pressed(b)); // still held after Flutter's timeout
    while (!pressed(b) && clock.elapsed() < 1000)
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 1);
    const double ms = clock.nsecsElapsed() / 1e6;
    qInfo("the press came after %.1f ms", ms);
    QVERIFY(ms >= 150.0);
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 1);
    m_scroller->setProperty("pressTimeout", flutter::kPressTimeoutMs);
}

void PressThroughTest::touchLiftBeforeTimeout()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QVERIFY(!pressed(b));
    touchRelease(onButton(2));
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 1);
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5)); // nothing more when the timeout passes
    QCOMPARE(pressLog(b).size(), 2);
    QCOMPARE(count(b, "clicks"), 1);
}

// Qt gives a TouchCancel the points that are down, one still held as a press
void PressThroughTest::touchCancelWhileHeld()
{
    const QPoint p = onButton(5);
    touchPress(p);
    QVERIFY(held());
    QTouchEvent cancel(QEvent::TouchCancel, m_touch);
    QCoreApplication::sendEvent(m_view.get(), &cancel);
    QVERIFY(!held());
    QVERIFY(!tracking(m_scroller));
    const double before = contentY(m_list);
    touchRelease(touchDrag(p, QPoint(0, -12), 8));
    QCOMPARE(contentY(m_list), before);
    QCOMPARE(count(button(5), "clicks"), 0);
}

void PressThroughTest::touchDragBeforeTimeoutDropsPress()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    const QPoint end = touchDrag(onButton(2), QPoint(0, -10), 4);
    QVERIFY(dragging(m_scroller));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(end);
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 0);
    QVERIFY(contentY(m_list) > 0.0);
}

void PressThroughTest::touchDragAfterTimeoutCancels()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QTRY_VERIFY(pressed(b));
    const QPoint end = touchDrag(onButton(2), QPoint(0, -12), 12);
    QVERIFY(dragging(m_scroller));
    QVERIFY(!pressed(b));
    QCOMPARE(count(b, "cancels"), 1);
    touchRelease(end);
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 1);
    QVERIFY(contentY(m_list) > 0.0);
    QVERIFY(flinging(m_scroller));
}

void PressThroughTest::touchPressAndHold()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    // counted by the button from the replayed press, with the style's interval
    const int hold = QGuiApplication::styleHints()->mousePressAndHoldInterval();
    QTRY_COMPARE_WITH_TIMEOUT(count(b, "holds"), 1, hold + 2000);
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 0); // a handled press and hold is no click
}

void PressThroughTest::secondFingerTaps_data()
{
    QTest::addColumn<bool>("held");
    QTest::newRow("while the first press is held") << true;
    QTest::newRow("while the first button is pressed") << false;
}

// the scroller follows the first finger only, so the second one is the content's
void PressThroughTest::secondFingerTaps()
{
    QFETCH(bool, held);
    QQuickItem *first = button(2);
    QQuickItem *second = button(5);
    QVERIFY(first && second);
    touchPress(onButton(2));
    if (!held)
        QTRY_VERIFY(pressed(first));
    QTest::touchEvent(m_view.get(), m_touch).stationary(0).press(1, onButton(5));
    QVERIFY(pressed(second));
    QVERIFY(pressed(first));
    QTest::touchEvent(m_view.get(), m_touch).stationary(0).move(1, onButton(5) + QPoint(2, 0));
    QTest::touchEvent(m_view.get(), m_touch).stationary(0).release(1, onButton(5) + QPoint(2, 0));
    QCOMPARE(count(second, "clicks"), 1);
    QVERIFY(pressed(first));
    QCOMPARE(count(first, "cancels"), 0);
    touchRelease(onButton(2));
    QCOMPARE(count(first, "clicks"), 1);
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(!tracking(m_scroller));
}

// a list that a finger scrolls is not tapped with another one
void PressThroughTest::secondFingerWhileScrolling()
{
    QQuickItem *second = button(5);
    touchPress(onButton(2));
    const QPoint at = touchDrag(onButton(2), QPoint(0, -10), 5);
    QVERIFY(dragging(m_scroller));
    const double before = contentY(m_list);
    QTest::touchEvent(m_view.get(), m_touch).stationary(0).press(1, onButton(5));
    QTest::touchEvent(m_view.get(), m_touch).stationary(0).release(1, onButton(5));
    QCOMPARE(count(second, "clicks"), 0);
    QCOMPARE(pressLog(second), QVariantList());
    touchDrag(at, QPoint(0, -10), 3);
    QCOMPARE(contentY(m_list), before + 30);
    touchRelease(at + QPoint(0, -30));
}

// Below 50 lp/s a fling no longer keeps its rows from a press: the tap reaches the row, and the
// list stops where it is (deliberate deviation, PlatformScroller::contentIgnoresPointer)
void PressThroughTest::tapOnASlowFlingReachesTheRow()
{
    const QPoint start = onButton(8);
    touchPress(start);
    touchRelease(touchDrag(start, QPoint(0, -15), 10));
    QVERIFY(flinging(m_scroller));
    QVERIFY(slowerThan(40));
    QPoint p;
    QQuickItem *b = buttonInView(&p);
    QVERIFY(b);
    touchPress(p);
    const double atPress = contentY(m_list);
    QVERIFY(!flinging(m_scroller)); // held
    QTest::qWait(30);
    touchRelease(p);
    QTRY_COMPARE(count(b, "clicks"), 1);
    QVERIFY(std::abs(contentY(m_list) - atPress) < 1.0);
}

// above it a press only stops the fling, as in Flutter
void PressThroughTest::tapOnAFastFlingOnlyStopsIt()
{
    const QPoint start = onButton(8);
    touchPress(start);
    touchRelease(touchDrag(start, QPoint(0, -15), 10));
    QVERIFY(slowerThan(210));
    QVERIFY(speed() > 150);
    QPoint p;
    QQuickItem *b = buttonInView(&p);
    QVERIFY(b);
    touchPress(p);
    const double atPress = contentY(m_list);
    QVERIFY(!flinging(m_scroller));
    QTest::qWait(30);
    touchRelease(p);
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QVERIFY(std::abs(contentY(m_list) - atPress) < 1.0);
}

// a fling onto the top bounces back; once the bounce is nearly at rest, a tap reaches the row
void PressThroughTest::tapOnANearlyRestingBounce()
{
    m_list->setProperty("contentY", 300);
    const QPoint start = onButton(6);
    touchPress(start);
    touchRelease(touchDrag(start, QPoint(0, 15), 10));
    QVERIFY(flinging(m_scroller));
    QTRY_VERIFY_WITH_TIMEOUT(contentY(m_list) < -1 || !flinging(m_scroller), 3000);
    QVERIFY(flinging(m_scroller)); // beyond the top
    // on its way back: the content moves down toward the top again
    QTRY_VERIFY_WITH_TIMEOUT(
            !flinging(m_scroller) || m_scroller->m_sim->dx(m_scroller->m_simLastT) > 60, 3000);
    QVERIFY(slowerThan(40));
    QVERIFY(contentY(m_list) < 0);
    QQuickItem *b = button(2);
    const QPoint p = onButton(2);
    touchPress(p);
    QVERIFY(!flinging(m_scroller));
    QTest::qWait(30);
    touchRelease(p);
    QTRY_COMPARE(count(b, "clicks"), 1);
    QTRY_COMPARE(contentY(m_list), 0.0); // and the list goes back onto its top
}

// The turn of a bounce beyond an edge is slower than 50 lp/s for a moment only, on its way back:
// there the rows still get nothing. Frames by hand.
void PressThroughTest::turnOfABounceIgnoresTaps()
{
    m_scroller->m_testMode = true;
    m_list->setProperty("contentY", 100);
    m_scroller->setActivity(PlatformScroller::Activity::Drag, true);
    m_scroller->goBallistic(-1500.0);
    QVERIFY(flinging(m_scroller));
    bool turned = false, beyond = false, tapsAtTheEnd = false;
    for (double t = 0; t < 4000 && flinging(m_scroller); t += 1) {
        m_scroller->frameTick(t);
        if (!flinging(m_scroller))
            break;
        beyond = beyond || contentY(m_list) < -1;
        const double dx = m_scroller->m_sim->dx(m_scroller->m_simLastT);
        if (beyond && !turned && dx > 0) { // just past the turn
            turned = true;
            QVERIFY2(speed() < 50, qPrintable(QString::number(speed())));
            QVERIFY(m_scroller->contentIgnoresPointer());
        }
        if (turned && speed() < 30)
            tapsAtTheEnd = tapsAtTheEnd || !m_scroller->contentIgnoresPointer();
    }
    QVERIFY(beyond);
    QVERIFY(turned);
    QVERIFY(tapsAtTheEnd);
}

// the curve of a fling is the simulation's, with or without a tap beside it at its end
void PressThroughTest::lateTapElsewhereLeavesTheCurve()
{
    m_scroller->m_testMode = true;
    m_root->property("popup").value<QObject *>()->setProperty("visible", true);
    QTest::qWait(50);
    const auto run = [this](bool tap) {
        m_scroller->setActivity(PlatformScroller::Activity::Idle, false);
        m_list->setProperty("contentY", 0);
        m_scroller->setActivity(PlatformScroller::Activity::Drag, true);
        m_scroller->goBallistic(1500.0);
        QStringList positions;
        bool tapped = false;
        for (double t = 0; t < 4000 && flinging(m_scroller); t += 16) {
            m_scroller->frameTick(t);
            positions << QString::number(contentY(m_list), 'f', 4);
            if (tap && !tapped && speed() < 40) {
                tapped = true;
                touchPress(QPoint(150, 150)); // on the popup's button
                touchRelease(QPoint(150, 150));
            }
        }
        return positions;
    };
    const QStringList plain = run(false);
    const QStringList tapped = run(true);
    QVERIFY(plain.size() > 100);
    QCOMPARE(tapped, plain);
    QCOMPARE(m_root->property("popupButton").value<QObject *>()->property("clicks").toInt(), 1);
}

void PressThroughTest::touchDuringFlingStopsIt()
{
    const QPoint start = onButton(8);
    touchPress(start);
    touchRelease(touchDrag(start, QPoint(0, -15), 10));
    QVERIFY(flinging(m_scroller));
    // the middle of the button of the row that lies 5 rows below the window's top now
    const int top = int(contentY(m_list));
    const QPoint p(100, 5 * 60 + 30 - top % 60);
    QQuickItem *b = button(top / 60 + 5);
    QVERIFY(b);
    touchPress(p);
    const double atPress = contentY(m_list);
    QVERIFY(!flinging(m_scroller)); // held
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    QVERIFY(pressLog(b).isEmpty());
    touchRelease(p);
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QVERIFY(std::abs(contentY(m_list) - atPress) < 1.0);
}

void PressThroughTest::touchNestedButton()
{
    QQuickItem *outer = button(3);
    QQuickItem *inner = rowItem(m_list, 3, "inner");
    QVERIFY(inner);
    touchPress(onButton(3, 270));
    touchRelease(onButton(3, 270));
    QCOMPARE(count(inner, "clicks"), 1);
    QCOMPARE(count(outer, "clicks"), 0);
}

// a press no row takes stops in the list, as on Flutter's opaque Scrollable
void PressThroughTest::touchBlankRowStaysInList()
{
    QObject *below = m_root->property("below").value<QObject *>();
    touchPress(onButton(2, 330));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(onButton(2, 330));
    QCOMPARE(count(below, "presses"), 0);
    // nothing in the arena but the drag: it takes the first move
    touchPress(onButton(2, 330));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchMove(onButton(2, 330) + QPoint(0, -2));
    QVERIFY(dragging(m_scroller));
    touchRelease(onButton(2, 330) + QPoint(0, -2));
}

// Nothing under the finger takes a press: the drag is alone in the arena and wins at the
// touch down, so the first move counts in full (Flutter: gestures/arena.dart, _resolveByDefault)
void PressThroughTest::blankDragKeepsFirstMove()
{
    touchPress(onButton(2, 330));
    QVERIFY(!held());
    QVERIFY(dragging(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    touchMove(onButton(2, 330) + QPoint(0, -40));
    QCOMPARE(contentY(m_list), 40.0);
    touchRelease(onButton(2, 330) + QPoint(0, -40));
}

// the same with a slow finger: no 18 lp of slop are lost, only what iOS's own start
// threshold takes from the first move (ScrollDragController)
void PressThroughTest::blankDragInSmallSteps()
{
    QPoint p = onButton(2, 330);
    touchPress(p);
    for (int i = 0; i < 5; ++i)
        touchMove(p += QPoint(0, -4));
    QVERIFY(std::abs(contentY(m_list) - (flutter::kDragStartMotionThreshold / 3.0 + 4 * 4)) < 1e-6);
    touchRelease(p);
}

// a stylus, which Qt Quick's items get as a mouse with another pointer type
void PressThroughTest::stylusDrags()
{
    const QPointingDevice pen("pen", 77, QInputDevice::DeviceType::Stylus,
                              QPointingDevice::PointerType::Pen,
                              QInputDevice::Capability::Position, 1, 1);
    const auto send = [&](QEvent::Type type, QPoint at) {
        const bool up = type == QEvent::MouseButtonRelease;
        QMouseEvent event(type, at, m_view->mapToGlobal(at),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          up ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier, &pen);
        QCoreApplication::sendEvent(m_view.get(), &event);
    };
    const QPoint blank = onButton(2, 330);
    send(QEvent::MouseButtonPress, blank);
    QVERIFY(dragging(m_scroller));
    send(QEvent::MouseMove, blank + QPoint(0, -40));
    QCOMPARE(contentY(m_list), 40.0);
    send(QEvent::MouseButtonRelease, blank + QPoint(0, -40));
    QTRY_VERIFY(!flinging(m_scroller));

    QQuickItem *b = button(4);
    const QPoint start = b->mapToScene({ 50, 25 }).toPoint();
    send(QEvent::MouseButtonPress, start);
    QVERIFY(pressed(b));
    for (int y = 10; y <= 60; y += 10)
        send(QEvent::MouseMove, start - QPoint(0, y));
    QVERIFY(dragging(m_scroller));
    QCOMPARE(count(b, "cancels"), 1);
    send(QEvent::MouseButtonRelease, start - QPoint(0, 60));
}

// the drag that won at the touch down shows no scroll indicator before it moves
void PressThroughTest::blankTapMovesNothing()
{
    QQuickItem *indicator = nullptr;
    for (QQuickItem *child : m_list->childItems()) {
        if (child->inherits("QQuickScrollIndicator"))
            indicator = child;
    }
    QVERIFY(indicator);
    QSignalSpy active(indicator, SIGNAL(activeChanged()));
    QVERIFY(active.isValid());
    QObject *below = m_root->property("below").value<QObject *>();
    const QPoint p = onButton(2, 330);
    touchPress(p);
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(p);
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(!tracking(m_scroller));
    QVERIFY(!m_scroller->scrolling());
    QCOMPARE(active.size(), 0);
    QCOMPARE(count(below, "presses"), 0);
    touchPress(p);
    touchMove(p + QPoint(0, -40));
    QVERIFY(indicator->property("active").toBool());
    touchRelease(p + QPoint(0, -40));
}

// What Qt Quick would offer the press to keeps the slop of before; anything else leaves the
// drag alone. The object is put over the blank strip of row 2 (x 325 to 335).
void PressThroughTest::blankPressOrTaker_data()
{
    QTest::addColumn<QByteArray>("qml");
    QTest::addColumn<bool>("taker");
    const auto inItem = [](const QByteArray &body) {
        return "Item { x: 324; width: 12; height: 60; " + body + " }";
    };
    const QByteArray at = " { x: 324; width: 12; height: 60";
    QTest::newRow("MouseArea") << "MouseArea" + at + " }" << true;
    QTest::newRow("MouseArea deep inside")
            << inItem("Item { anchors.fill: parent; MouseArea { anchors.fill: parent } }") << true;
    QTest::newRow("MouseArea outside its parent")
            << QByteArray("Item { MouseArea { x: 324; width: 12; height: 60 } }") << true;
    QTest::newRow("MouseArea clipped away")
            << QByteArray("Item { width: 10; height: 60; clip: true; "
                          "MouseArea { x: 324; width: 12; height: 60 } }") << false;
    QTest::newRow("Button") << "Button" + at + " }" << true;
    QTest::newRow("TextField") << "TextField" + at + " }" << true;
    QTest::newRow("Slider") << "Slider" + at + " }" << true;
    QTest::newRow("horizontal list")
            << "ListView" + at + "; orientation: ListView.Horizontal }" << true;
    QTest::newRow("MultiPointTouchArea") << "MultiPointTouchArea" + at + " }" << true;
    QTest::newRow("TapHandler") << inItem("TapHandler {}") << true;
    QTest::newRow("DragHandler") << inItem("DragHandler {}") << true;
    QTest::newRow("PointHandler") << inItem("PointHandler {}") << true;
    QTest::newRow("handler with a margin")
            << QByteArray("Item { x: 300; width: 10; height: 60; TapHandler { margin: 30 } }")
            << true;
    // attached to the row from outside: the row is its parent all the same
    QTest::newRow("handler from outside") << QByteArray("TapHandler {}") << true;
    QTest::newRow("handler on a Text") << "Text" + at + "; text: 'a'; TapHandler {} }" << true;
    QTest::newRow("link in a Text")
            << "Text" + at + "; text: '<a href=\"b\">aaaa</a>'; font.pixelSize: 30; "
                             "verticalAlignment: Text.AlignVCenter }" << true;
    // not takers, but not told apart from one: Qt makes an item with a handler accept the
    // mouse, so these keep the slop
    QTest::newRow("unclear: HoverHandler") << inItem("HoverHandler {}") << true;
    QTest::newRow("unclear: WheelHandler") << inItem("WheelHandler {}") << true;
    QTest::newRow("unclear: disabled TapHandler")
            << inItem("TapHandler { enabled: false }") << true;
    QTest::newRow("plain Item") << inItem("") << false;
    QTest::newRow("Text") << "Text" + at + "; text: 'a' }" << false;
    QTest::newRow("Label") << "Label" + at + "; text: 'a' }" << false;
    QTest::newRow("Rectangle") << "Rectangle" + at + " }" << false;
    QTest::newRow("invisible MouseArea") << "MouseArea" + at + "; visible: false }" << false;
    QTest::newRow("disabled MouseArea") << "MouseArea" + at + "; enabled: false }" << false;
    QTest::newRow("disabled Button") << "Button" + at + "; enabled: false }" << false;
}

void PressThroughTest::blankPressOrTaker()
{
    QFETCH(QByteArray, qml);
    QFETCH(bool, taker);
    QQuickItem *row = button(2)->parentItem();
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\nimport QtQuick.Controls.Basic\n" + qml, QUrl("taker.qml"));
    std::unique_ptr<QObject> object(component.createWithInitialProperties(
            { { "parent", QVariant::fromValue(row) } }));
    QVERIFY2(object, qPrintable(component.errorString()));
    const QPoint p = onButton(2, 330);
    touchPress(p);
    // a text input takes its press at once, not held (textFieldLongPressOnTime)
    const bool atOnce = qml.startsWith("TextField");
    QCOMPARE(held(), taker && !atOnce);
    QCOMPARE(dragging(m_scroller), !taker);
    touchMove(p + QPoint(0, -40));
    QVERIFY(dragging(m_scroller));
    QCOMPARE(contentY(m_list), taker ? 0.0 : 40.0);
    touchRelease(p + QPoint(0, -40));
}

// A HoverHandler given to the list, as a scroll bar has one for a mouse near it, lands on the
// content item; it takes no press
void PressThroughTest::blankPressWithHoverOnTheList()
{
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\nHoverHandler {}", QUrl("hover.qml"));
    std::unique_ptr<QObject> handler(component.create());
    QVERIFY2(handler, qPrintable(component.errorString()));
    QVERIFY(handler->setProperty("parent", QVariant::fromValue(m_list)));
    const QPoint p = onButton(2, 330);
    touchPress(p);
    QVERIFY(!held());
    touchMove(p + QPoint(0, -12));
    QVERIFY(contentY(m_list) > 0.0);
    touchRelease(p + QPoint(0, -12));
}

// a handler that other code attached to the row, in QML or in C++, still gets its tap
void PressThroughTest::handlerFromOutsideIsTapped()
{
    QQuickItem *row = button(2)->parentItem();
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\n"
                      "TapHandler { property int taps: 0; onTapped: taps++ }", QUrl("tap.qml"));
    std::unique_ptr<QObject> handler(component.create());
    QVERIFY2(handler, qPrintable(component.errorString()));
    QVERIFY(handler->setProperty("parent", QVariant::fromValue(row)));
    touchPress(onButton(2, 330));
    QVERIFY(held());
    touchRelease(onButton(2, 330));
    QCOMPARE(count(handler.get(), "taps"), 1);
    QCOMPARE(contentY(m_list), 0.0);
}

// A handler that watches the finger since the touch down does not keep the held press from the
// control under it
void PressThroughTest::heldPressPastAHandler()
{
    QQuickItem *row = button(2)->parentItem();
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\nDragHandler { target: null }", QUrl("drag.qml"));
    std::unique_ptr<QObject> handler(component.create());
    QVERIFY2(handler, qPrintable(component.errorString()));
    QVERIFY(handler->setProperty("parent", QVariant::fromValue(row)));
    touchPress(onButton(2));
    QVERIFY(held());
    QTRY_VERIFY(!held());
    QVERIFY(pressed(button(2)));
    touchRelease(onButton(2));
    QCOMPARE(count(button(2), "clicks"), 1);
}

// An item around the list that may take the touch competes as before, wherever the press is
void PressThroughTest::blankPressUnderRival_data()
{
    QTest::addColumn<QByteArray>("around"); // the list goes into its property `place`
    QTest::addColumn<bool>("rival");
    QTest::newRow("plain Item")
            << QByteArray("Item { property Item place: this; width: 600; height: 600 }") << false;
    QTest::newRow("Page")
            << QByteArray("Page { property Item place: contentItem; width: 600; height: 600 }")
            << false;
    QTest::newRow("SwipeView")
            << QByteArray("SwipeView { property Item place: first; width: 600; height: 600; "
                          "Item { id: first } Item {} }") << true;
    QTest::newRow("DragHandler")
            << QByteArray("Item { property Item place: this; width: 600; height: 600; "
                          "DragHandler { yAxis.enabled: false } }") << true;
    QTest::newRow("HoverHandler")
            << QByteArray("Item { property Item place: this; width: 600; height: 600; "
                          "HoverHandler {} }") << false;
}

void PressThroughTest::blankPressUnderRival()
{
    QFETCH(QByteArray, around);
    QFETCH(bool, rival);
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\nimport QtQuick.Controls.Basic\n" + around,
                      QUrl("around.qml"));
    std::unique_ptr<QQuickItem> outer(qobject_cast<QQuickItem *>(
            component.createWithInitialProperties({ { "parent", QVariant::fromValue(m_root) } })));
    QVERIFY2(outer, qPrintable(component.errorString()));
    auto *place = outer->property("place").value<QQuickItem *>();
    QVERIFY(place);
    m_list->setParentItem(place);
    const QPoint p = onButton(2, 330);
    touchPress(p);
    QCOMPARE(held(), rival);
    QCOMPARE(dragging(m_scroller), !rival);
    touchRelease(p);
    m_list->setParentItem(m_root);
}

// A filtering ancestor that says where it may take a press (PressRival) competes only there
void PressThroughTest::blankPressUnderRivalInParts()
{
    StripFilter filter;
    filter.setParentItem(m_root);
    filter.setSize(QSizeF(600, 600));
    m_list->setParentItem(&filter);
    touchPress(onButton(2, 330));
    QVERIFY(!held());
    QVERIFY(dragging(m_scroller));
    touchRelease(onButton(2, 330));
    touchPress(onButton(2, 10)); // blank as well, in the filter's strip
    QVERIFY(held());
    touchRelease(onButton(2, 10));
    m_list->setParentItem(m_root);
}

// PageNavigator filters the events of its pages for the back swipe only, and its first page
// has none
void PressThroughTest::blankPressInNavigator()
{
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\nimport NativeExtras.Navigation\n"
                      "PageNavigator { width: 600; height: 600; initialPage: Item {} }",
                      QUrl("navigator.qml"));
    std::unique_ptr<QQuickItem> navigator(qobject_cast<QQuickItem *>(
            component.createWithInitialProperties({ { "parent", QVariant::fromValue(m_root) } })));
    QVERIFY2(navigator, qPrintable(component.errorString()));
    m_list->setParentItem(navigator.get());
    m_list->setZ(1); // over the navigator's own page
    touchPress(onButton(2, 330));
    QVERIFY(!held());
    QVERIFY(dragging(m_scroller));
    touchRelease(onButton(2, 330));
    m_list->setParentItem(m_root);
}

// the scroller's own edge strip: the back swipe and the scroll compete there as before
void PressThroughTest::blankPressInEdgeStrip()
{
    m_scroller->setEdgeGesture(true, 20);
    QSignalSpy started(m_scroller, &PlatformScroller::edgeDragStarted);
    const QPoint p = onButton(2, 10); // left of the button
    touchPress(p);
    QVERIFY(!dragging(m_scroller));
    touchRelease(touchDrag(p, QPoint(8, 0), 5));
    QCOMPARE(started.size(), 1);
    QCOMPARE(contentY(m_list), 0.0);
}

// a control that keeps its grab (a slider after its own drag threshold) keeps the touch
void PressThroughTest::keptGrabIsNotStolen()
{
    QQuickItem *slider = rowItem(m_list, 2, "slider");
    QVERIFY(slider);
    const QPoint start(400, 150);
    touchPress(start);
    QTRY_VERIFY(pressed(slider));
    QPoint p = touchDrag(start, QPoint(4, 0), 10);
    QVERIFY(slider->keepTouchGrab() || slider->keepMouseGrab());
    const double value = slider->property("value").toDouble();
    QVERIFY(value > 0.0);
    p = touchDrag(p, QPoint(0, -10), 6);
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(pressed(slider));
    touchRelease(p);
}

void PressThroughTest::indicatorWhileScrolling()
{
    QQuickItem *indicator = nullptr;
    for (QQuickItem *child : m_list->childItems()) {
        if (child->inherits("QQuickScrollIndicator"))
            indicator = child;
    }
    QVERIFY(indicator);
    QVERIFY(!indicator->property("active").toBool());
    touchPress(onButton(2));
    const QPoint end = touchDrag(onButton(2), QPoint(0, -12), 12);
    QVERIFY(indicator->property("active").toBool());
    touchRelease(end);
    QVERIFY(flinging(m_scroller));
    QVERIFY(indicator->property("active").toBool());
    QTRY_VERIFY_WITH_TIMEOUT(!flinging(m_scroller), 10000);
    QVERIFY(!indicator->property("active").toBool());
}

// ---------------------------------------------------------------- mouse

void PressThroughTest::mouseTapIsImmediate()
{
    QQuickItem *b = button(2);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QVERIFY(pressed(b)); // no press timeout for the mouse
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 1);
}

void PressThroughTest::mouseDoesNotDrag_data()
{
    QTest::addColumn<bool>("pressThrough");
    QTest::addColumn<int>("x");
    QTest::newRow("on a button") << true << 100;
    QTest::newRow("where nothing is") << true << 330;
    QTest::newRow("without pressThrough") << false << 100;
}

void PressThroughTest::mouseDoesNotDrag()
{
    QFETCH(bool, pressThrough);
    QFETCH(int, x);
    m_scroller->setPressThrough(pressThrough);
    m_scroller->setProperty("tapEnabled", true);
    QSignalSpy tapped(m_scroller, &PlatformScroller::tapped);
    QObject *below = m_root->property("below").value<QObject *>();
    const QPoint start = onButton(4, x);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, start);
    for (int y = 10; y <= 100; y += 10)
        QTest::mouseMove(m_view.get(), start - QPoint(0, y));
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, start - QPoint(0, 100));
    QCOMPARE(count(button(4), "clicks"), 0);
    QCOMPARE(tapped.size(), 0);
    QCOMPARE(count(below, "presses"), 0);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QCOMPARE(count(button(2), "clicks"), pressThrough ? 1 : 0);
    QCOMPARE(tapped.size(), pressThrough ? 0 : 1);
}

// what flings ignores pointers, and a mouse holds nothing
void PressThroughTest::mouseDuringAFling()
{
    touchPress(onButton(8));
    touchRelease(touchDrag(onButton(8), QPoint(0, -15), 10));
    QVERIFY(flinging(m_scroller));
    const int row = int(contentY(m_list)) / 60 + 5;
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, QPoint(100, 300));
    QVERIFY(flinging(m_scroller));
    for (int i = row - 1; i <= row + 1; ++i)
        QVERIFY(pressLog(button(i)).isEmpty());
}

// The pointer moves with no button down between a press and its release: the real pointer, while
// a test clicks. That is no drag, and the click stays a click.
void PressThroughTest::mouseMovesWithoutButton()
{
    QQuickItem *b = button(2);
    const QPoint at = onButton(2);
    const double before = contentY(m_list);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, at);
    for (const QPoint &p : { at + QPoint(0, 150), at + QPoint(0, 250) }) {
        QMouseEvent move(QEvent::MouseMove, p, m_view->mapToGlobal(p), Qt::NoButton, Qt::NoButton,
                         Qt::NoModifier);
        QCoreApplication::sendEvent(m_view.get(), &move);
    }
    QVERIFY(!dragging(m_scroller));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, at);
    QCOMPARE(count(b, "clicks"), 1);
    QCOMPARE(contentY(m_list), before);
}

// A press whose release never came (it went to another window, say): the next press starts anew.
void PressThroughTest::mouseReleaseLost()
{
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, onButton(4));
    const QPoint at = onButton(2);
    QMouseEvent press(QEvent::MouseButtonPress, at, m_view->mapToGlobal(at), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(m_view.get(), &press);
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, at);
    QCOMPARE(count(button(2), "clicks"), 1);
    QCOMPARE(count(button(4), "clicks"), 0);
}

void PressThroughTest::mouseBlankRowStaysInList()
{
    QObject *below = m_root->property("below").value<QObject *>();
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, onButton(2, 330));
    QCOMPARE(count(below, "presses"), 0);
}

// ---------------------------------------------------------------- what lies above

// a page change takes the list away while the button is down: the row loses the mouse, and the
// list stays where it is
void PressThroughTest::hiddenUnderTheMouse()
{
    const QPoint p = onButton(5);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, p);
    QVERIFY(pressed(button(5)));
    const double before = contentY(m_list);
    m_list->parentItem()->setVisible(false);
    QVERIFY(!tracking(m_scroller));
    for (int i = 1; i <= 8; ++i)
        QTest::mouseMove(m_view.get(), p - QPoint(0, 12 * i));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, p - QPoint(0, 96));
    m_list->parentItem()->setVisible(true);
    QCOMPARE(contentY(m_list), before);
    QCOMPARE(count(button(5), "clicks"), 0);
}

void PressThroughTest::popupGetsPressesAtOnce_data()
{
    QTest::addColumn<bool>("modal");
    QTest::newRow("non-modal") << false;
    QTest::newRow("modal") << true;
}

void PressThroughTest::popupGetsPressesAtOnce()
{
    QFETCH(bool, modal);
    QObject *popup = m_root->property("popup").value<QObject *>();
    QObject *b = m_root->property("popupButton").value<QObject *>();
    popup->setProperty("modal", modal);
    QMetaObject::invokeMethod(popup, "open");
    QTRY_VERIFY(popup->property("opened").toBool());
    const QPoint start(200, 200); // on the popup's button
    touchPress(start);
    QVERIFY(pressed(b)); // nothing held
    QVERIFY(!tracking(m_scroller));
    const QPoint end = touchDrag(start, QPoint(0, -8), 8);
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    QCOMPARE(count(b, "cancels"), 0);
    touchRelease(end);
    QCOMPARE(contentY(m_list), 0.0);

    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, start);
    QVERIFY(pressed(b));
    QTest::mouseMove(m_view.get(), start + QPoint(0, -40));
    QVERIFY(!tracking(m_scroller));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, start + QPoint(0, -40));
    QCOMPARE(contentY(m_list), 0.0);
    QCOMPARE(count(b, "cancels"), 0);
}

// a page pushed over another, both with a scroller in the same window
void PressThroughTest::onlyTheHitScrollerTakesTheTouch()
{
    auto *upper = m_root->property("upper").value<QQuickItem *>();
    upper->setVisible(true);
    PlatformScroller *upperScroller = addScroller(upper);
    QTRY_VERIFY(rowItem(upper, 2, "button"));
    QQuickItem *upperButton = rowItem(upper, 2, "button");
    QQuickItem *lowerButton = button(2);
    // x 250 in the window: on both lists' row 2 buttons, the upper one on top
    const QPoint p(250, 150);
    touchPress(p);
    QVERIFY(tracking(upperScroller));
    QVERIFY(!tracking(m_scroller));
    touchRelease(p);
    QCOMPARE(pressLog(upperButton), (QVariantList { true, false }));
    QCOMPARE(count(upperButton, "clicks"), 1);
    QVERIFY(pressLog(lowerButton).isEmpty());
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5)); // no second replay
    QCOMPARE(pressLog(upperButton).size(), 2);

    touchPress(p);
    QTRY_VERIFY(pressed(upperButton));
    const QPoint end = touchDrag(p, QPoint(0, -12), 10);
    QVERIFY(dragging(upperScroller));
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(count(upperButton, "cancels"), 1);
    touchRelease(end);
    QVERIFY(contentY(upper) > 0.0);
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(pressLog(lowerButton).isEmpty());
    QCOMPARE(pressLog(upperButton).size(), 4);
}

// ---------------------------------------------------------------- edge strip

void PressThroughTest::edgeDragInsideWins()
{
    m_scroller->setEdgeGesture(true, 40);
    QSignalSpy started(m_scroller, &PlatformScroller::edgeDragStarted);
    QQuickItem *b = button(2);
    const QPoint start(30, 150); // on the button, in the strip
    touchPress(start);
    QTRY_VERIFY(pressed(b));
    const QPoint end = touchDrag(start, QPoint(8, 0), 5);
    QCOMPARE(started.size(), 1);
    QVERIFY(m_scroller->edgeDragging());
    QVERIFY(!pressed(b));
    QCOMPARE(count(b, "cancels"), 1);
    touchRelease(end);
    QCOMPARE(count(b, "clicks"), 0);
    QVERIFY(!m_scroller->edgeDragging());
}

void PressThroughTest::edgeDragOutsideWins()
{
    m_list->setX(100);
    m_list->setWidth(500);
    m_scroller->setEdgeGesture(true, 20, m_root);
    QSignalSpy started(m_scroller, &PlatformScroller::edgeDragStarted);
    QObject *below = m_root->property("below").value<QObject *>();
    const QPoint start(5, 150); // left of the list: the strip only
    touchPress(start);
    QCOMPARE(count(below, "presses"), 0);
    const QPoint end = touchDrag(start, QPoint(8, 0), 5);
    QCOMPARE(started.size(), 1);
    touchRelease(end);
    QVERIFY(!m_scroller->edgeDragging());
}

// the page ignores pointers (popped, or a back swipe runs): neither the rows nor what lies
// below the list get a press, as under Flutter's IgnorePointer over the page
void PressThroughTest::contentIgnoredSwallowsPresses()
{
    QObject *below = m_root->property("below").value<QObject *>();
    QQuickItem *b = button(2);
    m_scroller->setContentIgnored(true);
    touchPress(onButton(2));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(onButton(2));
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(below, "presses"), 0);
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);

    m_scroller->setContentIgnored(false);
    touchPress(onButton(2));
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 1);
}

// tapEnabled without pressThrough: tapped(), the rows get nothing
void PressThroughTest::oldModeUnchanged()
{
    m_scroller->setPressThrough(false);
    m_scroller->setProperty("tapEnabled", true);
    QSignalSpy tapped(m_scroller, &PlatformScroller::tapped);
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(onButton(2));
    QCOMPARE(tapped.size(), 1);
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QCOMPARE(tapped.size(), 2);
    QVERIFY(pressLog(b).isEmpty());
}

// ---------------------------------------------------------------- pressAtOnce

// a drag handle in a row (Flutter's ReorderableDragStartListener): the press is not held,
// and the handle that keeps its grab gets the drag; the list does not scroll
void PressThroughTest::pressAtOnceGoesThroughAtOnce()
{
    QQuickItem *h = handle(2);
    QVERIFY(h);
    QVERIFY(marked().contains(h));
    const QPoint start = onHandle(2);
    touchPress(start);
    QVERIFY(!held());
    QVERIFY(pressed(h)); // no press timeout
    QCOMPARE(pressLog(h), (QVariantList { true }));
    const QPoint end = touchDrag(start, QPoint(0, -10), 4); // 40 lp, past the slop
    QVERIFY(count(h, "moves") >= 4);
    QVERIFY(pressed(h));
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(count(h, "cancels"), 0);
    QCOMPARE(contentY(m_list), 0.0);
    touchRelease(end);
    QCOMPARE(pressLog(h), (QVariantList { true, false }));
    QCOMPARE(count(h, "releases"), 1);
    QCOMPARE(count(h, "cancels"), 0);
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(!tracking(m_scroller));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5)); // nothing replayed later
    QCOMPARE(pressLog(h).size(), 2);
}

// the same handle without pressAtOnce waits for the press timeout
void PressThroughTest::pressAtOnceOffWaits()
{
    QQuickItem *h = handle(2);
    QVERIFY(h);
    setPressAtOnce(h, false);
    QVERIFY(!marked().contains(h));
    touchPress(onHandle(2));
    QVERIFY(held());
    QVERIFY(!pressed(h));
    QTest::qWait(int(flutter::kPressTimeoutMs / 2));
    QVERIFY(!pressed(h));
    QTRY_VERIFY(pressed(h));
    touchRelease(onHandle(2));
    QCOMPARE(pressLog(h), (QVariantList { true, false }));
}

// an item that does not keep its grab: pressed at once, and the vertical drag still wins
void PressThroughTest::pressAtOnceWithoutKeptGrabIsStolen()
{
    QQuickItem *b = button(2);
    setPressAtOnce(b, true);
    touchPress(onButton(2));
    QVERIFY(!held());
    QVERIFY(pressed(b));
    const QPoint end = touchDrag(onButton(2), QPoint(0, -12), 12);
    QVERIFY(dragging(m_scroller));
    QVERIFY(!pressed(b));
    QCOMPARE(count(b, "cancels"), 1);
    touchRelease(end);
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 1);
    QVERIFY(contentY(m_list) > 0.0);
}

void PressThroughTest::diagonalNudgeOnAButtonDoesNotClick_data()
{
    QTest::addColumn<bool>("sideways");
    QTest::addColumn<QPoint>("step");
    for (const bool sideways : { false, true }) {
        // travels of 21.2, 25.5 and 21.6 lp, each axis within the slop of 18
        for (const QPoint step : { QPoint(5, 5), QPoint(6, -6), QPoint(4, 6) }) {
            QTest::addRow("%s, 3 steps of (%d, %d)", sideways ? "sidewaysDrag" : "unmarked",
                          step.x(), step.y())
                    << sideways << step;
        }
    }
}

// A button pressed at once (pressAtOnce) that the finger slides off diagonally, by more than
// the slop in all but by neither axis alone, and lifts: the tap gave up, so the button is
// canceled and does not click. The same with sidewaysDrag (a swipe row that holds a button):
// the row's sideways member is still in the arena at the lift, and the release goes to the
// drag as for a row without the mark (0043).
void PressThroughTest::diagonalNudgeOnAButtonDoesNotClick()
{
    QFETCH(bool, sideways);
    QFETCH(QPoint, step);
    QQuickItem *b = button(2);
    setPressAtOnce(b, true);
    if (sideways) {
        QObject *attached = qmlAttachedPropertiesObject<PlatformScroller>(b);
        QVERIFY(attached);
        attached->setProperty("sidewaysDrag", true);
    }
    touchPress(onButton(2));
    QVERIFY(pressed(b));
    const QPoint end = touchDrag(onButton(2), step, 3);
    QTest::qWait(8);
    touchRelease(end);
    qInfo("clicks %d, cancels %d", count(b, "clicks"), count(b, "cancels"));
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 1);
    QVERIFY(!tracking(m_scroller));
}

// A marked slider and a fast horizontal swipe whose first move passes the touch slop and
// the slider's own drag threshold at once. The slider keeps its grab only from the move it
// handles (QQuickSlider::touchEvent), so that move must reach it before the scroller
// decides: the slider follows the finger and the list does not scroll.
void PressThroughTest::pressAtOnceSliderFollowsFastSwipe()
{
    QQuickItem *slider = rowItem(m_list, 2, "slider");
    QVERIFY(slider);
    setPressAtOnce(slider, true);
    const QPoint start(345, 150);
    touchPress(start);
    QVERIFY(!held());
    QVERIFY(pressed(slider));
    QPoint p = start;
    double value = slider->property("value").toDouble();
    QCOMPARE(value, 0.0);
    for (int i = 0; i < 6; ++i) {
        p = touchDrag(p, QPoint(35, 0), 1);
        const double now = slider->property("value").toDouble();
        QVERIFY2(now > value, qPrintable(QString("move %1: %2").arg(i).arg(now)));
        value = now;
    }
    QVERIFY(value > 0.8);
    QCOMPARE(count(slider, "moves"), 6);
    QCOMPARE(pressLog(slider), (QVariantList { true }));
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    touchRelease(p);
    QCOMPARE(pressLog(slider), (QVariantList { true, false }));
    QCOMPARE(slider->property("value").toDouble(), value);
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(!tracking(m_scroller));
}

// The same marked slider and a vertical swipe: the vertical travel passes the slop while
// the slider's threshold is not passed, so the list wins at once and the slider loses its
// press without a value change.
void PressThroughTest::pressAtOnceSliderLosesVerticalSwipe()
{
    QQuickItem *slider = rowItem(m_list, 2, "slider");
    QVERIFY(slider);
    setPressAtOnce(slider, true);
    const QPoint start(450, 150);
    touchPress(start);
    QVERIFY(pressed(slider));
    QPoint p = touchDrag(start, QPoint(0, -12), 1); // within the slop
    QVERIFY(!dragging(m_scroller));
    QVERIFY(pressed(slider));
    p = touchDrag(p, QPoint(0, -12), 1); // 24 lp vertically: past the slop
    QVERIFY(dragging(m_scroller));
    QVERIFY(!pressed(slider));
    p = touchDrag(p, QPoint(0, -12), 4);
    touchRelease(p);
    QCOMPARE(pressLog(slider), (QVariantList { true, false }));
    QCOMPARE(slider->property("value").toDouble(), 0.0);
    QCOMPARE(count(slider, "moves"), 0);
    QVERIFY(contentY(m_list) > 0.0);
}

// A row control that does not keep its grab, pressed after the press timeout, and a
// horizontal swipe: the move on which the tap gives up still reaches the button; the
// vertical drag, the last member left, takes the touch on the next move.
void PressThroughTest::horizontalSwipeStealsOneMoveLater()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QTRY_VERIFY(pressed(b));
    QPoint p = touchDrag(onButton(2), QPoint(30, 0), 1); // past the slop, horizontally
    QVERIFY(!dragging(m_scroller));
    QVERIFY(pressed(b));
    QCOMPARE(count(b, "cancels"), 0);
    p = touchDrag(p, QPoint(30, 0), 1);
    QVERIFY(dragging(m_scroller));
    QVERIFY(!pressed(b));
    QCOMPARE(count(b, "cancels"), 1);
    p = touchDrag(p, QPoint(30, 0), 2);
    touchRelease(p);
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 1);
    QCOMPARE(contentY(m_list), 0.0);
}

// The finger lifts right after the move on which the tap gave up: the decision falls at the
// release, before Qt Quick delivers it. The button does not keep its grab, so the drag
// still takes the touch: canceled, no click, as when the drag won on the move itself.
void PressThroughTest::horizontalSwipeReleasedBeforeDecision()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QTRY_VERIFY(pressed(b));
    const QPoint p = touchDrag(onButton(2), QPoint(30, 0), 1);
    QVERIFY(pressed(b));
    touchRelease(p);
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 1);
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(!tracking(m_scroller));
}

// The documented deviation (docs/flutter-reference.md 7.1): an unmarked slider's press is
// held, and a fast horizontal swipe within the hold lets the vertical drag win once the tap
// gives up. In Flutter the slider's own horizontal drag recognizer would win at its slop.
void PressThroughTest::unmarkedSliderLosesFastSwipe()
{
    QQuickItem *slider = rowItem(m_list, 2, "slider");
    QVERIFY(slider);
    const QPoint start(345, 150);
    touchPress(start);
    QVERIFY(held());
    const QPoint end = touchDrag(start, QPoint(35, 0), 6);
    QVERIFY(dragging(m_scroller));
    QVERIFY(!held());
    QVERIFY(!pressed(slider));
    touchRelease(end);
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5)); // nothing replayed later
    QVERIFY(pressLog(slider).isEmpty());
    QCOMPARE(slider->property("value").toDouble(), 0.0);
    QCOMPARE(count(slider, "moves"), 0);
    QCOMPARE(contentY(m_list), 0.0);
}

QQuickItem *PressThroughTest::addStrip(const QByteArray &more, QQuickItem *parent)
{
    auto *component = new QQmlComponent(m_view->engine(), m_root);
    component->setData(R"(
import QtQuick
import QtQuick.Controls.Basic
ListView {
    id: strip
    property int clicks: 0
    property int cancels: 0
    property int presses: 0
    z: 1
    y: 120; width: 600; height: 60
    orientation: ListView.Horizontal
    model: 20
    delegate: Button {
        width: 100; height: 60
        onPressed: strip.presses++
        onClicked: strip.clicks++
        onCanceled: strip.cancels++
    }
    )" + more + "}", QUrl("strip.qml"));
    if (!parent)
        parent = m_list->property("contentItem").value<QQuickItem *>();
    auto *strip = qobject_cast<QQuickItem *>(component->createWithInitialProperties(
            { { "parent", QVariant::fromValue(parent) } }));
    if (!strip) {
        qWarning("%s", qPrintable(component->errorString()));
        return nullptr;
    }
    strip->setParent(m_root);
    return strip;
}

namespace {

double contentX(QQuickItem *list) { return list->property("contentX").toDouble(); }

} // namespace

// Flutter's horizontal recognizer of the list is in the arena, too, and wins at its slop.
// Steps of 10 at once are how a quick finger arrives at 60 events a second.
void PressThroughTest::sidewaysList_data()
{
    QTest::addColumn<bool>("mouse");
    QTest::addColumn<bool>("atOnce");
    QTest::addColumn<int>("rest");
    QTest::addColumn<QPoint>("step");
    QTest::addColumn<int>("steps");
    for (bool mouse : { false, true }) {
        for (bool atOnce : { false, true }) {
            const char *how = mouse ? "mouse" : "touch";
            const char *mark = atOnce ? ", marked" : "";
            QTest::addRow("%s%s, steps of 4", how, mark)
                    << mouse << atOnce << 0 << QPoint(-4, 0) << 50;
            QTest::addRow("%s%s, steps of 10", how, mark)
                    << mouse << atOnce << 0 << QPoint(-10, 0) << 20;
            QTest::addRow("%s%s, steps of 40", how, mark)
                    << mouse << atOnce << 0 << QPoint(-40, 0) << 5;
            QTest::addRow("%s%s, after a rest", how, mark)
                    << mouse << atOnce << 200 << QPoint(-10, 0) << 20;
            QTest::addRow("%s%s, 45 degrees", how, mark)
                    << mouse << atOnce << 0 << QPoint(-10, -10) << 20;
            // past the slop as a distance while neither axis is
            QTest::addRow("%s%s, 45 degrees in small steps", how, mark)
                    << mouse << atOnce << 0 << QPoint(-5, -5) << 40;
        }
    }
}

void PressThroughTest::sidewaysList()
{
    QFETCH(bool, mouse);
    QFETCH(bool, atOnce);
    QFETCH(int, rest);
    QFETCH(QPoint, step);
    QFETCH(int, steps);
    QQuickItem *strip = addStrip();
    QVERIFY(strip);
    if (atOnce)
        setPressAtOnce(strip, true);
    const QPoint start(350, 150);
    QPoint p = start;
    if (mouse)
        QTest::mousePress(m_view.get(), Qt::LeftButton, {}, p);
    else
        touchPress(p);
    QTest::qWait(rest);
    if (mouse) {
        for (int i = 0; i < steps; ++i) {
            QTest::qWait(8);
            p += step;
            QTest::mouseMove(m_view.get(), p);
        }
    } else {
        p = touchDrag(p, step, steps);
    }
    QVERIFY(!dragging(m_scroller));
    QVERIFY2(contentX(strip) > 100, qPrintable(QString::number(contentX(strip))));
    QCOMPARE(contentY(m_list), 0.0);
    if (mouse)
        QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, p);
    else
        touchRelease(p);
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(count(strip, "clicks"), 0);
    // the page takes the next finger as always
    touchPress(onButton(5));
    p = touchDrag(onButton(5), QPoint(0, -10), 10);
    QVERIFY(dragging(m_scroller));
    touchRelease(p);
}

// The same list on exact positions (iOS, TouchPrecision), the press held: on the move that
// passes the slop sideways the scroller sends the held press, then that move goes to the list
// at its own exact position, not at the press's (a replayed press is no new touch, 0042).
// The list follows as far as on whole points.
void PressThroughTest::sidewaysListExactHeldPress()
{
    QQuickItem *strip = addStrip();
    QVERIFY(strip);
    const auto swipe = [&](bool exact) {
        QQmlProperty::write(strip, "contentX", 0);
        ulong ms = exact ? 1'500'000'000 : 0;
        // as Qt's iOS plugin delivers it, at whole points, with the exact one recorded
        const auto touch = [&](QPointF at, QEventPoint::State state) {
            ms += 8;
            TouchPrecision::instance()->record(ms, at, double(ms));
            QWindowSystemInterface::TouchPoint point;
            point.id = 0;
            point.state = state;
            point.area = QRectF(m_view->mapToGlobal(QPointF(at.toPoint())), QSizeF(0, 0));
            QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                    m_view.get(), ms, m_touch, { point });
        };
        QPointF p(350.3, 150.4);
        if (exact)
            touch(p, QEventPoint::State::Pressed);
        else
            touchPress(p.toPoint());
        for (int i = 0; i < 8; ++i) {
            QTest::qWait(8);
            p += QPointF(-10, 0);
            if (exact)
                touch(p, QEventPoint::State::Updated);
            else
                touchMove(p.toPoint());
        }
        const double x = contentX(strip);
        QTest::qWait(8);
        if (exact)
            touch(p, QEventPoint::State::Released);
        else
            touchRelease(p.toPoint());
        // -1: the touch did not end
        return QTest::qWaitFor([&] { return !tracking(m_scroller); }) ? x : -1.0;
    };
    const double whole = swipe(false);
    QTest::qWait(1500); // the list's fling ends
    const double exact = swipe(true);
    qInfo("sideways list, press held: contentX %.2f on whole points, %.2f exact", whole, exact);
    QVERIFY(whole > 30);
    QVERIFY2(std::abs(exact - whole) < 1.0, qPrintable(QString::number(exact)));
    QCOMPARE(contentY(m_list), 0.0);
}

void PressThroughTest::sidewaysListBackAndForth()
{
    QQuickItem *strip = addStrip();
    QVERIFY(strip);
    strip->setProperty("contentX", 600);
    for (int way : { 10, -10 }) {
        const double before = contentX(strip);
        const QPoint start(way > 0 ? 60 : 500, 150);
        touchPress(start);
        const QPoint end = touchDrag(start, QPoint(way, 0), 30);
        const double moved = contentX(strip) - before;
        QVERIFY2(way > 0 ? moved < -200 : moved > 200, qPrintable(QString::number(moved)));
        touchRelease(end);
        QTRY_VERIFY(!strip->property("moving").toBool());
    }
}

void PressThroughTest::sidewaysListVerticalSwipe_data()
{
    QTest::addColumn<QPoint>("step");
    QTest::addColumn<int>("rest");
    QTest::newRow("at once") << QPoint(0, -10) << 0;
    QTest::newRow("after a rest") << QPoint(0, -10) << 200;
    QTest::newRow("steeper than 45 degrees") << QPoint(-6, -10) << 0;
}

void PressThroughTest::sidewaysListVerticalSwipe()
{
    QFETCH(QPoint, step);
    QFETCH(int, rest);
    QQuickItem *strip = addStrip();
    QVERIFY(strip);
    const QPoint start(350, 150);
    touchPress(start);
    QTest::qWait(rest);
    QCOMPARE(count(strip, "presses"), rest ? 1 : 0); // held back as over any row
    const QPoint end = touchDrag(start, step, 10);
    QVERIFY(dragging(m_scroller));
    QVERIFY(contentY(m_list) > 50);
    QCOMPARE(contentX(strip), 0.0);
    touchRelease(end);
    QCOMPARE(count(strip, "presses"), rest ? 1 : 0);
    QCOMPARE(count(strip, "clicks"), 0);
}

// the finger is the list's all the same, as in Flutter
void PressThroughTest::sidewaysListAtItsEnd()
{
    QQuickItem *strip = addStrip("boundsBehavior: Flickable.StopAtBounds");
    QVERIFY(strip);
    const QPoint start(150, 150);
    touchPress(start);
    QPoint p = touchDrag(start, QPoint(10, 0), 10);
    p = touchDrag(p, QPoint(0, -10), 10);
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    QCOMPARE(contentX(strip), 0.0);
    touchRelease(p);
}

void PressThroughTest::sidewaysListTapped()
{
    QQuickItem *strip = addStrip();
    QVERIFY(strip);
    touchPress(QPoint(350, 150));
    QVERIFY(held());
    touchMove(QPoint(355, 152));
    touchRelease(QPoint(355, 152));
    QCOMPARE(count(strip, "clicks"), 1);
    QCOMPARE(count(strip, "cancels"), 0);
}

// Such a list takes no finger in Flutter either: everything as over a row.
void PressThroughTest::sidewaysListThatCannot_data()
{
    QTest::addColumn<QByteArray>("more");
    QTest::newRow("not interactive") << QByteArray("interactive: false");
    QTest::newRow("all of it fits") << QByteArray("Component.onCompleted: model = 3");
    QTest::newRow("only vertically")
            << QByteArray("Component.onCompleted: "
                          "flickableDirection = Flickable.VerticalFlick");
    QTest::newRow("disabled") << QByteArray("enabled: false");
    QTest::newRow("invisible") << QByteArray("visible: false");
}

void PressThroughTest::sidewaysListThatCannot()
{
    QFETCH(QByteArray, more);
    QQuickItem *strip = addStrip(more);
    QVERIFY(strip);
    const QPoint start(150, 150);
    touchPress(start);
    const QPoint end = touchDrag(start, QPoint(10, 0), 10);
    QVERIFY(dragging(m_scroller));
    QCOMPARE(contentX(strip), 0.0);
    touchRelease(end);
}

// a bar of tabs that only a finger drags: the mouse drags neither it nor the page
void PressThroughTest::sidewaysListNotForTheMouse()
{
    QQuickItem *strip = addStrip("boundsBehavior: Flickable.StopAtBounds\n"
                                 "Component.onCompleted: acceptedButtons = Qt.NoButton");
    QVERIFY(strip);
    QPoint p(350, 150);
    touchPress(p);
    touchRelease(touchDrag(p, QPoint(-10, 0), 20));
    QTRY_VERIFY(!strip->property("moving").toBool());
    const double before = contentX(strip);
    QVERIFY(before > 100);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, p);
    for (int i = 0; i < 4; ++i) {
        p -= QPoint(10, 0);
        QTest::mouseMove(m_view.get(), p);
    }
    QVERIFY(!dragging(m_scroller));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, p);
    QCOMPARE(contentX(strip), before);
}

void PressThroughTest::sidewaysListElsewhere()
{
    QVERIFY(addStrip());
    touchPress(onButton(5));
    const QPoint end = touchDrag(onButton(5), QPoint(10, 0), 10);
    QVERIFY(dragging(m_scroller));
    touchRelease(end);
}

void PressThroughTest::sidewaysListInAnother()
{
    QQuickItem *outer = addStrip();
    QVERIFY(outer);
    QQuickItem *inner = addStrip({}, outer->property("contentItem").value<QQuickItem *>());
    QVERIFY(inner);
    inner->setPosition({ 100, 0 });
    inner->setWidth(300);
    const QPoint start(300, 150);
    touchPress(start);
    QPoint end = touchDrag(start, QPoint(-10, 0), 20);
    QVERIFY(contentX(inner) > 100);
    QCOMPARE(contentX(outer), 0.0);
    touchRelease(end);
    touchPress(QPoint(550, 150)); // beside the inner one
    end = touchDrag(QPoint(550, 150), QPoint(-10, 0), 20);
    QVERIFY(contentX(outer) > 100);
    touchRelease(end);
}

// a press during a fling reaches nothing, so the page has the finger
void PressThroughTest::sidewaysListDuringAFling()
{
    QQuickItem *strip = addStrip();
    QVERIFY(strip);
    strip->setY(600);
    strip->setHeight(1200);
    touchPress(onButton(8));
    touchRelease(touchDrag(onButton(8), QPoint(0, -30), 8));
    QVERIFY(flinging(m_scroller));
    QTRY_VERIFY(contentY(m_list) > 400);
    QVERIFY(flinging(m_scroller));
    const QPoint start(350, 400);
    touchPress(start);
    const QPoint end = touchDrag(start, QPoint(-10, 0), 20);
    QVERIFY(dragging(m_scroller));
    QCOMPARE(contentX(strip), 0.0);
    touchRelease(end);
}

// the strip lies over the page: its recognizer was in the arena first
void PressThroughTest::sidewaysListInTheEdgeStrip()
{
    QQuickItem *strip = addStrip();
    QVERIFY(strip);
    strip->setProperty("contentX", 600);
    m_scroller->setEdgeGesture(true, 40);
    QSignalSpy started(m_scroller, &PlatformScroller::edgeDragStarted);
    touchPress(QPoint(20, 150));
    QPoint end = touchDrag(QPoint(20, 150), QPoint(10, 0), 10);
    QCOMPARE(started.size(), 1);
    QCOMPARE(contentX(strip), 600.0);
    touchRelease(end);
    touchPress(QPoint(60, 150)); // beside it
    end = touchDrag(QPoint(60, 150), QPoint(10, 0), 20);
    QCOMPARE(started.size(), 1);
    QVERIFY(contentX(strip) < 500);
    touchRelease(end);
}

// the search at a press, over the scene's rows and over 2000 more items
void PressThroughTest::benchmarkSidewaysList()
{
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\n"
                      "Item { Repeater { model: 2000; Item { width: 10; height: 10 } } }",
                      QUrl("many.qml"));
    std::unique_ptr<QObject> many(component.createWithInitialProperties(
            { { "parent", m_list->property("contentItem") } }));
    QVERIFY(many);
    bool found = false;
    QBENCHMARK {
        found |= PlatformScroller::hasSidewaysList(m_list, QPointF(350, 150), false);
    }
    QVERIFY(!found);
}

void PressThroughTest::pressBesideHandleGoesToTheDrag()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QVERIFY(held());
    QVERIFY(!pressed(b));
    QTRY_VERIFY(pressed(b));
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 1);
    // the blank strip right next to the handle
    touchPress(onButton(2, 582));
    QVERIFY(!held());
    QVERIFY(dragging(m_scroller));
    touchRelease(onButton(2, 582));
    QVERIFY(pressLog(handle(2)).isEmpty());
}

QQuickItem *PressThroughTest::addOverlayHandle(QPoint center)
{
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\n"
                      "import QtQuick.Controls.Basic\n"
                      "Item {\n"
                      "    property Item host\n"
                      "    property int activations: 0\n"
                      "    parent: host ? host.Overlay.overlay : null\n"
                      "    width: 48; height: 48\n"
                      "    DragHandler {\n"
                      "        target: null\n"
                      "        dragThreshold: 36\n"
                      "        onActiveChanged: if (active) parent.activations++\n"
                      "    }\n"
                      "}\n",
                      QUrl("overlayhandle.qml"));
    auto *item = qobject_cast<QQuickItem *>(component.create());
    if (!item) {
        qWarning() << component.errorString();
        return nullptr;
    }
    item->setParent(m_root); // deleted with the scene
    item->setProperty("host", QVariant::fromValue(m_root));
    item->setPosition(QPointF(center) - QPointF(24, 24));
    return item->parentItem() ? item : nullptr;
}

// A handler outside the scroller's target (a selection handle in the window's overlay) that
// watches the finger with a passive grab is in the arena: the scroller does not pull as the
// last member left while it may still take the drag, so a sideways drag reaches the
// handler's own threshold. As in Flutter, where the handle's pan is in the same arena.
void PressThroughTest::overlayHandleTakesItsDrag_data()
{
    QTest::addColumn<int>("x");
    QTest::addColumn<bool>("pressThrough");
    QTest::newRow("over a button") << 100 << true;
    QTest::newRow("over a blank") << 330 << true;
    QTest::newRow("over a button, without pressThrough") << 100 << false;
}

void PressThroughTest::overlayHandleTakesItsDrag()
{
    QFETCH(int, x);
    QFETCH(bool, pressThrough);
    m_scroller->setPressThrough(pressThrough);
    const QPoint start = onButton(2, x);
    QQuickItem *handle = addOverlayHandle(start);
    QVERIFY(handle);
    touchPress(start);
    QVERIFY(!dragging(m_scroller));
    const QPoint end = touchDrag(start, QPoint(4, 0), 12); // 48 sideways, beyond 36
    QCOMPARE(count(handle, "activations"), 1);
    QVERIFY(!dragging(m_scroller));
    touchRelease(end);
    QCOMPARE(contentY(m_list), 0.0);
    QCOMPARE(count(button(2), "clicks"), 0);
}

// The scroller's own slop is not changed: a vertical swipe passes its 18 before the handler's
// 36, and the list scrolls
void PressThroughTest::overlayHandleLosesVerticalSwipe()
{
    const QPoint start = onButton(2);
    QQuickItem *handle = addOverlayHandle(start);
    QVERIFY(handle);
    touchPress(start);
    const QPoint end = touchDrag(start, QPoint(0, -4), 12);
    QVERIFY(dragging(m_scroller));
    QCOMPARE(count(handle, "activations"), 0);
    touchRelease(end);
    QVERIFY(contentY(m_list) > 0);
}

QObject *PressThroughTest::addSheetHandler(bool bothAxes)
{
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\n"
                      "DragHandler {\n"
                      "    property int activations: 0\n"
                      "    target: null\n"
                      "    xAxis.enabled: false\n"
                      "    dragThreshold: 18\n"
                      "    onActiveChanged: if (active) activations++\n"
                      "}\n",
                      QUrl("sheethandler.qml"));
    QObject *handler = component.create();
    if (!handler) {
        qWarning() << component.errorString();
        return nullptr;
    }
    handler->setParent(m_root);
    if (bothAxes)
        QQmlProperty::write(handler, QStringLiteral("xAxis.enabled"), true);
    return handler->setProperty("parent", QVariant::fromValue(m_root)) ? handler : nullptr;
}

QStringList PressThroughTest::traceDrag(QPoint start, const QList<QPoint> &steps, QPoint *end,
                                        const QElapsedTimer &since, QList<qint64> *times)
{
    QStringList trace;
    trace.append(QStringLiteral("%1:%2")
                         .arg(dragging(m_scroller) ? "d" : "-")
                         .arg(contentY(m_list), 0, 'f', 3));
    times->append(since.elapsed());
    QPoint p = start;
    for (const QPoint step : steps) {
        QTest::qWait(8);
        p += step;
        touchMove(p);
        trace.append(QStringLiteral("%1:%2")
                             .arg(dragging(m_scroller) ? "d" : "-")
                             .arg(contentY(m_list), 0, 'f', 3));
        times->append(since.elapsed());
    }
    *end = p;
    return trace;
}

// A DragHandler on an ancestor of the list, as a bottom sheet's (qt-quick-material3) or a
// page's that scrolls itself, does not change how the list scrolls. Qt delivers a press to
// its targets from the top and stops when one accepts it; the scroller accepts it (held, or
// taken at the touch down) before the ancestor's handler, which so has no passive grab and
// is no contender (hasDragContender). It counts as before, as a rival of the press around
// the list (pressIsContested). The drag starts on the same move with the same offsets as
// without the patch that added the contender, and the sheet's handler never activates. In
// Flutter, too, the inner scrollable's vertical drag wins a tie with the sheet's, as it is
// deeper in the arena. `start` is the move of the drag's start, 0 for the touch down.
void PressThroughTest::sheetHandler_data()
{
    QTest::addColumn<int>("sheet"); // 0: the plain list, for comparison; 2: both axes
    QTest::addColumn<int>("x");
    QTest::addColumn<bool>("pressThrough");
    QTest::addColumn<bool>("sideways"); // 24 sideways first, then up
    QTest::addColumn<int>("start");
    for (const int sheet : { 1, 2, 0 }) {
        const char *s = sheet == 1 ? "sheet" : sheet == 2 ? "both axes" : "plain";
        // the plain list's blank press is alone in the arena; the sheet is a rival there
        const int blank = sheet ? 5 : 0;
        QTest::addRow("%s, vertical, button", s) << sheet << 100 << true << false << 5;
        QTest::addRow("%s, vertical, blank", s) << sheet << 330 << true << false << blank;
        QTest::addRow("%s, vertical, button, old mode", s) << sheet << 100 << false << false << 0;
        QTest::addRow("%s, vertical, blank, old mode", s) << sheet << 330 << false << false << 0;
        QTest::addRow("%s, sideways first, button", s) << sheet << 100 << true << true << 5;
        QTest::addRow("%s, sideways first, blank", s) << sheet << 330 << true << true << blank;
    }
}

void PressThroughTest::sheetHandler()
{
    QFETCH(int, sheet);
    QFETCH(int, x);
    QFETCH(bool, pressThrough);
    QFETCH(bool, sideways);
    QFETCH(int, start);
    m_scroller->setPressThrough(pressThrough);
    QObject *handler = sheet ? addSheetHandler(sheet == 2) : nullptr;
    QVERIFY(handler || !sheet);
    QList<QPoint> steps;
    if (sideways)
        steps.append(QList<QPoint>(6, QPoint(4, 0)));
    steps.append(QList<QPoint>(12, QPoint(0, -4)));
    const QPoint from = onButton(5, x);
    QElapsedTimer since;
    touchPress(from);
    since.start();
    QPoint end;
    QList<qint64> times;
    const QStringList trace = traceDrag(from, steps, &end, since, &times);
    touchRelease(end);
    const qsizetype first = trace.indexOf(QRegularExpression(QStringLiteral("d:.*")));
    // A press the scroller holds goes to the content when the press timeout ends; on a busy
    // machine the moves up to the expected start may take longer than that, and then the
    // content has the press (and drops out, or keeps it) before the drag would start: the
    // start move depends on the machine's load, not on the scroller
    if (pressThrough && start > 0 && times.value(start) >= qint64(flutter::kPressTimeoutMs)) {
        QSKIP(qPrintable(QStringLiteral("the moves up to the expected start took %1 ms, past the "
                                        "press timeout of %2 ms: %3")
                                 .arg(times.value(start))
                                 .arg(flutter::kPressTimeoutMs)
                                 .arg(trace.join(u' '))));
    }
    QVERIFY2(first == start, qPrintable(trace.join(u' ')));
    // DragStartBehavior.start: nothing of the travel before the start moves the list
    QCOMPARE(trace.at(first), QStringLiteral("d:0.000"));
    if (handler)
        QCOMPARE(count(handler, "activations"), 0);
    QVERIFY(contentY(m_list) > 0);
}

QQuickItem *PressThroughTest::addTextPage(const QByteArray &type)
{
    QQmlComponent component(m_view->engine());
    component.setData(
            "import QtQuick\n"
            "import QtQuick.Controls.Basic\n"
            "Flickable {\n"
            "    width: 600; height: 600; z: 10\n"
            "    contentHeight: 2000; contentY: 100\n"
            "    Rectangle { width: 600; height: 2000; color: 'white' }\n"
            "    " + type
                    + " {\n"
                      "        objectName: 'field'\n"
                      "        x: 20; y: 300; width: 400; height: 50\n"
                      "        text: 'some words in a field'\n"
                      "        TapHandler { objectName: 'long'; longPressThreshold: 0.5 }\n"
                      "    }\n"
                      "}\n",
            QUrl("textpage.qml"));
    auto *page = qobject_cast<QQuickItem *>(component.create());
    if (!page) {
        qWarning() << component.errorString();
        return nullptr;
    }
    page->setParent(m_root);
    page->setParentItem(m_root);
    addScroller(page);
    return page;
}

// A press on a text input goes to it at once, as a press on an item marked pressAtOnce does: a
// long press there (the loupe, a word's selection) comes at its threshold from the touch, as
// over the system's text, whose gesture recognizers see the touch at once. Held back for the
// press timeout, the replayed press would start the handler's timer 100 ms late.
void PressThroughTest::textFieldLongPressOnTime_data()
{
    QTest::addColumn<QByteArray>("type");
    QTest::newRow("TextField") << QByteArray("TextField");
    QTest::newRow("TextArea") << QByteArray("TextArea");
}

void PressThroughTest::textFieldLongPressOnTime()
{
    QFETCH(QByteArray, type);
    QQuickItem *page = addTextPage(type);
    QVERIFY(page);
    QQuickItem *field = page->findChild<QQuickItem *>("field");
    QObject *handler = page->findChild<QObject *>("long");
    QVERIFY(field && handler);
    const int index = handler->metaObject()->indexOfSignal("longPressed()");
    QVERIFY(index >= 0);
    QSignalSpy longPressed(handler, handler->metaObject()->method(index));
    const QPoint at = field->mapToScene({ 60, 25 }).toPoint();
    QElapsedTimer since;
    since.start();
    touchPress(at);
    qint64 pressedAt = -1;
    while (longPressed.isEmpty() && since.elapsed() < 1500) {
        if (pressedAt < 0 && handler->property("pressed").toBool())
            pressedAt = since.elapsed();
        QTest::qWait(1);
    }
    const qint64 longPressedAt = longPressed.isEmpty() ? -1 : since.elapsed();
    touchRelease(at);
    // the handler has the press within one frame of a 60 Hz display, not after the press
    // timeout; held back, it had it after about 100 ms
    QVERIFY2(pressedAt >= 0 && pressedAt <= 17,
             qPrintable(QStringLiteral("pressed after %1 ms").arg(pressedAt)));
    // and so the long press at its threshold from the touch. TapHandler's timer is Qt's coarse
    // one, which may fire 5 % early or late (QBasicTimer, qquicktaphandler.cpp,
    // QQuickTapHandler::setPressed): up to 525 ms, and a frame. Held back, it came after 570 to
    // 620 ms.
    QVERIFY2(longPressedAt > 0 && longPressedAt <= 525 + 17,
             qPrintable(QStringLiteral("long press after %1 ms").arg(longPressedAt)));
}

// Delivered at once, the field does not keep the finger: a vertical drag that starts on it
// scrolls the page, as from an item marked pressAtOnce (pressAtOnceWithoutKeptGrabIsStolen)
void PressThroughTest::textFieldVerticalDragScrolls_data()
{
    textFieldLongPressOnTime_data();
}

void PressThroughTest::textFieldVerticalDragScrolls()
{
    QFETCH(QByteArray, type);
    QQuickItem *page = addTextPage(type);
    QVERIFY(page);
    QQuickItem *field = page->findChild<QQuickItem *>("field");
    QVERIFY(field);
    auto *scroller = page->findChild<PlatformScroller *>();
    QVERIFY(scroller);
    const QPoint at = field->mapToScene({ 60, 25 }).toPoint();
    touchPress(at);
    const QPoint end = touchDrag(at, QPoint(0, -12), 12);
    QVERIFY(dragging(scroller));
    touchRelease(end);
    QVERIFY(page->property("contentY").toDouble() > 100.0);
}

void PressThroughTest::pressAtOnceHiddenOrDisabled_data()
{
    QTest::addColumn<bool>("hidden");
    QTest::newRow("invisible") << true;
    QTest::newRow("disabled") << false;
}

void PressThroughTest::pressAtOnceHiddenOrDisabled()
{
    QFETCH(bool, hidden);
    QQuickItem *h = handle(2);
    if (hidden)
        h->setVisible(false);
    else
        h->setEnabled(false);
    touchPress(onHandle(2));
    QVERIFY(dragging(m_scroller)); // nothing there takes a press: the list has the touch
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(onHandle(2));
    QVERIFY(pressLog(h).isEmpty());
    // shown or enabled again, it goes through at once
    h->setVisible(true);
    h->setEnabled(true);
    touchPress(onHandle(2));
    QVERIFY(!held());
    QVERIFY(pressed(h));
    touchRelease(onHandle(2));
}

void PressThroughTest::pressAtOnceDestroyed()
{
    QQuickItem *row = button(2)->parentItem();
    const int before = markedIn(row);
    QCOMPARE(before, 1); // the row's handle
    auto *cover = new QQuickItem(row); // the whole row
    cover->setSize(row->size());
    setPressAtOnce(cover, true);
    const auto *attached = qobject_cast<PlatformScrollerAttached *>(
            qmlAttachedPropertiesObject<PlatformScroller>(cover, false));
    QVERIFY(attached);
    QVERIFY(isMarked(attached));
    QCOMPARE(markedIn(row), before + 1);
    touchPress(onButton(2));
    QVERIFY(!held());
    QVERIFY(pressed(button(2)));
    touchRelease(onButton(2));
    delete cover;
    QVERIFY(!isMarked(attached)); // no dangling entry
    QCOMPARE(markedIn(row), before);
    touchPress(onButton(2));
    QVERIFY(held());
    touchRelease(onButton(2));
    QCOMPARE(count(button(2), "clicks"), 2);
}

void PressThroughTest::pressAtOnceInRecycledDelegate_data()
{
    QTest::addColumn<bool>("reuse");
    QTest::newRow("destroyed") << false;
    QTest::newRow("reused") << true;
}

// rows that the ListView destroys or puts into its pool while their handles are marked
void PressThroughTest::pressAtOnceInRecycledDelegate()
{
    QFETCH(bool, reuse);
    m_list->setProperty("reuseItems", reuse);
    const QPointer<QQuickItem> h = handle(1);
    QVERIFY(h);
    QVERIFY(marked().contains(h.data()));
    m_list->setProperty("contentY", 3000.0); // row 1 leaves the cache
    QTRY_VERIFY(!handle(1));
    if (!reuse)
        QTRY_VERIFY(h.isNull());
    // every mark belongs to a live item: a destroyed row's handle has left the list
    for (QQuickItem *item : marked())
        QVERIFY(item);
    // a row that came in has its handle marked
    QQuickItem *h51 = handle(51);
    QVERIFY(h51);
    QVERIFY(marked().contains(h51));
    touchPress(onHandle(51));
    QVERIFY(!held());
    QVERIFY(pressed(h51));
    touchRelease(onHandle(51));
    // no rows at all: a press where a handle was goes to the drag like any blank spot
    m_list->setProperty("model", 0);
    m_list->setProperty("contentY", 0.0);
    QTRY_VERIFY(!handle(1) && !handle(51));
    touchPress(onHandle(1));
    QVERIFY(dragging(m_scroller));
    touchRelease(onHandle(1));
    // the other list of the scene has rows with handles too
    const auto inList = [this] {
        int n = 0;
        for (QQuickItem *item : marked())
            n += item && m_list->isAncestorOf(item);
        return n;
    };
    if (!reuse)
        QTRY_COMPARE(inList(), 0);
}

// marked items outside the target: one below the list, one in a popup above it
void PressThroughTest::pressAtOnceOutsideTarget()
{
    auto *below = m_root->property("below").value<QQuickItem *>();
    setPressAtOnce(below, true);
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QVERIFY(held());
    QVERIFY(!pressed(b));
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 1);
    QCOMPARE(count(below, "presses"), 0);

    QObject *popup = m_root->property("popup").value<QObject *>();
    QObject *pb = m_root->property("popupButton").value<QObject *>();
    setPressAtOnce(pb, true);
    QMetaObject::invokeMethod(popup, "open");
    QTRY_VERIFY(popup->property("opened").toBool());
    const QPoint start(200, 200);
    touchPress(start);
    QVERIFY(pressed(pb));
    QVERIFY(!tracking(m_scroller));
    const QPoint end = touchDrag(start, QPoint(0, -8), 8);
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(count(pb, "cancels"), 0);
    touchRelease(end);
    QCOMPARE(contentY(m_list), 0.0);
    QCOMPARE(count(pb, "clicks"), 1);
}

// the mouse reaches the handle at once anyway; without pressThrough the scroller takes all
void PressThroughTest::pressAtOnceMouseAndOldMode()
{
    QQuickItem *h = handle(2);
    const QPoint start = onHandle(2);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, start);
    QVERIFY(pressed(h));
    QTest::mouseMove(m_view.get(), start + QPoint(0, -20));
    QTest::mouseMove(m_view.get(), start + QPoint(0, -40));
    QVERIFY(pressed(h));
    QVERIFY(!dragging(m_scroller));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, start + QPoint(0, -40));
    QCOMPARE(pressLog(h), (QVariantList { true, false }));
    QCOMPARE(count(h, "cancels"), 0);
    QCOMPARE(contentY(m_list), 0.0);

    m_scroller->setPressThrough(false);
    m_scroller->setProperty("tapEnabled", true);
    QSignalSpy tapped(m_scroller, &PlatformScroller::tapped);
    touchPress(start);
    QVERIFY(!pressed(h));
    touchRelease(start);
    QCOMPARE(tapped.size(), 1);
    QCOMPARE(pressLog(h).size(), 2);
    touchPress(start);
    const QPoint end = touchDrag(start, QPoint(0, -12), 6);
    QVERIFY(dragging(m_scroller));
    touchRelease(end);
    QVERIFY(contentY(m_list) > 0.0);
    QCOMPARE(pressLog(h).size(), 2);
}

void PressThroughTest::pressAtOnceOnMarkerItem_data()
{
    QTest::addColumn<QByteArray>("qml");
    // a handle over row 2's slider (x 340 to 580), marked with a plain Item that fills it
    const QByteArray head = "import QtQuick\n"
                            "import NativeExtras.Physics\n"
                            "Item {\n"
                            "    property alias area: area\n"
                            "    property alias marker: marker\n"
                            "    x: 340; y: 5; width: 240; height: 50; z: 1\n"
                            "    MouseArea {\n"
                            "        id: area\n"
                            "        property var pressLog: []\n"
                            "        property int moves: 0\n"
                            "        anchors.fill: parent\n"
                            "        preventStealing: true\n"
                            "        onPressedChanged: pressLog.push(pressed)\n"
                            "        onPositionChanged: moves++\n";
    const QByteArray marker = "Item { id: marker; anchors.fill: parent; "
                              "PlatformScroller.pressAtOnce: true }\n";
    QTest::newRow("child") << head + "        " + marker + "    }\n}\n";
    QTest::newRow("sibling above") << head + "    }\n    " + marker + "}\n";
}

// the marker takes no input itself: the press goes to what Qt Quick delivers it to, here
// the MouseArea below or around it, and it goes there at once
void PressThroughTest::pressAtOnceOnMarkerItem()
{
    QFETCH(QByteArray, qml);
    QQuickItem *row = button(2)->parentItem();
    QQmlComponent component(m_view->engine());
    component.setData(qml, QUrl("marker.qml"));
    std::unique_ptr<QQuickItem> handle(qobject_cast<QQuickItem *>(
            component.createWithInitialProperties({ { "parent", QVariant::fromValue(row) } })));
    QVERIFY2(handle, qPrintable(component.errorString()));
    auto *area = handle->property("area").value<QQuickItem *>();
    auto *marker = handle->property("marker").value<QQuickItem *>();
    QVERIFY(area && marker);
    QCOMPARE(marker->acceptedMouseButtons(), Qt::NoButton);
    QVERIFY(!marker->acceptTouchEvents());
    QVERIFY(marked().contains(marker));
    const QPoint start(460, int(2 * 60 + 30 - contentY(m_list)));
    touchPress(start);
    QVERIFY(!held());
    QVERIFY(pressed(area)); // at once
    QVERIFY(!pressed(rowItem(m_list, 2, "slider"))); // below the handle
    const QPoint end = touchDrag(start, QPoint(0, -10), 4); // 40 lp
    QVERIFY(count(area, "moves") >= 4);
    QVERIFY(pressed(area));
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    touchRelease(end);
    QCOMPARE(pressLog(area), (QVariantList { true, false }));
    QCOMPARE(contentY(m_list), 0.0);
}

// ---------------------------------------------------------------- the application filter

void PressThroughTest::pressHeldThenStolen(QQuickView *view, PlatformScroller *scroller,
                                           int index)
{
    m_list->setProperty("contentY", 0.0);
    QQuickItem *b = button(index);
    QVERIFY(b);
    const int clicks = count(b, "clicks"), cancels = count(b, "cancels");
    const QPoint p = onButton(index);
    QTest::touchEvent(view, m_touch).press(0, p);
    QVERIFY(scroller->m_heldPress != nullptr);
    QVERIFY(!pressed(b));
    QTRY_VERIFY(pressed(b));
    QTest::touchEvent(view, m_touch).release(0, p);
    QCOMPARE(count(b, "clicks"), clicks + 1);
    QTest::touchEvent(view, m_touch).press(0, p);
    QTRY_VERIFY(pressed(b));
    QPoint q = p;
    for (int i = 0; i < 12; ++i) {
        QTest::qWait(8);
        q += QPoint(0, -12);
        QTest::touchEvent(view, m_touch).move(0, q);
    }
    QVERIFY(dragging(scroller));
    QCOMPARE(count(b, "cancels"), cancels + 1);
    QTest::touchEvent(view, m_touch).release(0, q);
    QVERIFY(contentY(m_list) > 0.0);
    QTRY_VERIFY_WITH_TIMEOUT(!flinging(scroller), 10000);
}

void PressThroughTest::pointerFilterRemovedWithLastScroller()
{
    QVERIFY(pointerFilterInstalled());
    QCOMPARE(PlatformScroller::pointerFilterScrollers(), 1);
    delete m_scroller;
    m_scroller = nullptr;
    QVERIFY(!pointerFilterInstalled());
    QCOMPARE(PlatformScroller::pointerFilterScrollers(), 0);
    m_scroller = addScroller(m_list);
    QVERIFY(pointerFilterInstalled());
    QCOMPARE(PlatformScroller::pointerFilterScrollers(), 1);
    pressHeldThenStolen(m_view.get(), m_scroller, 2);
}

void PressThroughTest::pointerFilterRemovedWhenPressThroughOff()
{
    m_scroller->setPressThrough(false);
    QVERIFY(!pointerFilterInstalled());
    QCOMPARE(PlatformScroller::pointerFilterScrollers(), 0);
    m_scroller->setPressThrough(true);
    QVERIFY(pointerFilterInstalled());
    QCOMPARE(PlatformScroller::pointerFilterScrollers(), 1);
    pressHeldThenStolen(m_view.get(), m_scroller, 2);
}

// the list moves to another window, that window is destroyed, the list comes back
void PressThroughTest::scrollerChangesWindow()
{
    auto other = std::make_unique<QQuickView>();
    placeWindow(other.get());
    other->show();
    QVERIFY(QTest::qWaitForWindowExposed(other.get()));
    m_list->setParentItem(other->contentItem());
    QCOMPARE(PlatformScroller::pointerFilterScrollers(), 1);
    pressHeldThenStolen(other.get(), m_scroller, 2);
    // the first window no longer reaches the list
    QTest::touchEvent(m_view.get(), m_touch).press(0, onButton(4));
    QVERIFY(!tracking(m_scroller));
    QTest::touchEvent(m_view.get(), m_touch).release(0, onButton(4));

    const QPointer<QQuickItem> list = m_list;
    other.reset(); // the list stays, without a window
    QVERIFY(list);
    QVERIFY(!m_list->window());
    QCOMPARE(PlatformScroller::pointerFilterScrollers(), 0);
    QVERIFY(!pointerFilterInstalled());
    m_list->setParentItem(m_root);
    QCOMPARE(PlatformScroller::pointerFilterScrollers(), 1);
    pressHeldThenStolen(m_view.get(), m_scroller, 2);
}

// What the application filter costs per event, in ns. The pointer events go to an empty
// window, so that Qt Quick's own delivery adds little; the scrollers on it are bare
// (pressThrough, no target), which is the filter's path for a mouse move with or without a
// target. For stable numbers under load, every round measures each case once, in turn, with
// a fixed count of events, and each case keeps its best round of 15 (after a warm-up), so
// that load from elsewhere hits all cases alike and one-off stalls drop out. It prints the
// numbers and checks no timing, so it cannot fail on a slow machine.
void PressThroughTest::benchmarkPointerFilter()
{
    constexpr int kEvents = 20000;
    constexpr int kRounds = 15;
    const auto timePerEvent = [](QObject *receiver, QEvent *event) {
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < kEvents; ++i)
            QCoreApplication::sendEvent(receiver, event);
        return double(timer.nsecsElapsed()) / kEvents;
    };
    using Scrollers = std::vector<std::unique_ptr<PlatformScroller>>;
    const auto addBare = [](QQuickItem *parent, int n) {
        Scrollers scrollers;
        for (int i = 0; i < n; ++i) {
            scrollers.push_back(std::make_unique<PlatformScroller>());
            scrollers.back()->setParentItem(parent);
        }
        return scrollers;
    };
    const auto enable = [](Scrollers &scrollers, int n) {
        for (int i = 0; i < int(scrollers.size()); ++i)
            scrollers[i]->setPressThrough(i < n);
    };

    m_scroller->setPressThrough(false);
    QQuickView target, other;
    target.resize(600, 600);
    Scrollers onTarget = addBare(target.contentItem(), 20);
    Scrollers onOther = addBare(other.contentItem(), 20);
    QObject plain;
    QEvent user(QEvent::User);
    QMouseEvent move(QEvent::MouseMove, QPointF(300, 300), QPointF(300, 300), Qt::NoButton,
                     Qt::NoButton, Qt::NoModifier, QPointingDevice::primaryPointingDevice());

    struct Case {
        const char *name;
        int onTarget, onOther;
        bool pointer;
        double best = std::numeric_limits<double>::max();
    };
    Case cases[] = {
        { "User event to a QObject, filter not installed", 0, 0, false },
        { "User event to a QObject, filter installed", 1, 0, false },
        { "MouseMove to a window, filter not installed", 0, 0, true },
        { "MouseMove to a window with 1 scroller", 1, 0, true },
        { "MouseMove to a window with 20 scrollers", 20, 0, true },
        { "MouseMove to a window, 20 scrollers on another window", 0, 20, true },
    };
    for (int round = -1; round < kRounds; ++round) { // round -1: warm-up
        for (Case &c : cases) {
            enable(onTarget, c.onTarget);
            enable(onOther, c.onOther);
            QCOMPARE(PlatformScroller::pointerFilterScrollers(), c.onTarget + c.onOther);
            const double ns = c.pointer ? timePerEvent(&target, &move)
                                        : timePerEvent(&plain, &user);
            if (round >= 0)
                c.best = std::min(c.best, ns);
        }
    }
    enable(onTarget, 0);
    enable(onOther, 0);
    m_scroller->setPressThrough(true);
    for (const Case &c : cases)
        qInfo("BENCH %-55s %7.1f ns", c.name, c.best);
}

// ---------------------------------------------------------------- in a Drawer

void PressThroughTest::openDrawer()
{
    QQmlComponent component(m_view->engine());
    component.setData(kDrawerScene, QUrl("drawer.qml"));
    m_drawer = component.createWithInitialProperties(
            { { "parent", QVariant::fromValue(m_root) } });
    QVERIFY2(m_drawer, qPrintable(component.errorString()));
    m_drawerList = m_drawer->property("list").value<QQuickItem *>();
    QVERIFY(m_drawerList);
    // before the drawer first opens, so without a window yet, as an app makes it
    m_scroller = addScroller(m_drawerList); // the main list's scroller stays
    QMetaObject::invokeMethod(m_drawer, "open");
    QTRY_VERIFY(m_drawer->property("opened").toBool());
    QCOMPARE(m_drawer->property("position").toDouble(), 1.0);
    QTRY_VERIFY(rowItem(m_drawerList, 2, "button"));
}

// a row of the sheet's list gets its press after the press timeout, as anywhere else
void PressThroughTest::drawerRowPressIsHeld()
{
    openDrawer();
    QQuickItem *b = rowItem(m_drawerList, 2, "button");
    touchPress(inDrawer(2));
    QVERIFY(held());
    QVERIFY(!pressed(b));
    QTest::qWait(int(flutter::kPressTimeoutMs / 2));
    QVERIFY(!pressed(b));
    QTRY_VERIFY(pressed(b));
    touchRelease(inDrawer(2));
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 1);
    // a quick tap: the press goes first at the lift
    touchPress(inDrawer(3));
    touchRelease(inDrawer(3));
    QCOMPARE(count(rowItem(m_drawerList, 3, "button"), "clicks"), 1);
    QVERIFY(m_drawer->property("opened").toBool());
}

// the sheet may want the touch to close itself: a blank spot in its list waits as before
void PressThroughTest::drawerBlankPressIsHeld()
{
    openDrawer();
    touchPress(inDrawer(2, 450));
    QVERIFY(held());
    QVERIFY(!dragging(m_scroller));
    touchRelease(inDrawer(2, 450));
    QVERIFY(m_drawer->property("opened").toBool());
}

// the list scrolls; the sheet neither moves nor closes
void PressThroughTest::drawerListDragScrolls()
{
    openDrawer();
    // the row may be destroyed once the list has scrolled far
    const QPointer<QQuickItem> b = rowItem(m_drawerList, 3, "button");
    QVERIFY(b);
    for (const int dy : { -12, 12 }) {
        const QPoint start(100, dy < 0 ? 480 : 300); // on a row's button
        touchPress(start);
        const QPoint end = touchDrag(start, QPoint(0, dy), 10);
        QVERIFY(dragging(m_scroller));
        QCOMPARE(m_drawer->property("position").toDouble(), 1.0);
        touchRelease(end);
        if (dy < 0)
            QVERIFY(contentY(m_drawerList) > 0.0);
        QTRY_VERIFY_WITH_TIMEOUT(!flinging(m_scroller), 10000);
        QCOMPARE(m_drawer->property("position").toDouble(), 1.0);
        QVERIFY(m_drawer->property("opened").toBool());
    }
    QVERIFY(!b || count(b, "clicks") == 0);
}

// drag-to-close still works from the grip above the list
void PressThroughTest::drawerDragToCloseOutsideList()
{
    openDrawer();
    const QPoint start(300, 230);
    touchPress(start);
    QPoint p = touchDrag(start, QPoint(0, 15), 4);
    QTRY_VERIFY(m_drawer->property("position").toDouble() < 1.0);
    p = touchDrag(p, QPoint(0, 15), 12);
    QVERIFY(!tracking(m_scroller));
    touchRelease(p);
    QTRY_VERIFY(!m_drawer->property("visible").toBool());
    QCOMPARE(m_drawer->property("position").toDouble(), 0.0);
}

void PressThroughTest::drawerPressAtOnceHandle()
{
    openDrawer();
    QQuickItem *h = rowItem(m_drawerList, 2, "handle");
    const QPoint start = inDrawer(2, 592);
    touchPress(start);
    QVERIFY(!held());
    QVERIFY(pressed(h));
    const QPoint end = touchDrag(start, QPoint(0, -10), 4);
    QVERIFY(pressed(h));
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(contentY(m_drawerList), 0.0);
    QCOMPARE(m_drawer->property("position").toDouble(), 1.0);
    touchRelease(end);
    QCOMPARE(pressLog(h), (QVariantList { true, false }));
    QCOMPARE(count(h, "cancels"), 0);
}

// A list in a window before its first popup: the popup's overlay comes later and puts its own
// filter on the window, which Qt runs first and which delivers every touch itself while a
// popup is open (qquickoverlay.cpp, QQuickOverlay::eventFilter). The scroller still holds the
// press and follows the touch. The overlay is visible, so its filter delivers, while a popup
// is open and also while the window has a Drawer at all, closed or not (a sheet a page
// keeps; QQuickOverlayPrivate::addPopup/removePopup).
void PressThroughTest::overlayMadeAfterScroller_data()
{
    QTest::addColumn<QByteArray>("popupQml");
    QTest::addColumn<bool>("open");
    QTest::newRow("open popup")
            << QByteArray("import QtQuick.Controls.Basic\n"
                          "Popup { x: 400; y: 400; width: 100; height: 100; "
                          "closePolicy: Popup.NoAutoClose }")
            << true;
    QTest::newRow("closed drawer")
            << QByteArray("import QtQuick.Controls.Basic\n"
                          "Drawer { edge: Qt.BottomEdge; width: 600; height: 300; dragMargin: 0 }")
            << false;
}

void PressThroughTest::overlayMadeAfterScroller()
{
    QFETCH(QByteArray, popupQml);
    QFETCH(bool, open);
    QQuickView view;
    placeWindow(&view);
    QQmlComponent component(view.engine());
    component.setData(R"(
import QtQuick
import QtQuick.Controls.Basic

ListView {
    width: 600
    height: 600
    model: 100
    delegate: Button {
        required property int index

        width: 300
        height: 60
        text: index

        property int clicks: 0
        property int cancels: 0

        onClicked: clicks++
        onCanceled: cancels++
    }
}
)", QUrl("later.qml"));
    std::unique_ptr<QQuickItem> list(qobject_cast<QQuickItem *>(component.create()));
    QVERIFY2(list, qPrintable(component.errorString()));
    list->setParentItem(view.contentItem());
    PlatformScroller *scroller = addScroller(list.get());
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    // the window's first popup, away from the rows used below
    QQmlComponent popupComponent(view.engine());
    popupComponent.setData(popupQml, QUrl("popup.qml"));
    std::unique_ptr<QObject> popup(popupComponent.createWithInitialProperties(
            { { "parent", QVariant::fromValue(list.get()) } }));
    QVERIFY2(popup, qPrintable(popupComponent.errorString()));
    if (open) {
        QMetaObject::invokeMethod(popup.get(), "open");
        QTRY_VERIFY(popup->property("opened").toBool());
    }

    QQuickItem *b = rowItem(list.get(), 2, nullptr);
    QVERIFY(b);
    const QPoint p(100, 150);
    QTest::touchEvent(&view, m_touch).press(0, p);
    QVERIFY(scroller->m_heldPress != nullptr);
    QVERIFY(!pressed(b));
    QTRY_VERIFY(pressed(b));
    QTest::touchEvent(&view, m_touch).release(0, p);
    QCOMPARE(count(b, "clicks"), 1);

    QTest::touchEvent(&view, m_touch).press(0, p);
    QTRY_VERIFY(pressed(b));
    QPoint q = p;
    for (int i = 0; i < 12; ++i) {
        QTest::qWait(8);
        q += QPoint(0, -12);
        QTest::touchEvent(&view, m_touch).move(0, q);
    }
    QVERIFY(dragging(scroller));
    QCOMPARE(count(b, "cancels"), 1);
    QTest::touchEvent(&view, m_touch).release(0, q);
    QCOMPARE(count(b, "clicks"), 1);
    QVERIFY(contentY(list.get()) > 0.0);
    popup.reset();
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // Qt Quick merges touch moves until the next frame otherwise (see main.cpp)
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::PressThroughTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "pressthroughtest.moc"
