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
// The grab is let go at the release and at a cancel.
class SwipeRowStandIn : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(Rule rule MEMBER m_rule NOTIFY ruleChanged)

public:
    enum Rule { DragFilter, FirmOnly };
    Q_ENUM(Rule)

    SwipeRowStandIn() { setAcceptTouchEvents(true); }

    int presses = 0;
    int moves = 0;
    int releases = 0;
    int clicks = 0;
    int cancels = 0;
    // moves after which the grab was kept, the brief keeps included
    int keptMoves = 0;
    bool dragging = false;
    QPointF travel; // from the press, in the row's coordinates

signals:
    void ruleChanged();

protected:
    void touchEvent(QTouchEvent *event) override
    {
        for (const QEventPoint &point : event->points()) {
            switch (point.state()) {
            case QEventPoint::Pressed:
                if (m_down)
                    break;
                m_down = true;
                m_id = point.id();
                m_start = point.position();
                travel = {};
                m_strayed = false;
                dragging = false;
                ++presses;
                break;
            case QEventPoint::Updated:
                if (m_down && point.id() == m_id)
                    moved(point.position() - m_start);
                break;
            case QEventPoint::Released:
                if (m_down && point.id() == m_id) {
                    m_down = false;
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
        if (!dragging && std::abs(way.x()) > kSlop) {
            dragging = true;
            keep(true);
        } else if (!dragging && m_rule == DragFilter) {
            keep(std::abs(way.x()) >= std::abs(way.y())
                 && std::abs(way.x()) > QGuiApplication::styleHints()->startDragDistance());
        }
        keptMoves += keepTouchGrab();
    }
    void keep(bool on) { setKeepTouchGrab(on); }

    Rule m_rule = DragFilter;
    bool m_down = false;
    bool m_strayed = false;
    int m_id = -1;
    QPointF m_start;
};

// A page with a list of 100 swipeable rows, 60 high, scrolled by a PlatformScroller in
// pressThrough mode (bouncing physics, as PressThroughTest::addScroller makes it). Each row
// is marked with pressAtOnce and has a reorder handle, x 0 to 52, that keeps its finger
// (preventStealing) and is marked too. With `sliders`, a row holds a marked Slider instead,
// x 60 to 360, whose touch drag threshold is the slop. %1 is the page's declaration of its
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
            PlatformScroller.pressAtOnce: true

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
    void preciseAheadDiagonalAt45_dragFilterRowKeepsTouch_firmOnlyListScrolls_data();
    void preciseAheadDiagonalAt45_dragFilterRowKeepsTouch_firmOnlyListScrolls();

private:
    using Rule = SwipeRowStandIn::Rule;
    static void rules();
    static void preciseAhead();
    void make(bool declares, Rule rule, bool handles = true, bool sliders = false);
    SwipeRowStandIn *row(int index) const;
    QQuickItem *handle(int index) const;
    double contentY() const { return m_list->property("contentY").toDouble(); }
    bool listDragging() const { return m_scroller->property("dragging").toBool(); }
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
void SwipeRowTest::make(bool declares, Rule rule, bool handles, bool sliders)
{
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    const QString declaration = declares ? "property PlatformScroller scroller: listScroller" : "";
    m_page->setData(QString::fromLatin1(kPage).arg(declaration).toUtf8(),
                    QUrl("swiperowtest.qml"));
    const QVariantMap properties { { "rule", int(rule) },
                                   { "handles", handles },
                                   { "sliders", sliders } };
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

// On iOS Qt delivers a touch at whole points, and the scroller follows the finger's exact
// position (TouchPrecision), up to a point ahead. A row that keeps its grab once its own
// sideways travel, on Qt's positions, passes the slop keeps the touch, also where the exact
// travel passes the slop an event before Qt's: the scroller's tap gives up, and its wait for
// the row's answer is spent, on the travel the content sees.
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
    QCOMPARE(r->travel.x(), 120.0);
    QVERIFY(!listDrags);
    QCOMPARE(contentY(), 0.0);
}

// The same for a Slider whose touch drag threshold is the slop: it keeps its grab from the
// move whose travel on Qt's positions passes it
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

void SwipeRowTest::preciseAheadDiagonalAt45_dragFilterRowKeepsTouch_firmOnlyListScrolls_data()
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
// upwards: the diagonal at 45 degrees goes to a DragFilter row and to the list with FirmOnly,
// as without exact positions (diagonalAt45_...): the vertical drag's slop is judged on the
// travel the row sees, too
void SwipeRowTest::preciseAheadDiagonalAt45_dragFilterRowKeepsTouch_firmOnlyListScrolls()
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
    if (rule == SwipeRowStandIn::DragFilter) {
        QVERIFY2(!listDrags, qPrintable(describe(r)));
        QCOMPARE(r->cancels, 0);
        QCOMPARE(r->moves, 6);
        QVERIFY(r->dragging);
        QCOMPARE(contentY(), 0.0);
    } else {
        QVERIFY(listDrags);
        QCOMPARE(r->cancels, 1);
        QVERIFY(!r->dragging);
        QVERIFY(contentY() > 0.0);
    }
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::SwipeRowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "swiperowtest.moc"
