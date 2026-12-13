// SPDX-License-Identifier: BSD-3-Clause
// Tests of PlatformScroller's trackpad scrolling through wheel events with phases sent to a
// window, as Qt's macOS backend reports a two-finger scroll: ScrollBegin is the touch down,
// ScrollUpdate the drag, ScrollEnd the lift; the OS's momentum is dropped. Every test runs
// with and without pressThrough. Runs offscreen.
#include "flutterphysics.h"
#include "platformscroller.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QTest>
#include <QWheelEvent>

#include <memory>

using namespace flutter;

namespace NativeExtras {

// 100 rows of 60 lp in a 600 lp list: contentY runs from 0 to 5400
static const char *const kScene = R"(
import QtQuick
import QtQuick.Controls.Basic

ListView {
    width: 600
    height: 600
    model: 100
    delegate: Button {
        required property int index

        width: 600
        height: 60
        text: "Row " + index
    }
}
)";

class TrackpadTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase_data();
    void init();
    void cleanup();

    void dragScrollsWithoutSlop();
    void pulls_data();
    void pulls();
    void endFlingsWithMacOSPhysics();
    void overscrollHasFrictionAndSpringsBack();
    void beginStopsFling();
    void momentumAfterLastUpdateIsIgnored();
    void momentumAfterEndResumesFling();
    void touchGoesBackToNormalRate();
    void plainWheelClamps();
    void updateWithoutBeginClamps();

private:
    // a wheel event of Qt's macOS backend: pixelDelta = scrollingDelta, angleDelta twice that
    // (qnsview_mouse.mm); dy positive = the content follows the fingers down
    void wheel(Qt::ScrollPhase phase, int dy, quint64 timestamp)
    {
        const QPointF pos(300, 300);
        QWheelEvent ev(pos, m_view->mapToGlobal(pos), QPoint(0, dy), QPoint(0, dy * 2),
                       Qt::NoButton, Qt::NoModifier, phase, false,
                       Qt::MouseEventSynthesizedBySystem, m_trackpad);
        ev.setTimestamp(timestamp);
        QCoreApplication::sendEvent(m_view.get(), &ev);
    }
    // ScrollBegin at t0, then `count` ScrollUpdates of dy every 8 ms; returns the time of the last
    quint64 swipe(quint64 t0, int dy, int count)
    {
        wheel(Qt::ScrollBegin, 0, t0);
        quint64 t = t0;
        for (int i = 0; i < count; ++i) {
            t += 8;
            wheel(Qt::ScrollUpdate, dy, t);
        }
        return t;
    }
    // the fling Flutter starts on macOS for that swipe, lifted at liftTs at `pixels`
    std::optional<BouncingScrollSimulation> expectedFling(quint64 t0, int dy, int count,
                                                          quint64 liftTs, double pixels) const
    {
        MacOSVelocityTracker tracker;
        double pan = 0;
        tracker.addPosition(double(t0), 0, 0);
        for (int i = 1; i <= count; ++i) {
            pan += dy;
            tracker.addPosition(double(t0 + 8 * i), 0, pan);
        }
        const double finger = verticalFlingVelocity(tracker.estimate(double(liftTs)),
                                                    kBouncingMinFlingVelocity,
                                                    kMaxFlingVelocityFast);
        return createBallisticSimulation(pixels, m_s->minExtent(), m_s->maxExtent(), -finger,
                                         m_s->devicePixelRatio(), DecelerationRate::Fast);
    }
    double contentY() const { return m_list->property("contentY").toDouble(); }
    void setContentY(double y) { m_list->setProperty("contentY", y); }
    bool flinging() const { return m_s->m_activity == PlatformScroller::Activity::Ballistic; }
    bool dragging() const { return m_s->m_activity == PlatformScroller::Activity::Drag; }

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_list = nullptr;
    PlatformScroller *m_s = nullptr;
    QPointingDevice *m_trackpad = nullptr;
    QPointingDevice *m_touch = nullptr;
};

void TrackpadTest::initTestCase_data()
{
    QTest::addColumn<bool>("pressThrough");
    QTest::newRow("plain") << false;
    QTest::newRow("pressThrough") << true;
}

void TrackpadTest::init()
{
    if (!m_trackpad) {
        m_trackpad = new QPointingDevice("test trackpad", 4712, QInputDevice::DeviceType::TouchPad,
                                         QPointingDevice::PointerType::Finger,
                                         QInputDevice::Capability::Position
                                                 | QInputDevice::Capability::PixelScroll,
                                         1, 0, QString(), QPointingDeviceUniqueId(), this);
        m_touch = QTest::createTouchDevice();
    }
    QFETCH_GLOBAL(bool, pressThrough);
    m_view = std::make_unique<QQuickView>();
    m_view->resize(600, 600);
    // not at the origin: the touches pass the scrollers' window filter, where a point's
    // scenePosition() is still the global one
    m_view->setPosition(200, 150);
    QQmlComponent component(m_view->engine());
    component.setData(kScene, QUrl("trackpadtest.qml"));
    m_list = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_list, qPrintable(component.errorString()));
    m_list->setParentItem(m_view->contentItem());
    m_s = new PlatformScroller;
    m_s->setParent(m_list);
    m_s->setPhysics(PlatformScroller::Bouncing);
    m_s->setTarget(m_list);
    m_s->setPressThrough(pressThrough);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void TrackpadTest::cleanup()
{
    delete m_list;
    m_list = nullptr;
    m_view.reset();
}

void TrackpadTest::pulls_data()
{
    QTest::addColumn<PlatformScroller::Physics>("physics");
    QTest::newRow("bouncing") << PlatformScroller::Bouncing;
    QTest::newRow("clamping") << PlatformScroller::Clamping;
}

// PlatformScroller.dragging and dragDistance, as with a finger (pulltest.cpp)
void TrackpadTest::pulls()
{
    QFETCH(PlatformScroller::Physics, physics);
    m_s->setPhysics(physics);
    wheel(Qt::ScrollBegin, 0, 1000);
    QVERIFY(m_s->dragging());
    QCOMPARE(m_s->dragDistance(), 0.0);
    for (int i = 1; i <= 5; ++i)
        wheel(Qt::ScrollUpdate, 10, 1000 + 8 * i);
    if (physics == PlatformScroller::Clamping) {
        QCOMPARE(m_s->dragDistance(), 50.0);
        QCOMPARE(contentY(), 0.0);
    } else {
        QVERIFY(m_s->dragDistance() > 10);
        QCOMPARE(m_s->dragDistance(), -contentY());
    }
    wheel(Qt::ScrollEnd, 0, 1100);
    QVERIFY(!m_s->dragging());
}

// the drag wins at ScrollBegin (nothing else takes a pan-zoom): the 3.5 lp start threshold
// is the only travel that is lost, and the content's items are not ignored
void TrackpadTest::dragScrollsWithoutSlop()
{
    setContentY(1000);
    wheel(Qt::ScrollBegin, 0, 1000);
    QVERIFY(dragging());
    QVERIFY(!m_s->m_ignorePointer);
    wheel(Qt::ScrollUpdate, -2, 1008);
    QCOMPARE(contentY(), 1000.0); // within the start threshold
    wheel(Qt::ScrollUpdate, -2, 1016);
    QCOMPARE(contentY(), 1000.0 + kDragStartMotionThreshold / 3); // the threshold breaks
    wheel(Qt::ScrollUpdate, -10, 1024);
    QCOMPARE(contentY(), 1000.0 + kDragStartMotionThreshold / 3 + 10);
    QVERIFY(m_s->scrolling());
    QVERIFY(!m_s->m_ignorePointer);
}

// ScrollEnd flings with the macOS tracker over the pan, the fast rate's 64000 limit and its
// friction with constant deceleration; the fling does not ignore pointers either
void TrackpadTest::endFlingsWithMacOSPhysics()
{
    setContentY(1000);
    const quint64 last = swipe(1000, -100, 8); // 12500 lp/s: beyond iOS's 8000
    const double pixels = contentY();
    wheel(Qt::ScrollEnd, 0, last + 2);
    QVERIFY(flinging());
    QVERIFY(m_s->m_fastRate);
    QVERIFY(!m_s->m_ignorePointer);
    const auto expected = expectedFling(1000, -100, 8, last + 2, pixels);
    QVERIFY(expected && m_s->m_sim);
    for (const double t : { 0.0, 0.1, 0.3, 0.6, 2.0 })
        QCOMPARE(m_s->m_sim->x(t), expected->x(t));
    QVERIFY(m_s->m_sim->dx(0) > 8000.0);
    // the fast rate stops within its finite time; the normal one would still run
    QVERIFY(m_s->m_sim->isDone(2.0));
}

// past the top edge the content follows with the fast rate's friction, eases back 1:1, and
// springs back after the lift
void TrackpadTest::overscrollHasFrictionAndSpringsBack()
{
    setContentY(0);
    wheel(Qt::ScrollBegin, 0, 1000);
    ScrollDragController drag(1000, 0.0);
    double expected = 0;
    quint64 t = 1000;
    for (int i = 0; i < 20; ++i) {
        t += 8;
        wheel(Qt::ScrollUpdate, 10, t);
        const double offset = drag.update(10, double(t));
        if (offset != 0.0)
            expected -= applyPhysicsToUserOffset(expected, 0, m_s->maxExtent(), 600, offset,
                                                 DecelerationRate::Fast);
    }
    QCOMPARE(contentY(), expected);
    QVERIFY(contentY() < 0 && contentY() > -100); // 200 lp of travel, friction 0.26 and less
    t += 8;
    wheel(Qt::ScrollUpdate, -10, t);
    QCOMPARE(contentY(), expected + 10); // the fast rate eases back without friction
    wheel(Qt::ScrollEnd, 0, t + 100); // lifted 100 ms after the last move: no fling
    QVERIFY(flinging());
    QTRY_COMPARE(contentY(), 0.0);
    QTRY_VERIFY(!m_s->scrolling());
}

// ScrollBegin is the finger on the trackpad: the fling stops where it is; lifted without a
// move, nothing goes on
void TrackpadTest::beginStopsFling()
{
    setContentY(1000);
    const quint64 last = swipe(1000, -30, 8);
    wheel(Qt::ScrollEnd, 0, last);
    QVERIFY(flinging());
    QTRY_VERIFY(contentY() > 1300);
    wheel(Qt::ScrollBegin, 0, last + 300);
    QVERIFY(dragging());
    const double stoppedAt = contentY();
    QTest::qWait(60);
    QCOMPARE(contentY(), stoppedAt);
    wheel(Qt::ScrollEnd, 0, last + 400);
    QVERIFY(!m_s->scrolling());
    QTest::qWait(60);
    QCOMPARE(contentY(), stoppedAt);
}

// Qt's first way to end a gesture with momentum: the last ScrollUpdate is the momentum's
// start, the first ScrollMomentum the lift; the rest of the momentum moves nothing
void TrackpadTest::momentumAfterLastUpdateIsIgnored()
{
    setContentY(1000);
    quint64 t = swipe(1000, -30, 8);
    t += 8;
    wheel(Qt::ScrollUpdate, -30, t); // the momentum's start
    QVERIFY(dragging());
    const double pixels = contentY();
    wheel(Qt::ScrollMomentum, -28, t + 8);
    QVERIFY(flinging());
    QCOMPARE(contentY(), pixels);
    const auto expected = expectedFling(1000, -30, 9, t + 8, pixels);
    QVERIFY(expected);
    QCOMPARE(m_s->m_sim->x(0.2), expected->x(0.2));
    const double at = m_s->m_sim->x(0.2);
    for (int i = 2; i < 10; ++i)
        wheel(Qt::ScrollMomentum, -28 + i, t + 8 * i);
    wheel(Qt::ScrollEnd, 0, t + 80);
    QVERIFY(flinging());
    QCOMPARE(m_s->m_sim->x(0.2), at); // the same fling
}

// Qt's second way: ScrollEnd at the lift, then ScrollBegin for the momentum's start and
// ScrollMomentum. That ScrollBegin was no finger: the fling goes on with its own time base.
void TrackpadTest::momentumAfterEndResumesFling()
{
    setContentY(1000);
    const quint64 last = swipe(1000, -30, 8);
    wheel(Qt::ScrollEnd, 0, last);
    QVERIFY(flinging());
    QTRY_VERIFY(!qIsNaN(m_s->m_simStart)); // its first frame has run
    const double start = m_s->m_simStart;
    const double at = m_s->m_sim->x(0.2);
    wheel(Qt::ScrollBegin, -30, last + 2);
    QVERIFY(dragging());
    wheel(Qt::ScrollMomentum, -29, last + 10);
    QVERIFY(flinging());
    QCOMPARE(m_s->m_simStart, start);
    QCOMPARE(m_s->m_sim->x(0.2), at);
    QVERIFY(m_s->m_fastRate);
    const double before = contentY();
    QTRY_VERIFY(contentY() > before); // it runs on
    wheel(Qt::ScrollMomentum, -27, last + 18);
    wheel(Qt::ScrollEnd, 0, last + 90);
    QVERIFY(flinging());
    QCOMPARE(m_s->m_sim->x(0.2), at);
}

// a touch takes over with iOS's physics
void TrackpadTest::touchGoesBackToNormalRate()
{
    setContentY(1000);
    const quint64 last = swipe(1000, -30, 8);
    wheel(Qt::ScrollEnd, 0, last);
    QVERIFY(m_s->m_fastRate);
    QTest::touchEvent(m_view.get(), m_touch).press(0, QPoint(300, 300));
    QVERIFY(!m_s->m_fastRate);
    QVERIFY(!flinging());
    QTest::touchEvent(m_view.get(), m_touch).release(0, QPoint(300, 300));
}

// a mouse wheel (no phase) moves within the edges at once, without a fling or a spring
void TrackpadTest::plainWheelClamps()
{
    setContentY(0);
    const QPointF pos(300, 300);
    const auto mouseWheel = [&](int angle) {
        QWheelEvent ev(pos, m_view->mapToGlobal(pos), QPoint(), QPoint(0, angle), Qt::NoButton,
                       Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(m_view.get(), &ev);
    };
    mouseWheel(-120);
    QCOMPARE(contentY(), 60.0);
    QVERIFY(!m_s->scrolling());
    mouseWheel(240);
    QCOMPARE(contentY(), 0.0); // clamped at the top, no overscroll
    QVERIFY(!m_s->scrolling());
    QVERIFY(!m_s->m_fastRate);
}

// a ScrollUpdate of a gesture that did not begin here (other platforms report only
// ScrollUpdate) is a plain wheel too
void TrackpadTest::updateWithoutBeginClamps()
{
    setContentY(0);
    wheel(Qt::ScrollUpdate, 30, 1000);
    QCOMPARE(contentY(), 0.0);
    QVERIFY(!m_s->scrolling());
    wheel(Qt::ScrollUpdate, -30, 1008);
    QCOMPARE(contentY(), 30.0);
    QVERIFY(!m_s->scrolling());
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    NativeExtras::TrackpadTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "trackpadtest.moc"
