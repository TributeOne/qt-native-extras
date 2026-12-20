// SPDX-License-Identifier: BSD-3-Clause
// Rows that a finger swipes sideways (swipe-to-reveal actions) in a vertical list that
// PlatformScroller scrolls in pressThrough mode, on a page of a PageNavigator with its back
// swipe strip: who gets the touch, the row, the list or the back swipe. The rows stand in
// for a style's swipeable row: they take the touch themselves and keep their grab by one of
// two rules. Each row has a reorder handle at its leading edge that keeps its finger.
// These tests record what happens; they are no wish list. Runs offscreen.
#include "pagenavigator.h"
#include "platformscroller.h"
#include "touchprecision_p.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlEngineExtensionPlugin>
#include <QQuickView>
#include <QStyleHints>
#include <QTest>
#include <qpa/qwindowsysteminterface.h>

#include <cmath>
#include <functional>
#include <memory>

// the scene sets PlatformScroller.pressAtOnce in QML
Q_IMPORT_QML_PLUGIN(NativeExtras_PhysicsPlugin)
Q_IMPORT_QML_PLUGIN(NativeExtras_NavigationPlugin)

namespace NativeExtras {

static constexpr double kSlop = 18.0; // touch slop, flutterphysics.h

// A row that is swiped sideways. Like a control, it accepts the touch press and so becomes
// the touch's exclusive grabber without grabbing explicitly. It keeps its grab by `rule`:
// - DragFilter, the rule of the style's DragFilter (qt-quick-material3,
//   gesture/dragfilter.cpp, DragFilter::move): once the sideways travel passes the touch
//   slop it drags and keeps the grab for good; before that, every move keeps the grab while
//   the travel is at least as wide as high and wider than the platform's start drag
//   distance, and lets it go again otherwise;
// - FirmOnly: keeps the grab only once the sideways travel passes the slop, for good.
// The grab is let go at the release and at a cancel. A row with `swipes` false has no side
// to reveal: its drag recognizer refuses, and it never keeps the grab.
class SwipeRowStandIn : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(Rule rule MEMBER m_rule NOTIFY ruleChanged)
    Q_PROPERTY(bool swipes MEMBER m_swipes NOTIFY swipesChanged)

public:
    enum Rule { DragFilter, FirmOnly };
    Q_ENUM(Rule)

    SwipeRowStandIn() { setAcceptTouchEvents(true); }

    int presses = 0;
    int rawPresses = 0; // every press Qt Quick delivered, also one sent again while down
    int moves = 0;
    int releases = 0;
    int clicks = 0;
    int cancels = 0;
    // moves after which the grab was kept, the brief keeps included
    int keptMoves = 0;
    bool dragging = false;
    QPointF travel; // from the press, in the row's coordinates
    QPointF releasedAt; // in the row's coordinates
    QVector2D velocity; // of the last move
    // the grab is kept this many moves after the one that passes the slop, as by a row that
    // decides a frame late or sees only every other move (Qt Quick's touch compression)
    int lateBy = 0;
    bool takesMouse = false;
    void takeMouse()
    {
        takesMouse = true;
        setAcceptedMouseButtons(Qt::LeftButton);
    }

signals:
    void ruleChanged();
    void swipesChanged();

protected:
    void touchEvent(QTouchEvent *event) override
    {
        for (const QEventPoint &point : event->points()) {
            switch (point.state()) {
            case QEventPoint::Pressed:
                ++rawPresses;
                if (m_down)
                    break;
                m_down = true;
                m_id = point.id();
                m_start = point.position();
                travel = {};
                m_strayed = false;
                m_late = 0;
                dragging = false;
                ++presses;
                break;
            case QEventPoint::Updated:
                if (m_down && point.id() == m_id) {
                    velocity = point.velocity();
                    moved(point.position() - m_start);
                }
                break;
            case QEventPoint::Released:
                if (m_down && point.id() == m_id) {
                    m_down = false;
                    releasedAt = point.position();
                    ++releases;
                    clicks += !m_strayed && !dragging;
                    keep(false);
                }
                break;
            default:
                break;
            }
        }
        event->accept();
    }

    // a pointer that comes as a mouse (a stylus): taken, so that the row is in the arena
    void mousePressEvent(QMouseEvent *event) override { event->setAccepted(takesMouse); }
    void mouseMoveEvent(QMouseEvent *event) override { event->setAccepted(takesMouse); }
    void mouseReleaseEvent(QMouseEvent *event) override { event->setAccepted(takesMouse); }

    void touchUngrabEvent() override
    {
        if (m_down)
            ++cancels;
        m_down = false;
        keep(false);
    }

private:
    void moved(QPointF way)
    {
        ++moves;
        travel = way;
        if (std::hypot(way.x(), way.y()) > kSlop)
            m_strayed = true;
        if (!m_swipes)
            return;
        if (dragging && m_late > 0 && --m_late == 0) {
            keep(true);
        } else if (!dragging && std::abs(way.x()) > kSlop) {
            dragging = true;
            m_late = lateBy;
            keep(m_late == 0);
        } else if (!dragging && m_rule == DragFilter) {
            keep(std::abs(way.x()) >= std::abs(way.y())
                 && std::abs(way.x()) > QGuiApplication::styleHints()->startDragDistance());
        }
        keptMoves += keepTouchGrab();
    }
    void keep(bool on) { setKeepTouchGrab(on); }

    Rule m_rule = DragFilter;
    bool m_swipes = true;
    bool m_down = false;
    bool m_strayed = false;
    int m_late = 0;
    int m_id = -1;
    QPointF m_start;
};

// A page with a list of 100 swipeable rows, 60 high, scrolled by a PlatformScroller in
// pressThrough mode (bouncing physics, as PressThroughTest::addScroller makes it). Each row
// is marked with pressAtOnce and has a reorder handle, x 0 to 52, that keeps its finger
// (preventStealing) and is marked too. With `sliders`, a row holds a marked Slider instead,
// x 60 to 360, whose touch drag threshold is the slop. With `sideways`, each row is also
// marked with sidewaysDrag; with `swipes` false, no row can be swiped; with `atOnce` false,
// the rows are not marked with pressAtOnce. %1 is the page's declaration of its
// scroller, or nothing: without one, the navigator's own filter has the edge strip.
static const char *const kPage = R"(
import QtQuick
import QtQuick.Controls.Basic
import NativeExtras.Physics
import SwipeRowTest

Item {
    id: page

    property int rule: SwipeRowStandIn.DragFilter
    property bool handles: true
    property bool sliders: false
    property bool sideways: false
    property bool swipes: true
    property bool atOnce: true
    readonly property ListView list: list
    readonly property PlatformScroller listScroller: listScroller
    %1

    ListView {
        id: list

        anchors.fill: parent
        model: 100
        delegate: SwipeRowStandIn {
            id: row

            required property int index

            width: ListView.view ? ListView.view.width : 0
            height: 60
            rule: page.rule
            swipes: page.swipes
            PlatformScroller.pressAtOnce: page.atOnce
            PlatformScroller.sidewaysDrag: page.sideways

            MouseArea {
                objectName: "handle"
                width: 52
                height: row.height
                visible: page.handles
                preventStealing: true
                PlatformScroller.pressAtOnce: true

                property int presses: 0
                property int moves: 0
                property int cancels: 0
                property int releases: 0

                onPressed: presses++
                onPositionChanged: moves++
                onCanceled: cancels++
                onReleased: releases++
            }
            Loader {
                x: 60
                width: 300
                height: row.height
                active: page.sliders
                sourceComponent: Slider {
                    objectName: "slider"
                    touchDragThreshold: 18
                    PlatformScroller.pressAtOnce: true
                }
            }
        }
    }
    PlatformScroller {
        id: listScroller

        target: list
        physics: PlatformScroller.Bouncing
        pressThrough: true
    }
}
)";

// Sends the window's touch press again, as an item that held it back does (the style's
// SwipeArea): a copy (QEvent::clone) of the press as it reached the window, with
// QCoreApplication::sendEvent, so not spontaneous. A filter on the window, after the
// application's filters. On the lift (`onLift`) it sends the copy from inside the delivery
// of the release, with a copy of the release after it unless `pressOnly`; replayNow() sends
// it at once. After each copy of the press it notes what `probe` says. It counts the
// cancels to the window.
class ForeignReplay : public QObject
{
public:
    bool onLift = false;
    bool pressOnly = false;
    bool consume = false; // holds the press back: Qt Quick does not get it now
    std::function<void()> probe;
    int cancels = 0;

    void replayNow()
    {
        QVERIFY(m_press && m_window);
        QCoreApplication::sendEvent(m_window, m_press.get());
        if (probe)
            probe();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *window = qobject_cast<QQuickWindow *>(watched);
        if (!window)
            return false;
        if (event->type() == QEvent::TouchCancel)
            ++cancels;
        if (!event->spontaneous())
            return false;
        if (event->type() == QEvent::TouchBegin) {
            m_window = window;
            m_press.reset(static_cast<QTouchEvent *>(event)->clone());
            return consume;
        } else if (event->type() == QEvent::TouchEnd && onLift && m_press) {
            const std::unique_ptr<QPointerEvent> release(
                    static_cast<QTouchEvent *>(event)->clone());
            replayNow();
            if (!pressOnly)
                QCoreApplication::sendEvent(window, release.get());
        }
        return false;
    }

private:
    std::unique_ptr<QPointerEvent> m_press;
    QQuickWindow *m_window = nullptr;
};

// Hands every touch to the window again with QCoreApplication::sendEvent and drops the
// original, as QQuickWidget forwards its widget's touches to its offscreen QQuickWindow: the
// window gets only events that are not spontaneous, each with its own new timestamp. An
// application filter installed after the toolkit's, so it runs first.
class Forwarder : public QObject
{
protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
            if (event->spontaneous() && qobject_cast<QQuickWindow *>(watched)) {
                QCoreApplication::sendEvent(watched, event);
                return true;
            }
            break;
        default:
            break;
        }
        return false;
    }
};

class SwipeRowTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void horizontalSwipe_rowKeepsTouch_data() { rules(); }
    void horizontalSwipe_rowKeepsTouch();
    void verticalDrag_listScrolls_data() { rules(); }
    void verticalDrag_listScrolls();
    void diagonalNearHorizontal_dragFilterRowKeepsTouch_firmOnlyListScrolls_data() { rules(); }
    void diagonalNearHorizontal_dragFilterRowKeepsTouch_firmOnlyListScrolls();
    void diagonalNearVertical_listScrolls_data() { rules(); }
    void diagonalNearVertical_listScrolls();
    void diagonalAt45_dragFilterRowKeepsTouch_firmOnlyListScrolls_data() { rules(); }
    void diagonalAt45_dragFilterRowKeepsTouch_firmOnlyListScrolls();
    void fastSwipe_rowKeepsTouch_data() { rules(); }
    void fastSwipe_rowKeepsTouch();
    void edgeSwipe_backSwipeWinsUnlessRowKeptEarlierInScrollerArena_data();
    void edgeSwipe_backSwipeWinsUnlessRowKeptEarlierInScrollerArena();
    void edgeSwipeOnTheHandle_backSwipeWinsUnlessScrollerDeclared_data();
    void edgeSwipeOnTheHandle_backSwipeWinsUnlessScrollerDeclared();
    void tap_rowPressedAtOnceAndClicked_data() { rules(); }
    void tap_rowPressedAtOnceAndClicked();
    void handleVerticalDrag_handleKeepsTouch();
    void handleHorizontalDrag_handleKeepsTouch();
    void briefKeepThenVertical_data() { rules(); }
    void briefKeepThenVertical();
    void slowSwipe_rowKeepsTouch_data();
    void slowSwipe_rowKeepsTouch();
    void preciseAhead_firmOnlyRowKeepsTouch_data() { preciseAhead(); }
    void preciseAhead_firmOnlyRowKeepsTouch();
    void preciseAhead_sliderKeepsTouch_data() { preciseAhead(); }
    void preciseAhead_sliderKeepsTouch();
    void preciseAheadDiagonalSteeperThan45_listScrolls_data();
    void preciseAheadDiagonalSteeperThan45_listScrolls();
    void unmarkedSlowSwipeWithDrift_listTakesTouch();
    void sidewaysSlowSwipeWithDrift_rowKeepsTouch_data();
    void sidewaysSlowSwipeWithDrift_rowKeepsTouch();
    void sidewaysExactSwipeInTheWindow_rowKeepsTouch_data();
    void sidewaysExactSwipeInTheWindow_rowKeepsTouch();
    void sidewaysFastSwipeWithDrift_rowKeepsTouch_data();
    void sidewaysFastSwipeWithDrift_rowKeepsTouch();
    void sidewaysDiagonalAt45_asUnmarked_data() { rules(); }
    void sidewaysDiagonalAt45_asUnmarked();
    void sidewaysVerticalDrag_listScrolls_data() { rules(); }
    void sidewaysVerticalDrag_listScrolls();
    void sidewaysRowThatCannotSwipe_listTakesTouch_data();
    void sidewaysWithoutPressAtOnce_rowKeepsTouch_data() { rules(); }
    void sidewaysWithoutPressAtOnce_rowKeepsTouch();
    void sidewaysRowThatCannotSwipe_listTakesTouch();
    void sidewaysWithoutPressAtOnceExact_rowKeepsTouch_data() { rules(); }
    void sidewaysWithoutPressAtOnceExact_rowKeepsTouch();
    void exactTapLiftedBeforeTimeout_rowGetsTheRelease();
    void replayedPress_noSecondArenaNoHold_data();
    void replayedPress_noSecondArenaNoHold();
    void replayedPressIsNoFingerForThePageChange();
    void sidewaysContract_data();
    void sidewaysContract();
    void stylusOnAMarkedRow_asUnmarked();
    void forwardedTouch_listScrolls_data();
    void forwardedTouch_listScrolls();
    void forwardedPressIsAFingerForThePageChange();

private:
    using Rule = SwipeRowStandIn::Rule;
    static void rules();
    static void preciseAhead();
    void make(bool declares, Rule rule, bool handles = true, bool sliders = false,
              bool sideways = false, bool swipes = true, bool atOnce = true);
    SwipeRowStandIn *row(int index) const;
    QQuickItem *handle(int index) const;
    double contentY() const { return m_list->property("contentY").toDouble(); }
    bool listDragging() const { return m_scroller->property("dragging").toBool(); }
    PlatformScroller *scroller() const { return qobject_cast<PlatformScroller *>(m_scroller); }
    bool scrollerHolds() const { return scroller()->m_heldPress != nullptr; }
    bool scrollerTracks() const
    {
        return scroller()->m_touch.state != PlatformScroller::Touch::None;
    }
    void press(QPoint at) { QTest::touchEvent(m_view.get(), m_device).press(0, at); }
    void release(QPoint at) { QTest::touchEvent(m_view.get(), m_device).release(0, at); }
    // n moves of `step` 8 ms apart (a finger at 120 Hz); returns the end point
    QPoint drag(QPoint from, QPoint step, int n);
    // the outcome of a drag of n steps from x 120 on row 2, with the row's view of it
    void diagonal(QPoint step, int n);
    static int count(const QObject *o, const char *name) { return o->property(name).toInt(); }
    // A touch as Qt's iOS plugin delivers it, at whole points (`at`), 8 ms after the last one,
    // while TouchPrecision holds where the finger really was: `at` plus `ahead`
    void exactTouch(QPoint at, QPointF ahead, QEventPoint::State state);
    // a sideways swipe by exactTouch from x 120 on row 2 to x 240: a first move of `first`,
    // then moves of `step`; the finger is `ahead` / 2 behind at the press and as much ahead
    // on every move, so its exact travel is always `ahead` beyond Qt's
    void exactSwipe(int first, int step, double ahead);
    // a touch at the exact position `at`, delivered as Qt's iOS plugin does at whole points
    void exactAt(QPointF at, QEventPoint::State state)
    {
        const QPoint rounded = at.toPoint();
        exactTouch(rounded, at - QPointF(rounded), state);
    }
    // A slow sideways swipe on row 2 from x 120 in `direction` (1 right, -1 left), 1 point a
    // move, 8 ms apart: on the move that brings the sideways travel to `slopX` the finger
    // also drifts by `drift` vertically (up), then goes on sideways to 60. Whole points
    // (QTest's touches) unless `start` has a fraction, then exactAt. Returns whether the
    // list was dragging before the release.
    bool driftSwipe(QPointF start, int direction, double slopX, double drift);
    // the outcome of a drag of n moves of `step` from x 120 on row 2 (as diagonal()), with
    // the touch's owner before the release
    bool listTakes(QPoint step, int n);
    static QString describe(const SwipeRowStandIn *r);

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_navigator;
    QQuickItem *m_second = nullptr;
    QQuickItem *m_list = nullptr;
    QObject *m_scroller = nullptr;
    ulong m_ms = 0; // exactTouch's clock
};

void SwipeRowTest::initTestCase()
{
    m_device = QTest::createTouchDevice();
    qmlRegisterType<SwipeRowStandIn>("SwipeRowTest", 1, 0, "SwipeRowStandIn");
    // the DragFilter rule's brief keep depends on it
    qInfo("QStyleHints::startDragDistance: %d",
          QGuiApplication::styleHints()->startDragDistance());
}

void SwipeRowTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    static_cast<QQmlParserStatus *>(m_navigator.get())->componentComplete();
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void SwipeRowTest::cleanup()
{
    m_navigator.reset();
    m_page.reset();
    m_view.reset();
    m_second = nullptr;
    m_list = nullptr;
    m_scroller = nullptr;
}

void SwipeRowTest::rules()
{
    QTest::addColumn<Rule>("rule");
    QTest::newRow("DragFilter") << SwipeRowStandIn::DragFilter;
    QTest::newRow("FirmOnly") << SwipeRowStandIn::FirmOnly;
}

// two pages, the second one current: its back swipe strip is active
void SwipeRowTest::make(bool declares, Rule rule, bool handles, bool sliders, bool sideways,
                        bool swipes, bool atOnce)
{
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    const QString declaration = declares ? "property PlatformScroller scroller: listScroller" : "";
    m_page->setData(QString::fromLatin1(kPage).arg(declaration).toUtf8(),
                    QUrl("swiperowtest.qml"));
    const QVariantMap properties { { "rule", int(rule) },
                                   { "handles", handles },
                                   { "sliders", sliders },
                                   { "sideways", sideways },
                                   { "swipes", swipes },
                                   { "atOnce", atOnce } };
    QVERIFY2(m_navigator->push(m_page.get(), properties, true), qPrintable(m_page->errorString()));
    m_second = m_navigator->push(m_page.get(), properties, true);
    QVERIFY(m_second);
    QCOMPARE(m_navigator->depth(), 2);
    m_list = m_second->property("list").value<QQuickItem *>();
    m_scroller = m_second->property("listScroller").value<QObject *>();
    QVERIFY(m_list);
    QVERIFY(m_scroller);
    QTest::qWait(20); // laid out
    QVERIFY(row(2));
}

SwipeRowStandIn *SwipeRowTest::row(int index) const
{
    QQuickItem *item = nullptr;
    QMetaObject::invokeMethod(m_list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item),
                              Q_ARG(int, index));
    return qobject_cast<SwipeRowStandIn *>(item);
}

QQuickItem *SwipeRowTest::handle(int index) const
{
    SwipeRowStandIn *r = row(index);
    return r ? r->findChild<QQuickItem *>(QStringLiteral("handle")) : nullptr;
}

QPoint SwipeRowTest::drag(QPoint from, QPoint step, int n)
{
    QPoint p = from;
    for (int i = 0; i < n; ++i) {
        QTest::qWait(8);
        p += step;
        QTest::touchEvent(m_view.get(), m_device).move(0, p);
    }
    return p;
}

QString SwipeRowTest::describe(const SwipeRowStandIn *r)
{
    return QString("presses %1, moves %2, kept after %3 moves, dragging %4, cancels %5, "
                   "releases %6, clicks %7, travel (%8, %9)")
            .arg(r->presses)
            .arg(r->moves)
            .arg(r->keptMoves)
            .arg(r->dragging)
            .arg(r->cancels)
            .arg(r->releases)
            .arg(r->clicks)
            .arg(r->travel.x())
            .arg(r->travel.y());
}

// ---------------------------------------------------------------- swipes on a row

// the row follows the finger to the end; the list and the navigator stay
void SwipeRowTest::horizontalSwipe_rowKeepsTouch()
{
    QFETCH(Rule, rule);
    make(false, rule);
    SwipeRowStandIn *r = row(2);
    const QPoint start(120, 150);
    press(start);
    const QPoint end = drag(start, QPoint(20, 0), 6);
    QVERIFY(!listDragging());
    QVERIFY(!m_navigator->userGestureInProgress());
    QVERIFY(r->keepTouchGrab());
    release(end);
    qInfo().noquote() << "horizontal swipe:" << describe(r);
    QCOMPARE(r->presses, 1);
    QCOMPARE(r->moves, 6);
    QCOMPARE(r->cancels, 0);
    QCOMPARE(r->releases, 1);
    QVERIFY(r->dragging);
    QCOMPARE(r->travel.x(), 120.0);
    QCOMPARE(contentY(), 0.0);
    QCOMPARE(m_navigator->depth(), 2);
}

// the list takes the touch on the move whose vertical travel passes the slop; the row,
// never kept, is canceled
void SwipeRowTest::verticalDrag_listScrolls()
{
    QFETCH(Rule, rule);
    make(false, rule);
    SwipeRowStandIn *r = row(2);
    const QPoint start(120, 150);
    press(start);
    QCOMPARE(r->presses, 1);
    const QPoint end = drag(start, QPoint(0, -15), 10);
    QVERIFY(listDragging());
    QTest::qWait(60); // at rest, no fling
    release(end);
    qInfo().noquote() << "vertical drag:" << describe(r);
    QCOMPARE(r->keptMoves, 0);
    QCOMPARE(r->cancels, 1);
    QCOMPARE(r->releases, 0);
    QCOMPARE(r->clicks, 0);
    QVERIFY(!r->dragging);
    QVERIFY(contentY() > 100.0);
    QCOMPARE(m_navigator->depth(), 2);
}

void SwipeRowTest::diagonal(QPoint step, int n)
{
    SwipeRowStandIn *r = row(2);
    const QPoint start(120, 150);
    press(start);
    const QPoint end = drag(start, step, n);
    const bool scrolled = listDragging();
    QTest::qWait(60);
    release(end);
    qInfo().noquote() << QString("diagonal (%1, %2) x %3: %4; list %5, contentY %6")
                                 .arg(step.x())
                                 .arg(step.y())
                                 .arg(n)
                                 .arg(describe(r))
                                 .arg(scrolled ? "dragged" : "still")
                                 .arg(contentY());
    QCOMPARE(m_navigator->depth(), 2);
    QVERIFY(!m_navigator->userGestureInProgress());
}

// dx 12, dy -10 (up) per move: with DragFilter the first move (12 > startDragDistance,
// wider than high) keeps the grab briefly, and the scroller leaves the touch at the next
// move for good; FirmOnly keeps nothing on the first move, and the second one's vertical
// travel (20) passes the slop: the list wins
void SwipeRowTest::diagonalNearHorizontal_dragFilterRowKeepsTouch_firmOnlyListScrolls()
{
    QFETCH(Rule, rule);
    make(false, rule);
    diagonal(QPoint(12, -10), 6);
    SwipeRowStandIn *r = row(2);
    if (rule == SwipeRowStandIn::DragFilter) {
        QCOMPARE(r->cancels, 0);
        QCOMPARE(r->moves, 6);
        QVERIFY(r->dragging);
        QCOMPARE(contentY(), 0.0);
    } else {
        QCOMPARE(r->cancels, 1);
        QVERIFY(!r->dragging);
        QVERIFY(contentY() > 0.0);
    }
}

// dx 10, dy -12 per move: never wider than high, so no rule keeps the grab before the
// vertical travel passes the slop on the second move: the list wins with both
void SwipeRowTest::diagonalNearVertical_listScrolls()
{
    QFETCH(Rule, rule);
    make(false, rule);
    diagonal(QPoint(10, -12), 6);
    SwipeRowStandIn *r = row(2);
    QCOMPARE(r->keptMoves, 0);
    QCOMPARE(r->cancels, 1);
    QVERIFY(!r->dragging);
    QVERIFY(contentY() > 0.0);
}

// dx 12, dy -12 per move: DragFilter's rule keeps the grab at 45 degrees (|dx| >= |dy|), so
// the row wins as near the horizontal; FirmOnly loses to the list
void SwipeRowTest::diagonalAt45_dragFilterRowKeepsTouch_firmOnlyListScrolls()
{
    QFETCH(Rule, rule);
    make(false, rule);
    diagonal(QPoint(12, -12), 6);
    SwipeRowStandIn *r = row(2);
    if (rule == SwipeRowStandIn::DragFilter) {
        QCOMPARE(r->cancels, 0);
        QCOMPARE(r->moves, 6);
        QVERIFY(r->dragging);
        QCOMPARE(contentY(), 0.0);
    } else {
        QCOMPARE(r->cancels, 1);
        QVERIFY(!r->dragging);
        QVERIFY(contentY() > 0.0);
    }
}

// three moves of 40 within 24 ms: the first passes the slop sideways at once; the scroller
// waits one event for the row's answer (the last member left), and the row kept its grab
void SwipeRowTest::fastSwipe_rowKeepsTouch()
{
    QFETCH(Rule, rule);
    make(false, rule);
    SwipeRowStandIn *r = row(2);
    const QPoint start(120, 150);
    press(start);
    const QPoint end = drag(start, QPoint(40, 0), 3);
    QVERIFY(!listDragging());
    release(end);
    qInfo().noquote() << "fast swipe:" << describe(r);
    QCOMPARE(r->moves, 3);
    QCOMPARE(r->cancels, 0);
    QCOMPARE(r->releases, 1);
    QVERIFY(r->dragging);
    QCOMPARE(contentY(), 0.0);
    QCOMPARE(m_navigator->depth(), 2);
}

// ---------------------------------------------------------------- the edge strip

void SwipeRowTest::edgeSwipe_backSwipeWinsUnlessRowKeptEarlierInScrollerArena_data()
{
    QTest::addColumn<bool>("declares");
    QTest::addColumn<Rule>("rule");
    QTest::addColumn<int>("step");
    QTest::addColumn<bool>("rowWins");
    for (const bool declares : { false, true }) {
        for (const Rule rule : { SwipeRowStandIn::DragFilter, SwipeRowStandIn::FirmOnly }) {
            for (const int step : { 12, 20 }) {
                // the row wins only where it kept its grab on a move before the one on which
                // the strip's travel passes the slop (DragFilter, a first move of 12 >
                // startDragDistance), and only where the strip is in the scroller's arena
                const bool rowWins = declares && rule == SwipeRowStandIn::DragFilter && step == 12;
                QTest::addRow("%s, %s, steps of %d",
                              declares ? "page declares its scroller" : "no scroller declared",
                              rule == SwipeRowStandIn::DragFilter ? "DragFilter" : "FirmOnly", step)
                        << declares << rule << step << rowWins;
            }
        }
    }
}

// From x 10, in the strip, 120 to the right; the rows without handles here (the handle
// would lie under the finger). Without a declared scroller the navigator's own filter takes
// the touch once its travel passes the slop and sets the grab itself, a keepTouchGrab of
// the row notwithstanding (pagenavigator.cpp, filterEdgeTouch). With one, the strip is in
// the scroller's arena, and the scroller leaves the touch to a grabber that kept its grab
// on an earlier move (platformscroller.cpp, eventFilter), which the navigator then respects
// (edgeMove: the scroller still follows the touch).
void SwipeRowTest::edgeSwipe_backSwipeWinsUnlessRowKeptEarlierInScrollerArena()
{
    QFETCH(bool, declares);
    QFETCH(Rule, rule);
    QFETCH(int, step);
    QFETCH(bool, rowWins);
    make(declares, rule, false);
    SwipeRowStandIn *r = row(2);
    const QPoint start(10, 150);
    press(start);
    QCOMPARE(r->presses, 1); // pressAtOnce
    const QPoint end = drag(start, QPoint(step, 0), 120 / step);
    const bool backSwipe = m_navigator->userGestureInProgress();
    qInfo().noquote() << QString("edge swipe: %1; back swipe %2").arg(describe(r)).arg(backSwipe);
    QCOMPARE(backSwipe, !rowWins);
    QCOMPARE(r->cancels, rowWins ? 0 : 1);
    QCOMPARE(r->keepTouchGrab(), rowWins);
    QVERIFY(!listDragging());
    QTest::qWait(60);
    release(end);
    QCOMPARE(r->releases, rowWins ? 1 : 0);
    QCOMPARE(contentY(), 0.0);
    QTRY_VERIFY(!m_navigator->running()); // the page may go: r and the list with it
}

void SwipeRowTest::edgeSwipeOnTheHandle_backSwipeWinsUnlessScrollerDeclared_data()
{
    QTest::addColumn<bool>("declares");
    QTest::newRow("no scroller declared") << false;
    QTest::newRow("page declares its scroller") << true;
}

// The same swipe from x 10 where the handle (x 0 to 52) lies under the finger: its
// preventStealing does not hold the navigator's own filter back, which takes the touch on
// the second move (24 > slop); with a declared scroller the handle keeps it.
void SwipeRowTest::edgeSwipeOnTheHandle_backSwipeWinsUnlessScrollerDeclared()
{
    QFETCH(bool, declares);
    make(declares, SwipeRowStandIn::DragFilter);
    QQuickItem *h = handle(2);
    SwipeRowStandIn *r = row(2);
    const QPoint start(10, 150);
    press(start);
    QCOMPARE(count(h, "presses"), 1);
    const QPoint end = drag(start, QPoint(12, 0), 10);
    const bool backSwipe = m_navigator->userGestureInProgress();
    qInfo("edge swipe on the handle: handle moves %d, cancels %d; back swipe %d",
          count(h, "moves"), count(h, "cancels"), backSwipe);
    QCOMPARE(backSwipe, !declares);
    QCOMPARE(count(h, "cancels"), declares ? 0 : 1);
    QCOMPARE(count(h, "moves"), declares ? 10 : 1);
    QTest::qWait(60);
    release(end);
    QCOMPARE(count(h, "releases"), declares ? 1 : 0);
    QCOMPARE(r->presses, 0);
    QTRY_VERIFY(!m_navigator->running());
}

// ---------------------------------------------------------------- taps and the handle

// pressed at the touch down (pressAtOnce), clicked at the lift
void SwipeRowTest::tap_rowPressedAtOnceAndClicked()
{
    QFETCH(Rule, rule);
    make(false, rule);
    SwipeRowStandIn *r = row(2);
    press(QPoint(120, 150));
    QCOMPARE(r->presses, 1);
    release(QPoint(120, 150));
    QCOMPARE(r->clicks, 1);
    QCOMPARE(r->cancels, 0);
    QCOMPARE(contentY(), 0.0);
    QVERIFY(!listDragging());
}

void SwipeRowTest::handleVerticalDrag_handleKeepsTouch()
{
    make(false, SwipeRowStandIn::DragFilter);
    QQuickItem *h = handle(2);
    SwipeRowStandIn *r = row(2);
    const QPoint start(30, 150);
    press(start);
    QCOMPARE(count(h, "presses"), 1);
    const QPoint end = drag(start, QPoint(0, 10), 10);
    QVERIFY(h->property("pressed").toBool());
    QVERIFY(!listDragging());
    release(end);
    QCOMPARE(count(h, "moves"), 10);
    QCOMPARE(count(h, "cancels"), 0);
    QCOMPARE(count(h, "releases"), 1);
    QCOMPARE(r->presses, 0);
    QCOMPARE(contentY(), 0.0);
}

// x 30 lies outside the strip (20): no back swipe either
void SwipeRowTest::handleHorizontalDrag_handleKeepsTouch()
{
    make(false, SwipeRowStandIn::DragFilter);
    QQuickItem *h = handle(2);
    SwipeRowStandIn *r = row(2);
    const QPoint start(30, 150);
    press(start);
    const QPoint end = drag(start, QPoint(10, 0), 10);
    QVERIFY(h->property("pressed").toBool());
    QVERIFY(!m_navigator->userGestureInProgress());
    QVERIFY(!listDragging());
    release(end);
    QCOMPARE(count(h, "moves"), 10);
    QCOMPARE(count(h, "cancels"), 0);
    QCOMPARE(count(h, "releases"), 1);
    QCOMPARE(r->presses, 0);
    QCOMPARE(contentY(), 0.0);
    QCOMPARE(m_navigator->depth(), 2);
}

// A first move of (12, -2), then the finger goes straight up. DragFilter keeps the grab
// after the first move only and lets it go on the second one, but the scroller left the
// touch at that second move for good (leaveTouch): the list does not scroll, and the row
// holds the touch without a keep. FirmOnly kept nothing: the list wins once the vertical
// travel passes the slop.
void SwipeRowTest::briefKeepThenVertical()
{
    QFETCH(Rule, rule);
    make(false, rule);
    SwipeRowStandIn *r = row(2);
    const QPoint start(120, 150);
    press(start);
    QPoint p = drag(start, QPoint(12, -2), 1);
    const bool keptFirst = r->keepTouchGrab();
    p = drag(p, QPoint(0, -15), 8);
    const bool keptAtEnd = r->keepTouchGrab();
    const bool scrolled = listDragging();
    QTest::qWait(60);
    release(p);
    qInfo().noquote() << QString("brief keep, then vertical: %1; kept after the first move %2, "
                                 "at the end %3; list %4, contentY %5")
                                 .arg(describe(r))
                                 .arg(keptFirst)
                                 .arg(keptAtEnd)
                                 .arg(scrolled ? "dragged" : "still")
                                 .arg(contentY());
    QVERIFY(!keptAtEnd);
    if (rule == SwipeRowStandIn::DragFilter) {
        QVERIFY(keptFirst);
        QVERIFY(!scrolled);
        QCOMPARE(contentY(), 0.0);
        QCOMPARE(r->cancels, 0);
        QCOMPARE(r->moves, 9);
        QCOMPARE(r->releases, 1);
        QCOMPARE(r->clicks, 0); // strayed
    } else {
        QVERIFY(!keptFirst);
        QVERIFY(scrolled);
        QVERIFY(contentY() > 0.0);
        QCOMPARE(r->cancels, 1);
    }
}

// ---------------------------------------------------------------- slow swipes

void SwipeRowTest::slowSwipe_rowKeepsTouch_data()
{
    QTest::addColumn<Rule>("rule");
    QTest::addColumn<int>("slopMs"); // time until the sideways travel passes the slop
    QTest::addColumn<int>("restMs"); // the finger rests this long before it moves
    for (const auto &[name, rule] : { std::pair { "DragFilter", SwipeRowStandIn::DragFilter },
                                      std::pair { "FirmOnly", SwipeRowStandIn::FirmOnly } }) {
        for (int ms : { 150, 300, 600, 1000 })
            QTest::addRow("%s %d ms", name, ms) << rule << ms << 0;
        QTest::addRow("%s rest 300 ms, then 150 ms", name) << rule << 150 << 300;
    }
}

// A finger that moves sideways slowly: 1 px per move, real waits between the moves, so that
// the travel passes the slop (19 px) after slopMs; then on to 120 px. The row must keep it.
void SwipeRowTest::slowSwipe_rowKeepsTouch()
{
    QFETCH(Rule, rule);
    QFETCH(int, slopMs);
    QFETCH(int, restMs);
    make(false, rule);
    SwipeRowStandIn *r = row(2);
    const QPoint start(120, 150);
    press(start);
    if (restMs > 0)
        QTest::qWait(restMs);
    const int gap = slopMs / 19;
    QPoint p = start;
    for (int i = 0; i < 120; ++i) {
        QTest::qWait(i < 19 ? gap : 8);
        p += QPoint(1, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, p);
    }
    const bool kept = r->keepTouchGrab();
    const bool listDrags = listDragging();
    release(p);
    qInfo().noquote() << "slow swipe:" << describe(r) << "list dragging" << listDrags;
    QVERIFY2(kept, qPrintable(describe(r)));
    QCOMPARE(r->cancels, 0);
    QCOMPARE(r->moves, 120);
    QCOMPARE(r->travel.x(), 120.0);
    QVERIFY(!listDrags);
    QCOMPARE(contentY(), 0.0);
}

// ---------------------------------------------------------------- exact positions

void SwipeRowTest::preciseAhead()
{
    QTest::addColumn<int>("first");
    QTest::addColumn<int>("step");
    QTest::addColumn<double>("ahead");
    for (const double ahead : { 0.1, 0.5, 0.9 }) {
        // Qt's travel lands on the slop (18) itself, where the exact one passes it an event
        // before Qt's does; with steps of 4 from 0 both pass it on the same event (20)
        for (const auto &[first, step] : { std::pair { 1, 1 }, std::pair { 2, 2 },
                                           std::pair { 3, 3 }, std::pair { 6, 6 },
                                           std::pair { 2, 4 }, std::pair { 4, 4 } }) {
            QTest::addRow("first %d, steps of %d, %.1f ahead", first, step, ahead)
                    << first << step << ahead;
        }
    }
}

void SwipeRowTest::exactTouch(QPoint at, QPointF ahead, QEventPoint::State state)
{
    if (m_ms == 0)
        m_ms = 1'000'000'000; // far from the clock of QTest's touches
    m_ms += 8;
    TouchPrecision::instance()->record(m_ms, QPointF(at) + ahead, double(m_ms));
    QWindowSystemInterface::TouchPoint point;
    point.id = 0;
    point.state = state;
    point.area = QRectF(m_view->mapToGlobal(QPointF(at)), QSizeF(0, 0));
    QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
            m_view.get(), m_ms, m_device, { point });
}

void SwipeRowTest::exactSwipe(int first, int step, double ahead)
{
    const QPointF half(ahead / 2, 0);
    QPoint p(120, 150);
    exactTouch(p, -half, QEventPoint::State::Pressed);
    p.rx() += first;
    for (;;) {
        QTest::qWait(8);
        exactTouch(p, half, QEventPoint::State::Updated);
        if (p.x() >= 240)
            break;
        p.rx() = std::min(p.x() + step, 240);
    }
}

// On iOS Qt delivers a touch at whole points, and TouchPrecision puts the finger's exact
// position, up to a point ahead, into the event before Qt Quick delivers it (0042): the
// scroller and the row both see the exact travel. A row that keeps its grab once its
// sideways travel passes the slop keeps the touch, also where the exact travel passes the
// slop an event before Qt's whole points would: the scroller's tap gives up, and its wait
// for the row's answer is spent, on the travel the content sees (0041).
void SwipeRowTest::preciseAhead_firmOnlyRowKeepsTouch()
{
    QFETCH(int, first);
    QFETCH(int, step);
    QFETCH(double, ahead);
    make(false, SwipeRowStandIn::FirmOnly);
    SwipeRowStandIn *r = row(2);
    exactSwipe(first, step, ahead);
    const bool kept = r->keepTouchGrab();
    const bool listDrags = listDragging();
    exactTouch(QPoint(240, 150), QPointF(ahead / 2, 0), QEventPoint::State::Released);
    qInfo().noquote() << "exact swipe:" << describe(r) << "list dragging" << listDrags;
    QVERIFY2(kept, qPrintable(describe(r)));
    QCOMPARE(r->cancels, 0);
    QCOMPARE(r->releases, 1);
    QCOMPARE(r->travel.x(), 120.0 + ahead); // the exact way, not Qt's 120
    QVERIFY(!listDrags);
    QCOMPARE(contentY(), 0.0);
}

// The same for a Slider whose touch drag threshold is the slop: it keeps its grab from the
// move whose travel passes it
void SwipeRowTest::preciseAhead_sliderKeepsTouch()
{
    QFETCH(int, first);
    QFETCH(int, step);
    QFETCH(double, ahead);
    make(false, SwipeRowStandIn::FirmOnly, true, true);
    QQuickItem *slider = row(2)->findChild<QQuickItem *>(QStringLiteral("slider"));
    QVERIFY(slider);
    exactSwipe(first, step, ahead);
    const bool pressed = slider->property("pressed").toBool();
    const bool listDrags = listDragging();
    const double value = slider->property("value").toDouble();
    exactTouch(QPoint(240, 150), QPointF(ahead / 2, 0), QEventPoint::State::Released);
    qInfo("exact swipe on a slider: pressed %d, value %.3f, list dragging %d", pressed, value,
          listDrags);
    QVERIFY(pressed);
    QVERIFY(!listDrags);
    QVERIFY(value > 0.5); // followed the finger: x 120 to 240 of 60 to 360
    QCOMPARE(contentY(), 0.0);
}

void SwipeRowTest::preciseAheadDiagonalSteeperThan45_listScrolls_data()
{
    QTest::addColumn<Rule>("rule");
    QTest::addColumn<int>("step");
    QTest::addColumn<double>("ahead");
    for (const auto &[name, rule] : { std::pair { "DragFilter", SwipeRowStandIn::DragFilter },
                                      std::pair { "FirmOnly", SwipeRowStandIn::FirmOnly } }) {
        // the vertical travel lands on the slop itself on the move on which DragFilter keeps
        // its grab (steps of 9: the second; of 18: the first); steps of 12 for comparison
        for (const int step : { 9, 18, 12 }) {
            for (const double ahead : { 0.1, 0.5, 0.9 }) {
                QTest::addRow("%s, steps of %d, %.1f ahead", name, step, ahead)
                        << rule << step << ahead;
            }
        }
    }
}

// Moves of (step, -step) from x 120, y 330 on row 5, the exact position `ahead` beyond Qt's
// upwards: on Qt's whole points a diagonal at 45 degrees, which goes to a DragFilter row
// (diagonalAt45_...), but the finger's exact way is steeper. The row and the scroller both
// see the exact way (0042), so both rules leave the touch to the list: DragFilter lets its
// grab go as the way is higher than wide, and no event finds the row and the list's slop on
// different travels.
void SwipeRowTest::preciseAheadDiagonalSteeperThan45_listScrolls()
{
    QFETCH(Rule, rule);
    QFETCH(int, step);
    QFETCH(double, ahead);
    make(false, rule);
    SwipeRowStandIn *r = row(5);
    const QPointF half(0, -ahead / 2);
    QPoint p(120, 330);
    exactTouch(p, -half, QEventPoint::State::Pressed);
    for (int i = 0; i < 6; ++i) {
        QTest::qWait(8);
        p += QPoint(step, -step);
        exactTouch(p, half, QEventPoint::State::Updated);
    }
    const bool listDrags = listDragging();
    QTest::qWait(60);
    exactTouch(p, half, QEventPoint::State::Released);
    qInfo().noquote() << "exact diagonal:" << describe(r) << "list dragging" << listDrags;
    QVERIFY2(listDrags, qPrintable(describe(r)));
    QCOMPARE(r->cancels, 1);
    QVERIFY(!r->dragging);
    QVERIFY(contentY() > 0.0);
}

// ---------------------------------------------------------------- sideways drag

bool SwipeRowTest::driftSwipe(QPointF start, int direction, double slopX, double drift)
{
    const bool exact = start != QPointF(start.toPoint());
    const auto touch = [&](QPointF at, QEventPoint::State state) {
        if (exact) {
            exactAt(at, state);
        } else if (state == QEventPoint::State::Pressed) {
            press(at.toPoint());
        } else if (state == QEventPoint::State::Released) {
            release(at.toPoint());
        } else {
            QTest::touchEvent(m_view.get(), m_device).move(0, at.toPoint());
        }
    };
    touch(start, QEventPoint::State::Pressed);
    QList<double> xs;
    for (int x = 1; x < slopX; ++x)
        xs.append(x);
    xs.append(slopX);
    for (int x = int(std::floor(slopX)) + 1; x <= 60; ++x)
        xs.append(x + slopX - std::floor(slopX));
    QPointF at = start;
    for (const double x : std::as_const(xs)) {
        QTest::qWait(8);
        at = start + QPointF(direction * x, x >= slopX ? -drift : 0);
        touch(at, QEventPoint::State::Updated);
    }
    const bool listDrags = listDragging();
    QTest::qWait(60);
    touch(at, QEventPoint::State::Released);
    return listDrags;
}

bool SwipeRowTest::listTakes(QPoint step, int n)
{
    const QPoint start(120, 150);
    press(start);
    const QPoint end = drag(start, step, n);
    const bool listDrags = listDragging();
    QTest::qWait(60);
    release(end);
    return listDrags;
}

// Without the mark, a row that keeps its grab only once its sideways travel passes the slop
// (FirmOnly, as the style's DragFilter keeps it from 18 on) loses a slow swipe that drifts by
// a point as it reaches 18 sideways: the tap gives up on the travel's length (18.03), the
// vertical drag is the last member left and takes the touch on the next move, before the row
// sees its travel pass the slop. Why rows that drag sideways need PlatformScroller.sidewaysDrag.
void SwipeRowTest::unmarkedSlowSwipeWithDrift_listTakesTouch()
{
    make(false, SwipeRowStandIn::FirmOnly);
    SwipeRowStandIn *r = row(2);
    const bool listDrags = driftSwipe(QPointF(120, 150), 1, 18, 1);
    qInfo().noquote() << "unmarked slow swipe with drift:" << describe(r);
    QVERIFY(listDrags);
    QCOMPARE(r->cancels, 1);
    QVERIFY(!r->dragging);
}

void SwipeRowTest::sidewaysSlowSwipeWithDrift_rowKeepsTouch_data()
{
    QTest::addColumn<Rule>("rule");
    QTest::addColumn<int>("direction");
    QTest::addColumn<double>("drift");
    for (const auto &[name, rule] : { std::pair { "DragFilter", SwipeRowStandIn::DragFilter },
                                      std::pair { "FirmOnly", SwipeRowStandIn::FirmOnly } }) {
        for (const int direction : { 1, -1 }) {
            for (const double drift : { 1.0, 6.0 }) {
                QTest::addRow("%s, %s, drift %.0f", name, direction > 0 ? "right" : "left",
                              drift)
                        << rule << direction << drift;
            }
        }
    }
}

// With the mark, the row is a sideways member of the arena from the press: the scroller
// leaves the touch on the move whose sideways travel passes the slop, the one on which the
// row starts its drag. Whole points, 1 point a move, a drift of 1 (or 6) at 18 sideways.
void SwipeRowTest::sidewaysSlowSwipeWithDrift_rowKeepsTouch()
{
    QFETCH(Rule, rule);
    QFETCH(int, direction);
    QFETCH(double, drift);
    make(false, rule, true, false, true);
    SwipeRowStandIn *r = row(2);
    const bool listDrags = driftSwipe(QPointF(direction > 0 ? 120 : 300, 150), direction, 18,
                                      drift);
    qInfo().noquote() << "marked slow swipe with drift:" << describe(r);
    QVERIFY2(!listDrags, qPrintable(describe(r)));
    QCOMPARE(r->cancels, 0);
    QCOMPARE(r->releases, 1);
    QVERIFY(r->dragging);
    QCOMPARE(r->travel.x(), direction * 60.0);
    QCOMPARE(contentY(), 0.0);
}

void SwipeRowTest::sidewaysExactSwipeInTheWindow_rowKeepsTouch_data()
{
    QTest::addColumn<Rule>("rule");
    QTest::addColumn<int>("direction");
    QTest::addColumn<double>("slopX");
    QTest::addColumn<double>("drift");
    for (const auto &[name, rule] : { std::pair { "DragFilter", SwipeRowStandIn::DragFilter },
                                      std::pair { "FirmOnly", SwipeRowStandIn::FirmOnly } }) {
        for (const int direction : { 1, -1 }) {
            // the travel's length passes 18 while its sideways part does not:
            // sqrt(324 - dy^2) < dx <= 18
            for (const auto &[slopX, drift] : { std::pair { 17.9, 2.0 },
                                                std::pair { 17.5, 4.5 },
                                                std::pair { 18.0, 0.5 } }) {
                QTest::addRow("%s, %s, dx %.1f with dy %.1f", name,
                              direction > 0 ? "right" : "left", slopX, drift)
                        << rule << direction << slopX << drift;
            }
        }
    }
}

// The same on exact positions (iOS, TouchPrecision): where the travel's length passes the
// slop at a sideways travel short of it, the window (sqrt(324 - dy^2), 18]
void SwipeRowTest::sidewaysExactSwipeInTheWindow_rowKeepsTouch()
{
    QFETCH(Rule, rule);
    QFETCH(int, direction);
    QFETCH(double, slopX);
    QFETCH(double, drift);
    QVERIFY(std::hypot(slopX, drift) > kSlop);
    make(false, rule, true, false, true);
    SwipeRowStandIn *r = row(2);
    const bool listDrags = driftSwipe(QPointF(direction > 0 ? 120.3 : 300.3, 150.4), direction,
                                      slopX, drift);
    qInfo().noquote() << "marked exact swipe:" << describe(r);
    QVERIFY2(!listDrags, qPrintable(describe(r)));
    QCOMPARE(r->cancels, 0);
    QCOMPARE(r->releases, 1);
    QVERIFY(r->dragging);
    QCOMPARE(contentY(), 0.0);
}

void SwipeRowTest::sidewaysFastSwipeWithDrift_rowKeepsTouch_data()
{
    QTest::addColumn<Rule>("rule");
    QTest::addColumn<QPoint>("step");
    for (const auto &[name, rule] : { std::pair { "DragFilter", SwipeRowStandIn::DragFilter },
                                      std::pair { "FirmOnly", SwipeRowStandIn::FirmOnly } }) {
        for (const QPoint step : { QPoint(6, -1), QPoint(9, 2), QPoint(12, -2),
                                   QPoint(-8, -1), QPoint(-12, 2) }) {
            QTest::addRow("%s, steps of (%d, %d)", name, step.x(), step.y()) << rule << step;
        }
    }
}

// A fast sideways swipe, 6 to 12 points a move, that drifts vertically
void SwipeRowTest::sidewaysFastSwipeWithDrift_rowKeepsTouch()
{
    QFETCH(Rule, rule);
    QFETCH(QPoint, step);
    make(false, rule, true, false, true);
    SwipeRowStandIn *r = row(2);
    const bool listDrags = listTakes(step, 8);
    qInfo().noquote() << "marked fast swipe:" << describe(r);
    QVERIFY2(!listDrags, qPrintable(describe(r)));
    QCOMPARE(r->cancels, 0);
    QVERIFY(r->dragging);
    QCOMPARE(contentY(), 0.0);
}

// At 45 degrees the mark changes nothing (diagonalAt45_...): the vertical drag wins a tie
// with the row's sideways travel, so a row that keeps its grab only from the slop on loses
// to the list, while DragFilter's brief keep of the first move still gets the touch first
void SwipeRowTest::sidewaysDiagonalAt45_asUnmarked()
{
    QFETCH(Rule, rule);
    make(false, rule, true, false, true);
    SwipeRowStandIn *r = row(2);
    const bool listDrags = listTakes(QPoint(12, -12), 6);
    qInfo().noquote() << "marked diagonal at 45:" << describe(r);
    if (rule == SwipeRowStandIn::DragFilter) {
        QVERIFY(!listDrags);
        QCOMPARE(r->cancels, 0);
        QVERIFY(r->dragging);
        QCOMPARE(contentY(), 0.0);
    } else {
        QVERIFY(listDrags);
        QCOMPARE(r->cancels, 1);
        QVERIFY(!r->dragging);
        QVERIFY(contentY() > 0.0);
    }
}

// A vertical drag on a marked row scrolls the list
void SwipeRowTest::sidewaysVerticalDrag_listScrolls()
{
    QFETCH(Rule, rule);
    make(false, rule, true, false, true);
    SwipeRowStandIn *r = row(2);
    const bool listDrags = listTakes(QPoint(1, -15), 10);
    qInfo().noquote() << "marked vertical drag:" << describe(r);
    QVERIFY(listDrags);
    QCOMPARE(r->cancels, 1);
    QVERIFY(contentY() > 100.0);
}

void SwipeRowTest::sidewaysRowThatCannotSwipe_listTakesTouch_data()
{
    QTest::addColumn<bool>("slow");
    QTest::addColumn<bool>("thenVertical");
    for (const bool slow : { true, false }) {
        for (const bool thenVertical : { true, false }) {
            QTest::addRow("%s, %s", slow ? "slow" : "fast",
                          thenVertical ? "then vertical" : "then lifted")
                    << slow << thenVertical;
        }
    }
}

// A marked row that cannot be swiped (no side to reveal, or disabled actions) refuses the
// drag: it never keeps its grab. The scroller waits for its answer until the vertical travel
// passes the slop (0043): a sideways swipe alone moves nothing; then the vertical drag takes
// the touch and the row is canceled, so the touch is not left to nobody. Lifted before that,
// the row is canceled too, with no click.
void SwipeRowTest::sidewaysRowThatCannotSwipe_listTakesTouch()
{
    QFETCH(bool, slow);
    QFETCH(bool, thenVertical);
    make(false, SwipeRowStandIn::FirmOnly, true, false, true, false);
    SwipeRowStandIn *r = row(2);
    QPoint p(120, 150);
    press(p);
    if (slow) {
        for (int x = 1; x <= 30; ++x) {
            QTest::qWait(8);
            p = QPoint(120 + x, x >= 18 ? 149 : 150);
            QTest::touchEvent(m_view.get(), m_device).move(0, p);
        }
    } else {
        p = drag(p, QPoint(10, 2), 6);
    }
    qInfo().noquote() << "marked row that cannot swipe, sideways:" << describe(r);
    QVERIFY2(!listDragging(), qPrintable(describe(r)));
    QCOMPARE(r->cancels, 0);
    if (thenVertical) {
        p = drag(p, QPoint(0, -10), 4);
        QVERIFY2(listDragging(), qPrintable(describe(r)));
        QCOMPARE(r->cancels, 1);
    }
    QTest::qWait(60);
    release(p);
    qInfo().noquote() << "marked row that cannot swipe, at the end:" << describe(r);
    QCOMPARE(r->cancels, 1);
    QCOMPARE(r->releases, 0);
    QCOMPARE(r->clicks, 0);
    QVERIFY(!r->dragging);
}

// A row marked with sidewaysDrag only, not with pressAtOnce: its press is held. A fast swipe
// passes the slop sideways before the press timeout; the held press goes to the row first,
// then the move, and the row keeps the touch
void SwipeRowTest::sidewaysWithoutPressAtOnce_rowKeepsTouch()
{
    QFETCH(Rule, rule);
    make(false, rule, false, false, true, true, false);
    SwipeRowStandIn *r = row(2);
    const bool listDrags = listTakes(QPoint(9, 2), 8);
    qInfo().noquote() << "marked fast swipe, press held:" << describe(r);
    QVERIFY2(!listDrags, qPrintable(describe(r)));
    QCOMPARE(r->presses, 1);
    QCOMPARE(r->cancels, 0);
    QVERIFY(r->dragging);
    QCOMPARE(contentY(), 0.0);
}

// A row marked with sidewaysDrag only, its press held, on exact positions (iOS, 0042). The
// fast swipe passes the slop sideways before the press timeout; the scroller sends the held
// press to the row, then the move: the move reaches the row at its own exact position, not
// at the press's (a replayed press is no new touch)
void SwipeRowTest::sidewaysWithoutPressAtOnceExact_rowKeepsTouch()
{
    QFETCH(Rule, rule);
    make(false, rule, false, false, true, true, false);
    SwipeRowStandIn *r = row(2);
    QPointF at(120.3, 150.4);
    exactAt(at, QEventPoint::State::Pressed);
    for (int i = 0; i < 8; ++i) {
        QTest::qWait(8);
        at += QPointF(9, 2);
        exactAt(at, QEventPoint::State::Updated);
    }
    const bool listDrags = listDragging();
    QTest::qWait(60);
    exactAt(at, QEventPoint::State::Released);
    qInfo().noquote() << "marked fast exact swipe, press held:" << describe(r);
    QVERIFY2(!listDrags, qPrintable(describe(r)));
    QCOMPARE(r->presses, 1);
    QCOMPARE(r->cancels, 0);
    QVERIFY(r->dragging);
    QVERIFY2(std::abs(r->travel.x() - 72.0) < 1e-6, qPrintable(describe(r)));
}

// A quick tap on exact positions, lifted before the press timeout: the held press goes to the
// row from the scroller's filter of the release, and the release follows at its own exact
// place, not at the press's
void SwipeRowTest::exactTapLiftedBeforeTimeout_rowGetsTheRelease()
{
    make(false, SwipeRowStandIn::DragFilter, false, false, false, true, false);
    SwipeRowStandIn *r = row(2);
    const QPointF press(120.3, 150.4), lift(123.6, 151.7);
    exactAt(press, QEventPoint::State::Pressed);
    QTest::qWait(8);
    exactAt(lift, QEventPoint::State::Updated);
    QTest::qWait(8);
    exactAt(lift, QEventPoint::State::Released);
    qInfo().noquote() << "exact quick tap:" << describe(r);
    QCOMPARE(r->presses, 1);
    QCOMPARE(r->releases, 1);
    QCOMPARE(r->clicks, 1);
    const QPointF expected = r->mapFromScene(lift);
    QVERIFY2(QLineF(r->releasedAt, expected).length() < 1e-6,
             qPrintable(QStringLiteral("released at (%1, %2), expected (%3, %4)")
                                .arg(r->releasedAt.x())
                                .arg(r->releasedAt.y())
                                .arg(expected.x())
                                .arg(expected.y())));
}

void SwipeRowTest::replayedPress_noSecondArenaNoHold_data()
{
    QTest::addColumn<bool>("atOnce");
    QTest::addColumn<bool>("exact");
    QTest::addColumn<bool>("hold");
    QTest::addColumn<bool>("consume");
    for (const bool atOnce : { true, false }) {
        for (const bool exact : { false, true }) {
            for (const bool hold : { false, true }) {
                for (const bool consume : { false, true }) {
                    QTest::addRow("%s, %s, %s, %s", atOnce ? "pressAtOnce" : "press held",
                                  exact ? "exact" : "whole points",
                                  hold ? "held still, then lifted" : "lifted early",
                                  consume ? "press held back from Qt Quick" : "press seen")
                            << atOnce << exact << hold << consume;
                }
            }
        }
    }
}

// An item in the row that held the press back sends it to the window again (the style's
// SwipeArea, which keeps the press from Qt Quick: `consume`): on an early lift from inside
// the release, press and release; when held still, the press alone, later. The copy is not
// spontaneous: the scroller opens no arena for it and does not hold it again, the row is
// clicked once, and the finger's exact track is not wound back to the press
void SwipeRowTest::replayedPress_noSecondArenaNoHold()
{
    QFETCH(bool, atOnce);
    QFETCH(bool, exact);
    QFETCH(bool, hold);
    QFETCH(bool, consume);
    make(false, SwipeRowStandIn::DragFilter, false, false, false, true, atOnce);
    SwipeRowStandIn *r = row(2);
    ForeignReplay replay;
    m_view->installEventFilter(&replay);
    bool heldAgain = false, secondArena = false;
    replay.probe = [&] {
        heldAgain = heldAgain || scrollerHolds();
        // early lift: the touch has ended for the scroller; held: it still follows the
        // first press if it got it
        secondArena = secondArena || ((consume || !hold) && scrollerTracks());
    };
    replay.onLift = !hold;
    replay.consume = consume;
    const QPointF start(120.3, 150.4);
    const auto touch = [&](QPointF at, QEventPoint::State state) {
        if (exact) {
            exactAt(at, state);
        } else if (state == QEventPoint::State::Pressed) {
            press(at.toPoint());
        } else if (state == QEventPoint::State::Released) {
            release(at.toPoint());
        } else {
            QTest::touchEvent(m_view.get(), m_device).move(0, at.toPoint());
        }
    };
    touch(start, QEventPoint::State::Pressed);
    QPointF at = start;
    if (hold) {
        QTest::qWait(8);
        at += QPointF(3.3, 0);
        touch(at, QEventPoint::State::Updated);
        QTest::qWait(150); // past the press timeout
        m_ms += 142;       // the exact clock: 150 ms with the 8 of the next touch
        replay.replayNow();
        QTest::qWait(8);
        at += QPointF(3.3, 0);
        touch(at, QEventPoint::State::Updated);
        if (exact) {
            // Qt's velocity: 0.7 of the last way over the time since the event before, the
            // move before the rest; a track wound back to the press would give 0.7 of 6.6 pt
            // over 158 ms
            const float expected = 0.7f * 3.3f / 150.0f * 1000.0f;
            QVERIFY2(std::abs(r->velocity.x() - expected) < 1e-2,
                     qPrintable(QStringLiteral("velocity %1, expected %2")
                                        .arg(r->velocity.x())
                                        .arg(expected)));
        }
    } else {
        QTest::qWait(30);
    }
    touch(at, QEventPoint::State::Released);
    qInfo().noquote() << "replayed press:" << describe(r) << "raw presses" << r->rawPresses;
    QVERIFY(!heldAgain);
    QVERIFY(!secondArena);
    QVERIFY(!scrollerHolds());
    QVERIFY(!scrollerTracks());
    QCOMPARE(r->presses, 1);
    QCOMPARE(r->clicks, 1);
    QCOMPARE(r->cancels, 0);
    QTest::qWait(150); // no press held back comes later
    QCOMPARE(r->presses, 1);
    QCOMPARE(r->clicks, 1);
    m_view->removeEventFilter(&replay);
}

// HeldPresses counts the fingers the system reports. An item that sends the press again from
// inside the release (and lets the release go on) leaves no finger behind that a change of
// page would cancel
void SwipeRowTest::replayedPressIsNoFingerForThePageChange()
{
    make(false, SwipeRowStandIn::DragFilter);
    SwipeRowStandIn *r = row(2);
    ForeignReplay replay;
    replay.onLift = true;
    replay.pressOnly = true;
    m_view->installEventFilter(&replay);
    press(QPoint(120, 150));
    QTest::qWait(30);
    release(QPoint(120, 150));
    QCOMPARE(r->clicks, 1);
    QVERIFY(m_navigator->push(m_page.get(), {}, true));
    qInfo("cancels to the window after the change of page: %d", replay.cancels);
    QCOMPARE(replay.cancels, 0);
    m_view->removeEventFilter(&replay);
}

void SwipeRowTest::sidewaysContract_data()
{
    QTest::addColumn<int>("lateBy");
    QTest::addColumn<QString>("motion");
    QTest::addColumn<bool>("rowWins");
    for (const int lateBy : { 0, 1, 2 }) {
        for (const char *motion : { "slow, drift 1", "fast (9, 2)", "fast (-12, 2)" })
            QTest::addRow("late by %d, %s", lateBy, motion) << lateBy << QString(motion) << true;
        for (const char *motion : { "45 degrees", "vertical" })
            QTest::addRow("late by %d, %s", lateBy, motion) << lateBy << QString(motion) << false;
    }
}

// The contract of sidewaysDrag (0043): a marked row that keeps its grab only once its own
// sideways travel passes the slop (FirmOnly) gets the touch also when it keeps it a move or
// two later, as a row that decides a frame late or sees only every other move does (Qt
// Quick's touch compression: run as swiperow-compressed too). The scroller waits for it
// until it keeps its grab or the vertical travel passes the slop; a diagonal at 45 degrees
// and a vertical drag still go to the list.
void SwipeRowTest::sidewaysContract()
{
    QFETCH(int, lateBy);
    QFETCH(QString, motion);
    QFETCH(bool, rowWins);
    make(false, SwipeRowStandIn::FirmOnly, true, false, true);
    SwipeRowStandIn *r = row(2);
    r->lateBy = lateBy;
    bool listDrags = false;
    if (motion == "slow, drift 1") {
        listDrags = driftSwipe(QPointF(120, 150), 1, 18, 1);
    } else if (motion == "fast (9, 2)") {
        listDrags = listTakes(QPoint(9, 2), 8);
    } else if (motion == "fast (-12, 2)") {
        const QPoint start(300, 150);
        press(start);
        const QPoint end = drag(start, QPoint(-12, 2), 8);
        listDrags = listDragging();
        QTest::qWait(60);
        release(end);
    } else if (motion == "45 degrees") {
        listDrags = listTakes(QPoint(12, -12), 6);
    } else {
        listDrags = listTakes(QPoint(1, -15), 10);
    }
    qInfo().noquote() << motion << "late by" << lateBy << ":" << describe(r);
    if (rowWins) {
        QVERIFY2(!listDrags, qPrintable(describe(r)));
        QCOMPARE(r->cancels, 0);
        QVERIFY(r->dragging);
        QCOMPARE(contentY(), 0.0);
    } else {
        QVERIFY2(listDrags, qPrintable(describe(r)));
        QCOMPARE(r->cancels, 1);
        QVERIFY(contentY() > 0.0);
    }
}

void SwipeRowTest::forwardedTouch_listScrolls_data()
{
    QTest::addColumn<bool>("sideways");
    QTest::newRow("pressAtOnce row") << false;
    QTest::newRow("sidewaysDrag row") << true;
}

// Touches that a host forwards to the window (QQuickWidget, an embedder on
// QQuickRenderControl) are not spontaneous, yet real: each comes with its own new timestamp.
// The scroller follows them as any touch: a vertical drag scrolls the list, a sideways one
// on a marked row goes to the row.
void SwipeRowTest::forwardedTouch_listScrolls()
{
    QFETCH(bool, sideways);
    make(false, SwipeRowStandIn::FirmOnly, true, false, sideways);
    SwipeRowStandIn *r = row(2);
    Forwarder forwarder;
    qApp->installEventFilter(&forwarder);
    const bool listDrags = listTakes(QPoint(0, -10), 8);
    qInfo().noquote() << "forwarded vertical drag:" << describe(r) << "contentY" << contentY();
    QVERIFY2(listDrags, qPrintable(describe(r)));
    QCOMPARE(r->cancels, 1);
    QVERIFY(contentY() > 0.0);
    if (sideways) {
        QTest::qWait(1500); // the fling ends
        SwipeRowStandIn *other = row(int(contentY() / 60) + 3);
        QVERIFY(other);
        const QPoint start(120, int(other->mapToScene(QPointF(0, 30)).y()));
        press(start);
        const QPoint end = drag(start, QPoint(9, 2), 8);
        const bool listTook = listDragging();
        QTest::qWait(60);
        release(end);
        qInfo().noquote() << "forwarded sideways swipe:" << describe(other);
        QVERIFY2(!listTook, qPrintable(describe(other)));
        QVERIFY(other->dragging);
        QCOMPARE(other->cancels, 0);
    }
    qApp->removeEventFilter(&forwarder);
}

// HeldPresses counts a forwarded finger: a change of page while it is down cancels it
void SwipeRowTest::forwardedPressIsAFingerForThePageChange()
{
    make(false, SwipeRowStandIn::DragFilter);
    SwipeRowStandIn *r = row(2);
    ForeignReplay counter; // counts the cancels to the window
    m_view->installEventFilter(&counter);
    Forwarder forwarder;
    qApp->installEventFilter(&forwarder);
    press(QPoint(120, 150));
    QVERIFY(m_navigator->push(m_page.get(), {}, true));
    qInfo("cancels to the window after the change of page: %d", counter.cancels);
    QVERIFY(counter.cancels >= 1);
    QCOMPARE(r->clicks, 0);
    release(QPoint(120, 150));
    qApp->removeEventFilter(&forwarder);
    m_view->removeEventFilter(&counter);
}

// sidewaysDrag has no effect on a pointer that comes as a mouse, a stylus too: the list takes
// a stylus's sideways drag on the same move on a marked row as on an unmarked one
void SwipeRowTest::stylusOnAMarkedRow_asUnmarked()
{
    const QPointingDevice pen("pen", 78, QInputDevice::DeviceType::Stylus,
                              QPointingDevice::PointerType::Pen,
                              QInputDevice::Capability::Position, 1, 1);
    const auto send = [&](QEvent::Type type, QPoint at) {
        const bool up = type == QEvent::MouseButtonRelease;
        QMouseEvent event(type, at, m_view->mapToGlobal(at),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          up ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier, &pen);
        QCoreApplication::sendEvent(m_view.get(), &event);
    };
    const auto takenAt = [&](bool sideways) {
        make(false, SwipeRowStandIn::FirmOnly, false, false, sideways);
        row(2)->takeMouse();
        const QPoint start(120, 150);
        send(QEvent::MouseButtonPress, start);
        int at = -1;
        QPoint p = start;
        for (int i = 1; i <= 10; ++i) {
            p += QPoint(4, 0);
            send(QEvent::MouseMove, p);
            if (at < 0 && listDragging())
                at = i;
        }
        send(QEvent::MouseButtonRelease, p);
        return at;
    };
    const int unmarked = takenAt(false);
    cleanup();
    init();
    const int marked = takenAt(true);
    qInfo("stylus: the list takes it on move %d unmarked, %d marked", unmarked, marked);
    QCOMPARE(marked, unmarked);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame; with
    // SWIPEROW_TOUCH_COMPRESSION set Qt Quick merges the moves of a frame (its default)
    if (!qEnvironmentVariableIsSet("SWIPEROW_TOUCH_COMPRESSION"))
        qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::SwipeRowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "swiperowtest.moc"
