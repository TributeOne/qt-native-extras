// SPDX-License-Identifier: BSD-3-Clause
// Tests of PlatformScroller against a ListView that moves its content itself: rows of
// different heights make the list re-estimate its contentHeight and originY while it
// scrolls, and the list's layout pass puts an overscrolled content back onto its bound
// (Flickable's Immediate fixup) and an in-range one onto a whole pixel. The scroller keeps its
// own position through those fixups and roundings while it owns the position,
// rebuilds a fling or a spring when the bounds change, and lets a move of the application
// win. Frames are run by hand (test mode), and after each frame the list's layout pass runs
// explicitly (ensurePolished), as the window's polish pass would run it. Runs offscreen.
#include "flickablevelocity_p.h"
#include "flutterphysics.h"
#include "platformscroller.h"

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>

using namespace flutter;

namespace NativeExtras {

// 300 rows, every fifth 190 lp high, the others 48 lp, in a 600 lp list; the header's height
// is a property of the list
static const char *const kScene = R"(
import QtQuick

ListView {
    property real headerHeight: 0

    width: 400
    height: 600
    model: 300
    header: Rectangle {
        width: 400
        height: ListView.view ? ListView.view.headerHeight : 0
        color: "red"
    }
    delegate: Rectangle {
        required property int index

        width: 400
        height: index % 5 == 0 ? 190 : 48
        color: index % 2 ? "white" : "gray"
    }
}
)";

// 300 rows of 56 and 71 lp (two of every five tall) in a 600 lp list: the list's estimate of
// its contentHeight, the mean height of the rows it has built times the count, changes by a
// fraction of a row whenever it builds a row
static const char *const kMixedScene = R"(
import QtQuick

ListView {
    width: 400
    height: 600
    model: 300
    delegate: Rectangle {
        required property int index

        width: 400
        height: index % 5 < 2 ? 71 : 56
        color: index % 2 ? "white" : "gray"
    }
}
)";

// the rows of kMixedScene, and a signal from each row the list builds
static const char *const kBuildScene = R"(
import QtQuick

ListView {
    signal built(int index)

    width: 400
    height: 600
    model: 300
    delegate: Rectangle {
        required property int index

        width: 400
        height: index % 5 < 2 ? 71 : 56
        color: index % 2 ? "white" : "gray"
        Component.onCompleted: ListView.view.built(index)
    }
}
)";

// a Flickable whose contentHeight grows on every change of contentY once `grow` is set: Qt
// rounds the content at once on each change of contentHeight (QQuickFlickable::setContentHeight,
// fixupY), also on each write-back
static const char *const kGrowScene = R"(
import QtQuick

Flickable {
    property bool grow: false

    width: 400
    height: 600
    contentHeight: 5000
    onContentYChanged: if (grow) contentHeight += 1
}
)";

// a frame at 120 Hz
constexpr double kFrameMs = 1000.0 / 120.0;

class TopEdgeTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void rowHeightChangeDuringOverscroll();
    void headerHeightChangeDuringOverscroll();
    void boundChangeDuringSpring();
    void flingIntoTop_data();
    void flingIntoTop();
    void rowHeightChangeDuringBottomOverscroll_data();
    void rowHeightChangeDuringBottomOverscroll();
    void headerHeightChangeDuringBottomOverscroll();
    void flingIntoBottom_data();
    void flingIntoBottom();
    void appMoveDuringOverscroll_data();
    void appMoveDuringOverscroll();
    void appMoveDuringFling_data();
    void appMoveDuringFling();
    void appMoveToSameEdgeKeepsSpring();
    void appMoveInLayoutPassAtBottom();
    void appMoveDuringHoldSettlesQueued();
    void roundingDuringFling_data();
    void roundingDuringFling();
    void roundingDuringDrag();
    void roundingDuringHold();
    void roundingWhileIdleStands();
    void secondWriteBack();
    void writeBacksStopAtTheBound();
    void buildsAheadOfTheMove_data();
    void buildsAheadOfTheMove();
    void listSignalsNoMovement();
    void velocityFollowsTheScroller();

protected slots:
    // appMoveInLayoutPassAtBottom: the application's handler of contentYChanged, which
    // moves the list when Qt's fixup comes in the layout pass
    void moveOnForeignChange();

private:
    double contentY() const { return m_list->property("contentY").toDouble(); }
    bool flinging() const { return m_s->m_activity == PlatformScroller::Activity::Ballistic; }
    bool idle() const { return m_s->m_activity == PlatformScroller::Activity::Idle; }
    // the list's layout pass, which the window's polish pass would run in this frame
    void layout() { m_list->ensurePolished(); }
    // the position the scroller writes in the frame at frameTime (as frameTick computes it)
    double positionAt(double frameTime) const
    {
        const double start = qIsNaN(m_s->m_simStart) ? frameTime : m_s->m_simStart;
        return m_s->m_sim->x(std::round((frameTime - start) * 1000.0) / 1e6);
    }
    // one frame: the scroller's tick, then the layout pass; returns what the scroller wrote
    double frame(int n)
    {
        const double t = n * kFrameMs;
        const double wrote = positionAt(t);
        m_s->frameTick(t);
        layout();
        return wrote;
    }
    // frames from n until the scroller is idle; returns the frame it went idle in
    int runToIdle(int n)
    {
        for (; n < 2000 && flinging(); ++n)
            frame(n);
        return n;
    }
    // a spring back from `overscroll` lp past the bottom
    void springFromBottom(double overscroll)
    {
        QMetaObject::invokeMethod(m_list, "positionViewAtEnd");
        layout();
        m_s->setPixels(m_s->maxExtent() + overscroll);
        m_s->goBallistic(0.0);
        QVERIFY(flinging());
    }
    // every frame until idle shows the scroller's position; returns whether it went past `past`
    // (-1: the top, 1: the bottom); `change` runs after the frame `changeAt`
    bool checkFrames(int n, int past, int changeAt = -1, const std::function<void()> &change = {});
    // the scroller's counts of Qt's fixups and roundings and its write-backs, from zero
    void resetCounts();
    // the frame n shows what the scroller wrote, and each fixup or rounding was undone by one
    // write-back that caused no other (warns and returns false if not)
    bool frameIsScrollers(int n, double wrote);
    // a spring back from `overscroll` lp past the top
    void springFromTop(double overscroll)
    {
        m_s->setPixels(m_s->minExtent() - overscroll);
        m_s->goBallistic(0.0);
        QVERIFY(flinging());
    }
    // one frame or one step of a drag after real time, as on a screen: a list that built a row
    // in view puts off building ahead to a timer, which runs in that time. Returns how many rows the
    // list built in it that are in view: rows built late, in the frame that shows them. All
    // rows it built, also in the wait, count in m_builtCount.
    int lateRows(const std::function<void()> &step);
    // the list of the scene `qml` in the view, with a scroller on it
    void load(const char *qml);
    QQuickItem *row(int index) const;
    // the first row whose top is at least `below` lp under the top of the view
    QQuickItem *rowInView(double below) const;
    void startFling(int index, double velocity);
    // calls the application's move `how`: "beginning", "index" (row 50 at the beginning) or
    // "contentY" (a plain write of 1000)
    void appMove(const QString &how);

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_list = nullptr;
    PlatformScroller *m_s = nullptr;
    std::unique_ptr<QSignalSpy> m_contentYChanges;
    std::unique_ptr<QSignalSpy> m_built; // kBuildScene: the rows built
    int m_builtCount = 0;                // lateRows: all rows built
    bool m_frameFailed = false; // checkFrames found a frame that was not the scroller's
    bool m_moveArmed = false;   // moveOnForeignChange moves at the next foreign change
    bool m_pendingAtMove = false; // the scroller had not judged that change yet
};

void TopEdgeTest::init()
{
    load(kScene);
}

void TopEdgeTest::load(const char *qml)
{
    cleanup();
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    QQmlComponent component(m_view->engine());
    component.setData(qml, QUrl("topedgetest.qml"));
    m_list = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_list, qPrintable(component.errorString()));
    m_list->setParentItem(m_view->contentItem());
    m_s = new PlatformScroller;
    m_s->setParent(m_list);
    m_s->setPhysics(PlatformScroller::Bouncing);
    m_s->setTarget(m_list);
    m_s->setPressThrough(true);
    // every change of contentY, the scroller's writes and the list's own moves
    m_contentYChanges = std::make_unique<QSignalSpy>(m_list, SIGNAL(contentYChanged()));
    QVERIFY(m_contentYChanges->isValid());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    layout();
    m_s->m_testMode = true; // frames by hand from here on
}

void TopEdgeTest::cleanup()
{
    m_built.reset();
    m_contentYChanges.reset();
    delete m_list;
    m_list = nullptr;
    m_view.reset();
}

QQuickItem *TopEdgeTest::row(int index) const
{
    const QQuickItem *content = m_list->property("contentItem").value<QQuickItem *>();
    const QList<QQuickItem *> items = content->childItems();
    for (QQuickItem *item : items) {
        const QVariant i = item->property("index");
        if (i.isValid() && i.toInt() == index)
            return item;
    }
    return nullptr;
}

QQuickItem *TopEdgeTest::rowInView(double below) const
{
    const QQuickItem *content = m_list->property("contentItem").value<QQuickItem *>();
    const double top = contentY() + below;
    QQuickItem *found = nullptr;
    for (QQuickItem *item : content->childItems()) {
        if (!item->property("index").isValid() || !item->isVisible() || item->y() < top)
            continue;
        if (!found || item->y() < found->y())
            found = item;
    }
    return found;
}

void TopEdgeTest::startFling(int index, double velocity)
{
    QMetaObject::invokeMethod(m_list, "positionViewAtIndex", Q_ARG(int, index), Q_ARG(int, 1));
    layout();
    m_s->goBallistic(velocity);
    QVERIFY(flinging());
}

void TopEdgeTest::appMove(const QString &how)
{
    if (how == u"beginning")
        QMetaObject::invokeMethod(m_list, "positionViewAtBeginning");
    else if (how == u"index")
        QMetaObject::invokeMethod(m_list, "positionViewAtIndex", Q_ARG(int, 50), Q_ARG(int, 0));
    else
        m_list->setProperty("contentY", 1000.0);
}

// A spring back from an overscroll at the top; the first row, which is in view, grows. The
// list's layout pass puts the content onto the top bound before it updates its
// contentHeight (QQuickItemViewPrivate::layout): the content stays where the scroller put
// it, and the spring ends at the top.
void TopEdgeTest::rowHeightChangeDuringOverscroll()
{
    springFromTop(80);
    frame(0);
    const double wrote = frame(1);
    QCOMPARE(contentY(), wrote);
    QQuickItem *first = row(0);
    QVERIFY(first);
    first->setHeight(first->height() + 30);
    layout();
    QCOMPARE(contentY(), wrote);
    QVERIFY(flinging());
    runToIdle(2);
    QVERIFY(qAbs(contentY() - m_s->minExtent()) < 0.5);
}

// The same with the header above the rows: its geometry change moves the top bound and puts
// the content onto it at once (QQuickItemViewPrivate::itemGeometryChanged)
void TopEdgeTest::headerHeightChangeDuringOverscroll()
{
    springFromTop(80);
    frame(0);
    const double wrote = frame(1);
    m_list->setProperty("headerHeight", 30.0);
    QCOMPARE(contentY(), wrote);
    layout();
    QCOMPARE(contentY(), wrote);
    QVERIFY(flinging());
}

// A spring back from an overscroll at the top; the header grows by 30, so the top bound
// moves up by 30. The spring is rebuilt for the new bound and ends there in one go, not at
// the old top first.
void TopEdgeTest::boundChangeDuringSpring()
{
    m_list->setProperty("headerHeight", 20.0);
    layout();
    springFromTop(80);
    for (int n = 0; n < 3; ++n)
        frame(n);
    m_list->setProperty("headerHeight", 50.0);
    layout();
    const double top = m_s->minExtent();
    double last = contentY();
    for (int n = 3; n < 2000 && flinging(); ++n) {
        frame(n);
        QVERIFY2(contentY() >= last, "the spring went back up"); // towards the top only
        last = contentY();
    }
    QVERIFY(idle());
    QVERIFY(qAbs(contentY() - top) < 0.5);
}

// A fling from far down into the top, while the list re-estimates its bounds: every frame
// shows the scroller's position, every fixup or rounding of Qt's is undone by exactly one
// write-back and no write-back causes another (no write-back loop), and a fling that
// reached the top ends there.
void TopEdgeTest::flingIntoTop_data()
{
    QTest::addColumn<int>("index");
    QTest::addColumn<double>("velocity");
    for (int i : { 5, 10, 20, 40, 60 })
        for (double v : { -4000.0, -8000.0, -12000.0, -16000.0 })
            QTest::addRow("i%d v%d", i, int(v)) << i << v;
}

void TopEdgeTest::resetCounts()
{
    m_s->m_testFixups = 0;
    m_s->m_testRoundings = 0;
    m_s->m_testWriteBacks = 0;
    m_s->m_testSecondWriteBacks = 0;
    m_s->m_testNestedWriteBacks = 0;
}

bool TopEdgeTest::frameIsScrollers(int n, double wrote)
{
    const double shown = contentY();
    // setContentY ignores a change qFuzzyCompare takes for none (a part in 1e12)
    if (std::abs(shown - wrote) > 1e-9) {
        qWarning("frame %d: the scroller wrote %.17g, the list shows %.17g (min %g, max %g, %s)", n,
                 wrote, shown, m_s->minExtent(), m_s->maxExtent(),
                 flinging() ? "flinging" : idle() ? "idle" : "held or dragged");
        return false;
    }
    if (m_s->m_testWriteBacks != m_s->m_testFixups + m_s->m_testRoundings
        || m_s->m_testNestedWriteBacks != 0) {
        qWarning("frame %d: %d fixups, %d roundings, %d write-backs, %d nested write-backs", n,
                 m_s->m_testFixups, m_s->m_testRoundings, m_s->m_testWriteBacks,
                 m_s->m_testNestedWriteBacks);
        return false;
    }
    return true;
}

bool TopEdgeTest::checkFrames(int n, int past, int changeAt, const std::function<void()> &change)
{
    bool overscrolled = false;
    m_frameFailed = false;
    for (const int end = n + 2000; n < end && flinging(); ++n) {
        resetCounts();
        const double wrote = frame(n);
        if (n == changeAt) {
            change();
            layout();
        }
        overscrolled = overscrolled
                || (past < 0 ? wrote < m_s->minExtent() : wrote > m_s->maxExtent());
        if (!frameIsScrollers(n, wrote)) {
            m_frameFailed = true;
            return overscrolled;
        }
    }
    return overscrolled;
}

void TopEdgeTest::flingIntoTop()
{
    QFETCH(int, index);
    QFETCH(double, velocity);
    startFling(index, velocity);
    const bool overscrolled = checkFrames(0, -1);
    QVERIFY2(!m_frameFailed && idle(), "a frame was not the scroller's (see the warning)");
    if (overscrolled)
        QVERIFY2(qAbs(contentY() - m_s->minExtent()) < 0.5, "a fling into the top ended elsewhere");
}

// A spring back from an overscroll at the bottom; a row near the end, which is in view,
// grows or shrinks. The list's layout pass puts the content onto its new bottom bound before
// it sets the new contentHeight, so that bound is not yet the one the scroller reads.
void TopEdgeTest::rowHeightChangeDuringBottomOverscroll_data()
{
    QTest::addColumn<double>("change");
    QTest::newRow("grows") << 30.0;
    QTest::newRow("shrinks") << -30.0;
}

void TopEdgeTest::rowHeightChangeDuringBottomOverscroll()
{
    QFETCH(double, change);
    springFromBottom(80);
    QQuickItem *last = row(298);
    QVERIFY(last);
    const bool overscrolled
            = checkFrames(0, 1, 1, [&] { last->setHeight(last->height() + change); });
    QVERIFY(overscrolled);
    QVERIFY2(!m_frameFailed && idle(), "a frame was not the scroller's (see the warning)");
    QVERIFY2(qAbs(contentY() - m_s->maxExtent()) < 0.5, "the spring ended away from the bottom");
}

// The same with the header growing: the item view sets the new contentHeight
// (setContentHeight, its Immediate fixup) and then runs its own fixup
void TopEdgeTest::headerHeightChangeDuringBottomOverscroll()
{
    springFromBottom(80);
    const bool overscrolled
            = checkFrames(0, 1, 1, [&] { m_list->setProperty("headerHeight", 30.0); });
    QVERIFY(overscrolled);
    QVERIFY2(!m_frameFailed && idle(), "a frame was not the scroller's (see the warning)");
    QVERIFY2(qAbs(contentY() - m_s->maxExtent()) < 0.5, "the spring ended away from the bottom");
}

// A fling into the bottom, while the list re-estimates its bounds; in the rows with a row
// change, the row before the last changes its height in the frame the fling first goes past
// the bottom (the layout pass)
void TopEdgeTest::flingIntoBottom_data()
{
    QTest::addColumn<int>("index");
    QTest::addColumn<double>("velocity");
    QTest::addColumn<double>("change");
    for (int i : { 240, 260, 280 })
        for (double v : { 4000.0, 8000.0, 16000.0 })
            for (double c : { 0.0, 30.0, -30.0 })
                QTest::addRow("i%d v%d c%d", i, int(v), int(c)) << i << v << c;
}

void TopEdgeTest::flingIntoBottom()
{
    QFETCH(int, index);
    QFETCH(double, velocity);
    QFETCH(double, change);
    startFling(index, velocity);
    int n = 0;
    bool overscrolled = false;
    // up to the frame that first goes past the bottom
    for (; n < 2000 && flinging() && !overscrolled; ++n) {
        resetCounts();
        const double wrote = frame(n);
        overscrolled = wrote > m_s->maxExtent();
        if (overscrolled && change != 0.0) {
            QQuickItem *r = row(298);
            QVERIFY(r);
            r->setHeight(r->height() + change);
            layout();
        }
        QVERIFY2(frameIsScrollers(n, wrote), "a frame was not the scroller's (see the warning)");
    }
    overscrolled = checkFrames(n, 1) || overscrolled;
    QVERIFY2(!m_frameFailed && idle(), "a frame was not the scroller's (see the warning)");
    if (overscrolled)
        QVERIFY2(qAbs(contentY() - m_s->maxExtent()) < 0.5, "a fling into the bottom ended away");
}

// An overscroll spring (at the top, or at the bottom for the move to the beginning); the
// application moves the list: its position wins, the spring ends, nothing writes it back
void TopEdgeTest::appMoveDuringOverscroll_data()
{
    QTest::addColumn<QString>("how");
    QTest::newRow("positionViewAtBeginning") << QStringLiteral("beginning");
    QTest::newRow("positionViewAtIndex") << QStringLiteral("index");
    QTest::newRow("contentY") << QStringLiteral("contentY");
}

void TopEdgeTest::appMoveDuringOverscroll()
{
    QFETCH(QString, how);
    if (how == u"beginning") {
        // at the bottom: the move to the beginning lands on the other bound
        QMetaObject::invokeMethod(m_list, "positionViewAtEnd");
        layout();
        m_s->setPixels(m_s->maxExtent() + 80);
        m_s->goBallistic(0.0);
        QVERIFY(flinging());
    } else {
        springFromTop(80);
    }
    frame(0);
    frame(1);
    appMove(how);
    layout();
    const double moved = contentY();
    // judged at the latest at the scroller's next step, before it writes anything
    m_s->frameTick(2 * kFrameMs);
    layout();
    QVERIFY(idle());
    QCOMPARE(contentY(), moved);
    QVERIFY(moved >= m_s->minExtent() && moved <= m_s->maxExtent());
    if (how == u"contentY")
        QCOMPARE(moved, 1000.0);
    m_contentYChanges->clear();
    for (int n = 3; n < 10; ++n) {
        m_s->frameTick(n * kFrameMs);
        layout();
    }
    QCOMPARE(contentY(), moved);
    QCOMPARE(m_contentYChanges->count(), 0);
}

// The same during a fling in range: the application's position wins, the fling ends
void TopEdgeTest::appMoveDuringFling_data()
{
    appMoveDuringOverscroll_data();
}

void TopEdgeTest::appMoveDuringFling()
{
    QFETCH(QString, how);
    startFling(150, -3000.0);
    frame(0);
    frame(1);
    frame(2);
    QVERIFY(contentY() > m_s->minExtent() + 2000); // in range, far from both bounds
    appMove(how);
    layout();
    const double moved = contentY();
    m_s->frameTick(3 * kFrameMs);
    layout();
    QVERIFY(idle());
    QCOMPARE(contentY(), moved);
    if (how == u"contentY")
        QCOMPARE(moved, 1000.0);
    if (how == u"beginning")
        QCOMPARE(moved, m_s->minExtent());
    m_contentYChanges->clear();
    for (int n = 4; n < 10; ++n) {
        m_s->frameTick(n * kFrameMs);
        layout();
    }
    QCOMPARE(contentY(), moved);
    QCOMPARE(m_contentYChanges->count(), 0);
}

// The documented gap: a move of the application onto the same bound that an overscroll
// springs back to cannot be told from Qt's fixup. The spring goes on and ends at that bound.
void TopEdgeTest::appMoveToSameEdgeKeepsSpring()
{
    springFromTop(80);
    frame(0);
    const double wrote = frame(1);
    QMetaObject::invokeMethod(m_list, "positionViewAtBeginning");
    layout();
    QVERIFY(flinging());
    QCOMPARE(contentY(), wrote);
    runToIdle(2);
    QVERIFY(qAbs(contentY() - m_s->minExtent()) < 0.5);
}

void TopEdgeTest::moveOnForeignChange()
{
    if (!m_moveArmed || m_s->m_writing || m_s->m_writeBackDepth > 0)
        return;
    m_moveArmed = false;
    m_pendingAtMove = m_s->m_pending.has_value();
    m_list->setProperty("contentY", 1000.0);
}

// The application moves the list from its handler of contentYChanged while the layout pass
// puts an overscroll at the bottom onto Qt's new bound, that is in the moment the scroller
// reads stale bounds (originY re-estimated, contentHeight not yet set) and cannot judge
// Qt's change at once: the application's position wins, the spring ends.
void TopEdgeTest::appMoveInLayoutPassAtBottom()
{
    connect(m_list, SIGNAL(contentYChanged()), this, SLOT(moveOnForeignChange()));
    springFromBottom(80);
    frame(0);
    frame(1);
    QQuickItem *last = row(298);
    QVERIFY(last);
    m_moveArmed = true;
    last->setHeight(last->height() + 30);
    layout();
    QVERIFY(!m_moveArmed);
    QVERIFY(m_pendingAtMove); // the change came in the moment of the stale bounds
    QVERIFY(idle());
    QCOMPARE(contentY(), 1000.0);
    m_contentYChanges->clear();
    for (int n = 2; n < 10; ++n) {
        m_s->frameTick(n * kFrameMs);
        layout();
    }
    QCOMPARE(contentY(), 1000.0);
    QCOMPARE(m_contentYChanges->count(), 0);
}

// A move of the application while a finger holds the list (no frames, no moves): the
// queued call judges it, and the hold ends at the application's position
void TopEdgeTest::appMoveDuringHoldSettlesQueued()
{
    startFling(150, -3000.0);
    frame(0);
    frame(1);
    m_s->hold();
    QVERIFY(m_s->m_activity == PlatformScroller::Activity::Hold);
    m_list->setProperty("contentY", 1000.0);
    QVERIFY(m_s->m_pending.has_value());
    QTRY_VERIFY(idle());
    QCOMPARE(contentY(), 1000.0);
}

// A fling over rows of 56 and 71 lp: the list builds rows as it scrolls and changes its
// estimated contentHeight by a fraction of a row, and Flickable's Immediate fixup on that
// change puts the in-range position onto a whole pixel (QQuickFlickablePrivate::fixup). The
// scroller writes its position back at once: every frame shows exactly the simulation's
// position, never Qt's rounding of it. The same with Clamping physics, whose positions in
// range are written back the same way.
void TopEdgeTest::roundingDuringFling_data()
{
    QTest::addColumn<int>("index");
    QTest::addColumn<double>("velocity");
    QTest::addColumn<bool>("clamping");
    for (bool clamping : { false, true })
        for (int i : { 60, 150, 240 })
            for (double v : { -3000.0, 3000.0, -6000.0, 6000.0 })
                QTest::addRow("%s i%d v%d", clamping ? "clamping" : "bouncing", i, int(v))
                        << i << v << clamping;
}

void TopEdgeTest::roundingDuringFling()
{
    QFETCH(int, index);
    QFETCH(double, velocity);
    QFETCH(bool, clamping);
    load(kMixedScene);
    if (clamping)
        m_s->setPhysics(PlatformScroller::Clamping);
    startFling(index, velocity);
    QSignalSpy heights(m_list, SIGNAL(contentHeightChanged()));
    int changesInRange = 0;
    for (int n = 0; n < 2000 && flinging(); ++n) {
        resetCounts();
        heights.clear();
        double wrote = frame(n);
        if (clamping) // Clamping stops the fling at an edge, where the simulation goes on
            wrote = std::clamp(wrote, m_s->minExtent(), m_s->maxExtent());
        if (!heights.isEmpty() && wrote > m_s->minExtent() && wrote < m_s->maxExtent())
            ++changesInRange;
        QVERIFY2(frameIsScrollers(n, wrote), "a frame was not the scroller's (see the warning)");
        QVERIFY(std::abs(m_s->m_written - wrote) <= 1e-9);
    }
    QVERIFY(idle());
    QVERIFY2(changesInRange > 0, "no frame changed the contentHeight in range");
}

// A drag over the same rows, in steps that land on fractional positions while the list
// builds rows: after each step contentY is the position the drag wrote
void TopEdgeTest::roundingDuringDrag()
{
    load(kMixedScene);
    QMetaObject::invokeMethod(m_list, "positionViewAtIndex", Q_ARG(int, 150), Q_ARG(int, 1));
    layout();
    QVERIFY(m_s->startDrag(0));
    QSignalSpy heights(m_list, SIGNAL(contentHeightChanged()));
    int changes = 0;
    double target = contentY() + 0.3;
    for (int step = 0; step < 200; ++step) {
        resetCounts();
        heights.clear();
        target += step < 100 ? 13.37 : -13.37;
        QVERIFY(m_s->scrollTo(target));
        layout();
        changes += heights.isEmpty() ? 0 : 1;
        QVERIFY2(frameIsScrollers(step, target), "a step was not the scroller's (see the warning)");
    }
    QVERIFY(m_s->m_activity == PlatformScroller::Activity::Drag);
    QVERIFY2(changes > 0, "no step changed the contentHeight");
}

// A fling caught by a touch (hold); then a row in view grows, which changes the contentHeight:
// the list stays at the held position, also when that is not a whole pixel
void TopEdgeTest::roundingDuringHold()
{
    load(kMixedScene);
    startFling(150, -3000.0);
    int n = 0;
    for (; n < 3 || contentY() == std::round(contentY()); ++n)
        frame(n);
    QVERIFY(m_s->hold());
    QVERIFY(m_s->m_activity == PlatformScroller::Activity::Hold);
    const double held = contentY();
    QCOMPARE(m_s->m_written, held);
    QSignalSpy heights(m_list, SIGNAL(contentHeightChanged()));
    for (const double grow : { 0.4, 15.0, -7.3 }) {
        QQuickItem *r = rowInView(100);
        QVERIFY(r);
        resetCounts();
        heights.clear();
        r->setHeight(r->height() + grow);
        layout();
        QVERIFY(!heights.isEmpty());
        QVERIFY2(frameIsScrollers(n, held), "the hold was not kept (see the warning)");
    }
    QVERIFY(m_s->m_activity == PlatformScroller::Activity::Hold);
}

// An idle list owns its position: a change of the contentHeight lets Qt's rounding stand, and
// the scroller writes nothing
void TopEdgeTest::roundingWhileIdleStands()
{
    load(kMixedScene);
    QMetaObject::invokeMethod(m_list, "positionViewAtIndex", Q_ARG(int, 150), Q_ARG(int, 1));
    layout();
    m_list->setProperty("contentY", contentY() + 0.4);
    layout();
    QVERIFY(idle());
    QVERIFY(contentY() != std::round(contentY()));
    QQuickItem *r = rowInView(100);
    QVERIFY(r);
    resetCounts();
    m_contentYChanges->clear();
    QSignalSpy heights(m_list, SIGNAL(contentHeightChanged()));
    r->setHeight(r->height() + 15);
    layout();
    QVERIFY(!heights.isEmpty());
    QVERIFY(idle());
    QCOMPARE(contentY(), std::round(contentY()));
    QCOMPARE(m_contentYChanges->count(), 1); // Qt's rounding only
    QCOMPARE(m_s->m_testWriteBacks, 0);
    QCOMPARE(m_s->m_written, contentY());
}

int TopEdgeTest::lateRows(const std::function<void()> &step)
{
    m_built->clear();
    QTest::qWait(8); // also the list's buffer fill it put off to after the frame
    m_builtCount += int(m_built->size());
    m_built->clear();
    step();
    m_builtCount += int(m_built->size());
    layout();
    const double top = contentY(), bottom = top + m_list->height();
    int late = 0;
    for (const QList<QVariant> &args : std::as_const(*m_built)) {
        const QQuickItem *r = row(args.at(0).toInt());
        if (r && r->isVisible() && r->y() + r->height() > top && r->y() < bottom)
            ++late;
    }
    return late;
}

// A fling into the top where a write-back runs the building ahead that the list put off after a
// frame that built a row in view: that changes the estimated contentHeight, Qt rounds the
// content again, and a second write-back undoes it. Every frame shows the scroller's position.
void TopEdgeTest::secondWriteBack()
{
    startFling(10, -4000.0);
    int second = 0;
    for (int n = 0; n < 2000 && flinging(); ++n) {
        resetCounts();
        const double wrote = frame(n);
        second += m_s->m_testSecondWriteBacks;
        QVERIFY2(frameIsScrollers(n, wrote), "a frame was not the scroller's (see the warning)");
    }
    QVERIFY(idle());
    QVERIFY(second > 0);
}

// Qt rounds the content again on every write-back: the write-backs stop two deep, and Qt's last
// rounding stands
void TopEdgeTest::writeBacksStopAtTheBound()
{
    load(kGrowScene);
    m_list->setProperty("contentY", 1000.0);
    QVERIFY(m_s->startDrag(0));
    m_list->setProperty("grow", true);
    resetCounts();
    QVERIFY(m_s->scrollTo(1000.1));
    QCOMPARE(m_s->m_testRoundings, 3);
    QCOMPARE(m_s->m_testWriteBacks, 2);
    QCOMPARE(m_s->m_testSecondWriteBacks, 1);
    QCOMPARE(m_s->m_testNestedWriteBacks, 1);
    QCOMPARE(contentY(), 1000.0);
    QCOMPARE(m_s->m_writeBackDepth, 0);
}

// A fling or a drag of the scroller up or down a long list: the list builds each row before
// the frame that shows it (its cacheBuffer, the default), on both sides. The scroller moves
// the list by writing contentY, which tells Qt no velocity of its own: Qt then builds ahead
// below the view only, so every row that comes in at the top is built in the frame that
// shows it (QQuickListView::viewportMoved sets the side from Flickable's velocity).
void TopEdgeTest::buildsAheadOfTheMove_data()
{
    QTest::addColumn<bool>("fling");
    QTest::addColumn<bool>("up");
    QTest::addRow("fling up") << true << true;
    QTest::addRow("fling down") << true << false;
    QTest::addRow("drag up") << false << true;
    QTest::addRow("drag down") << false << false;
}

void TopEdgeTest::buildsAheadOfTheMove()
{
    QFETCH(bool, fling);
    QFETCH(bool, up);
    load(kBuildScene);
    m_built = std::make_unique<QSignalSpy>(m_list, SIGNAL(built(int)));
    QVERIFY(m_built->isValid());
    QMetaObject::invokeMethod(m_list, "positionViewAtIndex", Q_ARG(int, 150), Q_ARG(int, 0));
    layout();
    QTest::qWait(20); // the list's own buffer fill after the move
    int late = 0, judged = 0;
    m_builtCount = 0;
    const double sign = up ? -1.0 : 1.0;
    if (fling) {
        m_s->goBallistic(sign * 3000.0);
        QVERIFY(flinging());
        for (int n = 0; n < 100 && flinging(); ++n) {
            double wrote = 0;
            resetCounts();
            late += lateRows([&] { wrote = positionAt(n * kFrameMs); m_s->frameTick(n * kFrameMs); });
            judged += m_s->m_testFixups + m_s->m_testRoundings;
            QVERIFY2(frameIsScrollers(n, wrote), "a frame was not the scroller's (see the warning)");
        }
        QVERIFY(flinging());
    } else {
        QVERIFY(m_s->startDrag(0));
        double target = contentY();
        for (int step = 0; step < 100; ++step) {
            target += sign * 23.3;
            resetCounts();
            late += lateRows([&] { QVERIFY(m_s->scrollTo(target)); });
            judged += m_s->m_testFixups + m_s->m_testRoundings;
            QVERIFY2(frameIsScrollers(step, target), "a step was not the scroller's (see the warning)");
        }
    }
    qInfo("%d rows built, %d of them late; %d fixups and roundings of Qt's undone", m_builtCount,
          late, judged);
    QVERIFY(m_builtCount >= 15);
    // Up, the first frame of the move may build the row that comes in at the top: a list at rest
    // has built rows ahead below the view only (its own moves at rest have velocity 0,
    // QQuickListView::viewportMoved), and a frame that builds a row in view puts building ahead
    // off to a timer (QQuickItemViewPrivate::refill, bufferPause, Qt 6.11)
    QVERIFY2(late <= (up ? 1 : 0), qPrintable(QString::number(late)));
}

// The scroller's moves are no movement, flick or drag of the list's: the list tells none of
// those, only its velocity
void TopEdgeTest::listSignalsNoMovement()
{
    load(kBuildScene);
    m_built = std::make_unique<QSignalSpy>(m_list, SIGNAL(built(int)));
    QMetaObject::invokeMethod(m_list, "positionViewAtIndex", Q_ARG(int, 150), Q_ARG(int, 0));
    layout();
    const char *const quiet[] = {
        SIGNAL(movingChanged()),        SIGNAL(movingVerticallyChanged()),
        SIGNAL(movingHorizontallyChanged()), SIGNAL(movementStarted()),
        SIGNAL(movementEnded()),        SIGNAL(flickingChanged()),
        SIGNAL(flickingVerticallyChanged()), SIGNAL(flickStarted()),
        SIGNAL(flickEnded()),           SIGNAL(draggingChanged()),
        SIGNAL(draggingVerticallyChanged()), SIGNAL(dragStarted()),
        SIGNAL(dragEnded()),
    };
    std::vector<std::unique_ptr<QSignalSpy>> spies;
    for (const char *signal : quiet) {
        spies.push_back(std::make_unique<QSignalSpy>(m_list, signal));
        QVERIFY(spies.back()->isValid());
    }
    QSignalSpy vertical(m_list, SIGNAL(verticalVelocityChanged()));
    QSignalSpy horizontal(m_list, SIGNAL(horizontalVelocityChanged()));
    // a drag up and down, then a fling to its end
    QVERIFY(m_s->startDrag(0));
    double target = contentY();
    for (int step = 0; step < 40; ++step) {
        target += step < 20 ? -17.0 : 17.0;
        lateRows([&] { QVERIFY(m_s->scrollTo(target)); });
    }
    m_s->goBallistic(-2000.0);
    int n = 0;
    for (; n < 2000 && flinging(); ++n)
        lateRows([&] { m_s->frameTick(n * kFrameMs); });
    QVERIFY(idle());
    qInfo("verticalVelocityChanged %d, horizontalVelocityChanged %d over %d frames",
          int(vertical.size()), int(horizontal.size()), n);
    for (size_t i = 0; i < spies.size(); ++i)
        QVERIFY2(spies[i]->isEmpty(), quiet[i] + 1);
    QVERIFY(!vertical.isEmpty());
    // Qt tells both on every change of either (QQuickFlickablePrivate::updateVelocity)
    QCOMPARE(horizontal.size(), vertical.size());
    QCOMPARE(m_list->property("horizontalVelocity").toDouble(), 0.0);
}

// The list's velocity is the scroller's: a drag's direction (the drag tracks no speed), also
// when it turns, a fling's velocity, 0 while a touch holds the list and once it is idle
void TopEdgeTest::velocityFollowsTheScroller()
{
    load(kBuildScene);
    m_built = std::make_unique<QSignalSpy>(m_list, SIGNAL(built(int)));
    QMetaObject::invokeMethod(m_list, "positionViewAtIndex", Q_ARG(int, 150), Q_ARG(int, 0));
    layout();
    const auto velocity = [this] { return m_list->property("verticalVelocity").toDouble(); };
    QVERIFY(m_s->startDrag(0));
    double target = contentY();
    for (int step = 0; step < 5; ++step) {
        target += 20.3;
        QVERIFY(m_s->scrollTo(target));
        layout();
        QCOMPARE(velocity(), kDirectionOnlyVelocity);
    }
    target -= 20.3; // the drag turns
    QVERIFY(m_s->scrollTo(target));
    layout();
    QCOMPARE(velocity(), -kDirectionOnlyVelocity);
    QVERIFY(m_s->finishDrag(0.0)); // a lift without a fling: idle
    QVERIFY(idle());
    QCOMPARE(velocity(), 0.0);
    m_s->goBallistic(-2000.0);
    for (int n = 0; n < 20; ++n) {
        frame(n);
        if (n > 0) // frame 0 writes nothing
            QCOMPARE(velocity(), m_s->m_sim->dx(m_s->m_simLastT));
    }
    QVERIFY(velocity() < 0);
    // a touch catches the fling: the list stands
    QVERIFY(m_s->hold());
    QCOMPARE(velocity(), 0.0);
    QVERIFY(m_s->startDrag(0));
    QVERIFY(m_s->scrollTo(contentY() - 5.0));
    QCOMPARE(velocity(), -kDirectionOnlyVelocity);
    m_s->goBallistic(-2000.0);
    int n = 0;
    for (; n < 2000 && flinging(); ++n)
        frame(n);
    QVERIFY(idle());
    QCOMPARE(velocity(), 0.0);
}

} // namespace NativeExtras

QTEST_MAIN(NativeExtras::TopEdgeTest)
#include "topedgetest.moc"
