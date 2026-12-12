// SPDX-License-Identifier: BSD-3-Clause
// Scroll physics test of the test host (--physics-test=<scenario|all>
// [--physics-out=<file or directory>] [--physics-dpr=<x>, default the screen's]): feeds
// touch sequences with fixed timestamps into PlatformScroller's pointer functions (the
// same ones touchEvent() calls) and samples the ballistic on a fixed frame grid through
// frameTick(). Every row reads the target's contentY back, so whatever the ListView does
// to it shows up. tools/compare_physics.py checks the CSVs against tools/flutter_ref.py.
//
// live-fling instead runs on the app's frame clock and quits by itself.
//
// CSV: comment lines "# key=value ..." (min, max, viewport, dpr and scenario values),
// then "t_ms,pixels" with pixels = contentY - minExtent (Flutter's pixels with min 0).
// "# ballistic" starts the second block of scenarios with a drag and a fling.
//
// The scenarios named clamping-* run with physics: Clamping (Flutter's Android behavior),
// all others with physics: Bouncing, on every platform. Their rows are
// "t_ms,pixels,stretch" (see runClamping); clamping-live-fling is live-fling's counterpart.
// The scenarios named trackpad-* drive the trackpad's drag (the functions wheelEvent()
// calls) and the fast deceleration rate of macOS.
#include "physicstest.h"

#include "platformscroller.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QOperatingSystemVersion>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QTextStream>
#include <QTouchEvent>

#include <memory>

using namespace flutter;

namespace NativeExtras {

class PhysicsTest
{
public:
    explicit PhysicsTest(PlatformScroller *s) : s(s) {}

    static QStringList scenarios()
    {
        return { "overdrag-top", "overdrag-top-noslop", "overdrag-bottom", "overdrag-qt-events",
                 "fling", "fling-bottom-edge", "fling-bottom-clamp", "fling-top-edge",
                 "release-top", "release-bottom", "velocity", "velocity-stopped", "momentum",
                 "gestures",
                 "clamping-fling", "clamping-fling-slow", "clamping-fling-fast",
                 "clamping-fling-bottom-edge", "clamping-fling-top-edge",
                 "clamping-fling-at-edge", "clamping-release-top", "clamping-release-bottom",
                 "clamping-overdrag-top", "clamping-overdrag-top-noslop",
                 "clamping-overdrag-bottom", "clamping-overdrag-back",
                 "clamping-drag-into-edge", "clamping-swipe-into-edge", "clamping-velocity",
                 "clamping-velocity-stopped", "clamping-hold-pull", "clamping-gestures",
                 "trackpad-overdrag-top", "trackpad-overdrag-bottom", "trackpad-overdrag-back",
                 "trackpad-fling", "trackpad-fling-bottom-edge", "trackpad-fling-top-edge",
                 "trackpad-release-top", "trackpad-velocity", "trackpad-velocity-stopped",
                 "trackpad-velocity-fast" };
    }

    bool run(const QString &name)
    {
        out.clear();
        reset();
        const bool clamping = name.startsWith("clamping-");
        s->setPhysics(clamping ? PlatformScroller::Clamping : PlatformScroller::Bouncing);
        min = s->minExtent();
        max = s->maxExtent() - min;
        line(QStringLiteral("# scenario=%1 min=0 max=%2 viewport=%3 dpr=%4 offset=%5")
                 .arg(name).arg(num(max), num(s->viewport()), num(s->devicePixelRatio()), num(min)));
        if (name == "overdrag-top")
            return overdrag(0, 400, 5, 60, 1000.0 / 120);
        if (name == "overdrag-top-noslop")
            return overdrag(0, topFreeY(), 5, 60, 1000.0 / 120);
        if (name == "overdrag-bottom")
            return overdrag(max, 400, -5, 60, 1000.0 / 120);
        if (name == "overdrag-qt-events")
            return overdragQtEvents();
        if (name == "fling")
            return fling(1000, 3000);
        if (name == "fling-bottom-edge")
            return fling(max - 100, 3000);
        if (name == "fling-bottom-clamp")
            return fling(max - 200, 8000);
        if (name == "fling-top-edge")
            return fling(100, -8000);
        if (name == "release-top")
            return fling(-120, 0);
        if (name == "release-bottom")
            return fling(max + 120, 0);
        if (name == "velocity")
            return velocity(0);
        if (name == "velocity-stopped")
            return velocity(45);
        if (name == "momentum")
            return momentum();
        if (name == "gestures")
            return gestures();
        if (name.startsWith("trackpad-"))
            return runTrackpad(name);
        if (clamping)
            return runClamping(name);
        line("# unknown scenario");
        return false;
    }

    QString out;

private:
    PlatformScroller *s;
    double min = 0, max = 0;

    static QString num(double v) { return QString::number(v, 'g', 10); }
    void line(const QString &l) { out += l + '\n'; }
    void row(double t, double p) { line(num(t) + ',' + num(p)); }
    double rel() const { return s->pixels() - min; }

    void reset()
    {
        s->m_touch = PlatformScroller::Touch();
        s->setActivity(PlatformScroller::Activity::Idle, false);
        s->m_heldVelocity = 0;
        s->m_testTaps = 0;
        s->m_testEdgeStarts = 0;
        s->resetStretch();
        s->m_pan = PlatformScroller::Pan();
        s->m_fastRate = false;
    }
    void setRel(double p)
    {
        reset();
        s->setPixels(min + p);
    }
    // a y in the top margin where no row is (no tap in the arena)
    double topFreeY() const
    {
        const double margin = s->m_hasMargins ? s->m_topMargin.read(s->m_target).toDouble() : 0.0;
        return margin / 2;
    }
    bool tapAt(double y) const
    {
        const QPointF c = s->mapToItem(s->m_content, QPointF(200, y));
        return s->m_tapEnabled && s->m_content && s->m_content->childAt(c.x(), c.y());
    }

    // ballistic sampled every dt ms from the first frame until the scroller goes idle
    void runBallistic(double dt, bool header = true)
    {
        if (header)
            line("# ballistic");
        if (s->m_activity != PlatformScroller::Activity::Ballistic) {
            row(0, rel());
            return;
        }
        for (int n = 0; n <= 30000; ++n) {
            s->frameTick(n * dt);
            row(n * dt, rel());
            if (s->m_activity != PlatformScroller::Activity::Ballistic)
                break;
        }
    }

    // finger down at y, `count` moves of `step` lp every dt ms; rows per event
    bool overdrag(double start, double y, double step, int count, double dt)
    {
        setRel(start);
        line(QStringLiteral("# tap_member=%1 finger_y=%2").arg(int(tapAt(y))).arg(num(y)));
        s->pointerDown(QPointF(200, y), 0);
        row(0, rel());
        for (int i = 1; i <= count; ++i) {
            s->pointerMove(QPointF(200, y + i * step), i * dt);
            row(i * dt, rel());
        }
        s->pointerCancel(count * dt);
        reset();
        return true;
    }

    // overdrag-top through real QTouchEvents sent to the window (Qt's delivery, the
    // item's touchEvent()); Qt timestamps are whole ms, so 125 Hz = 8 ms
    bool overdragQtEvents()
    {
        QQuickWindow *w = s->window();
        if (!w)
            return false;
        static QPointingDevice device("physics-test touch", 4711, QInputDevice::DeviceType::TouchScreen,
                                      QPointingDevice::PointerType::Finger,
                                      QInputDevice::Capability::Position, 1, 0);
        setRel(0);
        const double y = 400;
        line(QStringLiteral("# tap_member=%1 finger_y=%2 event_hz=125").arg(int(tapAt(y))).arg(num(y)));
        const auto send = [&](QEvent::Type type, QEventPoint::State state, double fy, quint64 ts) {
            const QPointF scene = s->mapToScene(QPointF(200, fy));
            QTouchEvent ev(type, &device, Qt::NoModifier,
                           { QEventPoint(1, state, scene, w->mapToGlobal(scene)) });
            ev.setTimestamp(ts);
            QCoreApplication::sendEvent(w, &ev);
        };
        send(QEvent::TouchBegin, QEventPoint::Pressed, y, 1000);
        row(0, rel());
        for (int i = 1; i <= 60; ++i) {
            send(QEvent::TouchUpdate, QEventPoint::Updated, y + i * 5, 1000 + i * 8);
            row(i * 8, rel());
        }
        // lift after 100 ms without moving: no fling, but out of range a spring would start
        send(QEvent::TouchEnd, QEventPoint::Released, y + 300, 1000 + 60 * 8 + 100);
        line(QStringLiteral("# qt_touch_delivered=%1").arg(int(s->m_touch.state == PlatformScroller::Touch::None)));
        reset();
        return true;
    }

    // goBallistic(v) at a position, frames every 1 ms (flutter_ref.py fling --raw); fast: with
    // the fast deceleration rate (--rate fast)
    bool fling(double start, double v, bool fast = false)
    {
        setRel(start);
        line(QStringLiteral("# velocity=%1").arg(num(v)));
        s->m_fastRate = fast;
        s->goBallistic(v);
        runBallistic(1.0, false);
        reset();
        return true;
    }

    // a swipe with uneven event spacing; then lift `liftDelay` ms after the last move
    void swipe(double y0, const QList<double> &ts, const QList<double> &ys, double liftDelay, bool rows)
    {
        s->pointerDown(QPointF(200, y0 + ys[0]), ts[0]);
        if (rows)
            row(ts[0], rel());
        for (int i = 1; i < ts.size(); ++i) {
            s->pointerMove(QPointF(200, y0 + ys[i]), ts[i]);
            if (rows)
                row(ts[i], rel());
        }
        s->pointerUp(QPointF(200, y0 + ys.last()), ts.last() + liftDelay);
    }

    static QString samplesArg(const QList<double> &ts, const QList<double> &ys)
    {
        QStringList parts;
        for (int i = 0; i < ts.size(); ++i)
            parts << num(ts[i]) + ':' + num(ys[i]);
        return parts.join(',');
    }

    bool velocity(double liftDelay)
    {
        const QList<double> ts { 0, 7, 15, 24, 31, 40, 48, 57, 65 };
        const QList<double> ys { 0, -6, -15, -29, -47, -69, -94, -121, -148 };
        setRel(2000);
        line(QStringLiteral("# samples=%1 lift_ms=%2 tap_member=%3")
                 .arg(samplesArg(ts, ys)).arg(num(ts.last() + liftDelay)).arg(int(tapAt(600))));
        // keep the tracker's estimate before endDrag consumes it
        swipeUntilLift(600, ts, ys);
        const VelocityEstimate e = s->m_tracker.estimate(ts.last() + liftDelay);
        line(QStringLiteral("# ios_v=%1 ios_offset=%2 fling_v=%3")
                 .arg(num(e.vy), num(e.offsetY), num(-verticalFlingVelocity(e))));
        line(QStringLiteral("# drag_end_pixels=%1").arg(num(rel())));
        s->pointerUp(QPointF(200, 600 + ys.last()), ts.last() + liftDelay);
        runBallistic(1.0);
        reset();
        return true;
    }
    void swipeUntilLift(double y0, const QList<double> &ts, const QList<double> &ys)
    {
        s->pointerDown(QPointF(200, y0 + ys[0]), ts[0]);
        row(ts[0], rel());
        for (int i = 1; i < ts.size(); ++i) {
            s->pointerMove(QPointF(200, y0 + ys[i]), ts[i]);
            row(ts[i], rel());
        }
    }

    // fling from a swipe, touch down 150 ms later (hold), swipe again: carried momentum
    bool momentum()
    {
        setRel(1000);
        QList<double> ts, ys;
        for (int i = 0; i <= 8; ++i) {
            ts << i * 1000.0 / 120;
            ys << -20.0 * i;
        }
        swipe(600, ts, ys, 0, false);
        for (int n = 0; n * 1000.0 / 120 <= 150 && s->m_activity == PlatformScroller::Activity::Ballistic; ++n)
            s->frameTick(n * 1000.0 / 120);
        const bool ignoring = s->m_ignorePointer;
        // second swipe, its own timestamps
        QList<double> ts2, ys2;
        for (int i = 0; i <= 8; ++i) {
            ts2 << 5000 + i * 1000.0 / 120;
            ys2 << -25.0 * i;
        }
        const double heldFrom = s->m_sim ? s->m_sim->dx(s->m_simLastT) : 0.0;
        s->pointerDown(QPointF(200, 600), ts2[0]);
        const bool dragAtDown = s->m_touch.state == PlatformScroller::Touch::Dragging;
        for (int i = 1; i < ts2.size(); ++i)
            s->pointerMove(QPointF(200, 600 + ys2[i]), ts2[i]);
        const VelocityEstimate e = s->m_tracker.estimate(ts2.last());
        const double startPixels = rel();
        const double vEnd = s->m_drag->endVelocity(-verticalFlingVelocity(e));
        line(QStringLiteral("# held=%1 ios_v=%2 ios_offset=%3 v_end=%4 ignore_pointer=%5 drag_at_down=%6 pixels=%7")
                 .arg(num(heldFrom), num(e.vy), num(e.offsetY), num(vEnd))
                 .arg(int(ignoring)).arg(int(dragAtDown)).arg(num(startPixels)));
        s->pointerUp(QPointF(200, 600 + ys2.last()), ts2.last());
        runBallistic(1.0);
        reset();
        return true;
    }

    void check(const char *name, bool ok, const QString &detail = {})
    {
        line(QStringLiteral("# check %1: %2 %3").arg(name, ok ? "OK" : "FAIL", detail));
    }

    bool gestures()
    {
        using A = PlatformScroller::Activity;
        using T = PlatformScroller::Touch;
        const double dt = 1000.0 / 120;
        const bool edgeBefore = s->m_edgeEnabled;
        const bool tapBefore = s->m_tapEnabled;
        s->m_tapEnabled = true; // arena checks with tappable rows, also on the detail page

        // tap on a row
        setRel(1000);
        s->pointerDown(QPointF(200, 400), 0);
        s->pointerUp(QPointF(200, 400), 80);
        check("tap", s->m_testTaps == 1 && rel() == 1000 && s->m_activity == A::Idle);

        // 10 lp is within the slop: still a tap, nothing scrolls
        setRel(1000);
        s->pointerDown(QPointF(200, 400), 0);
        for (int i = 1; i <= 2; ++i)
            s->pointerMove(QPointF(200, 400 - 5 * i), i * dt);
        s->pointerUp(QPointF(200, 390), 3 * dt);
        check("move 10 lp is a tap", s->m_testTaps == 1 && rel() == 1000);

        // 19 lp vertically: the drag wins, the travel is dropped, no tap
        setRel(1000);
        s->pointerDown(QPointF(200, 400), 0);
        s->pointerMove(QPointF(200, 381), dt);
        const bool dragging = s->m_touch.state == T::Dragging && rel() == 1000;
        s->pointerMove(QPointF(200, 371), 2 * dt);
        s->pointerUp(QPointF(200, 371), 2 * dt + 50);
        check("move 19 lp starts the drag", dragging && s->m_testTaps == 0 && rel() > 1000,
              QStringLiteral("pixels %1").arg(num(rel())));

        // diagonal 15/12 (distance 19.2): the tap gives up, the drag is left and wins
        setRel(1000);
        s->pointerDown(QPointF(200, 400), 0);
        s->pointerMove(QPointF(215, 388), dt);
        check("diagonal 15/12 starts the drag", s->m_touch.state == T::Dragging && s->m_testTaps == 0);
        s->pointerCancel(dt);

        // a touch during a fling stops it and opens nothing; the drag starts at once
        // (1200 lp/s from 100 stays in range, also on the short detail page)
        setRel(100);
        swipe(600, { 0, dt, 2 * dt, 3 * dt, 4 * dt, 5 * dt, 6 * dt }, { 0, -10, -20, -30, -40, -50, -60 }, 0, false);
        const bool flinging = s->m_activity == A::Ballistic && s->m_ignorePointer;
        for (int n = 0; n <= 12; ++n)
            s->frameTick(n * dt);
        s->pointerDown(QPointF(200, 400), 1000);
        const double stoppedAt = rel();
        const bool atDown = s->m_touch.state == T::Dragging;
        s->pointerUp(QPointF(200, 400), 1030);
        check("touch during fling: stops, no tap", flinging && atDown && s->m_testTaps == 0
                  && s->m_activity == A::Idle && rel() == stoppedAt);

        // released out of range the spring does not ignore pointers: a tap goes through
        setRel(-120);
        s->goBallistic(0);
        for (int n = 0; n <= 6; ++n)
            s->frameTick(n * dt);
        s->pointerDown(QPointF(200, 400), 2000);
        const bool held = s->m_activity == A::Hold;
        s->pointerUp(QPointF(200, 400), 2040);
        check("tap during spring back", held && s->m_testTaps == 1 && s->m_activity == A::Ballistic);

        // no tappable content (detail page): the drag starts at touch down
        s->m_tapEnabled = false;
        setRel(1000);
        s->pointerDown(QPointF(200, 400), 0);
        check("no tap target: drag at down", s->m_touch.state == T::Dragging);
        s->pointerCancel(0);
        s->m_tapEnabled = true;

        // edge gesture: horizontal 19 lp from the left strip wins, nothing scrolls
        s->m_edgeEnabled = true;
        setRel(1000);
        s->pointerDown(QPointF(10, 400), 0);
        s->pointerMove(QPointF(20, 401), dt);
        s->pointerMove(QPointF(29, 402), 2 * dt);
        const bool edge = s->m_touch.state == T::Edge && s->m_testEdgeStarts == 1;
        s->pointerMove(QPointF(80, 440), 3 * dt);
        s->pointerUp(QPointF(80, 440), 4 * dt);
        check("edge: horizontal wins", edge && rel() == 1000 && s->m_testTaps == 0
                  && s->m_activity == A::Idle);

        // edge strip, vertical 19 lp first: scrolling wins
        setRel(1000);
        s->pointerDown(QPointF(10, 400), 0);
        s->pointerMove(QPointF(12, 381), dt);
        check("edge: vertical wins", s->m_touch.state == T::Dragging && s->m_testEdgeStarts == 0);
        s->pointerCancel(dt);

        // edge strip, diagonal 15/12: the tap leaves, but the edge drag keeps the arena open
        setRel(1000);
        s->pointerDown(QPointF(10, 400), 0);
        s->pointerMove(QPointF(25, 388), dt);
        check("edge: diagonal stays undecided", s->m_touch.state == T::Possible && !s->m_touch.tap);
        s->pointerCancel(dt);

        // outside the strip the edge drag is not in the arena
        setRel(1000);
        s->pointerDown(QPointF(100, 400), 0);
        s->pointerMove(QPointF(125, 400), dt);
        check("edge: outside the strip", s->m_touch.state == T::Dragging && s->m_testEdgeStarts == 0);
        s->pointerCancel(dt);

        // both pass the slop with one move (19/19): the edge drag joined first and wins
        setRel(1000);
        s->pointerDown(QPointF(10, 400), 0);
        s->pointerMove(QPointF(29, 381), dt);
        check("edge: tie goes to the edge drag", s->m_touch.state == T::Edge && s->m_testEdgeStarts == 1
                  && rel() == 1000);
        s->pointerCancel(dt);

        // the route ignores pointers: outside the strip the touch is not taken (and a fling
        // goes on); in the strip the edge drag is alone and wins at touch down
        s->m_testEdgeStarts = 0;
        setRel(100);
        s->goBallistic(1200);
        s->m_contentIgnored = true;
        const bool passed = !s->pointerDown(QPointF(100, 400), 0) && s->m_touch.state == T::None
                && s->m_activity == A::Ballistic;
        const bool atDownEdge = s->pointerDown(QPointF(10, 400), 0) && s->m_touch.state == T::Edge
                && s->m_testEdgeStarts == 1 && s->m_activity == A::Ballistic;
        s->pointerCancel(0);
        s->m_contentIgnored = false;
        check("ignored route: only the edge strip", passed && atDownEdge);
        s->m_edgeEnabled = edgeBefore;
        s->m_tapEnabled = tapBefore;

        // bar insets change (topMargin): the position relative to the content start stays,
        // also when the margin shrinks and Flickable clamps contentY first (breaks the binding)
        if (s->m_hasMargins) {
            const double top = s->m_topMargin.read(s->m_target).toDouble();
            bool same = true;
            for (const double start : { 0.0, 500.0 }) {
                setRel(start);
                for (const double t : { top + 100, top, top - 50, top }) {
                    s->m_topMargin.write(s->m_target, t);
                    same &= std::abs(s->pixels() - s->minExtent() - start) < 1e-9;
                }
            }
            check("top margin change keeps the position", same);
        }

        reset();
        setRel(0);
        return true;
    }

    // ---------------------------------------------------------------- trackpad
    //
    // The trackpad's drag through the functions wheelEvent() calls for ScrollBegin,
    // ScrollUpdate and ScrollEnd: no slop, the start threshold, the fast rate's friction and
    // fling, the tracker of macOS over the pan. tools/compare_physics.py checks them against
    // flutter_ref.py with --rate fast.

    bool runTrackpad(const QString &name)
    {
        if (name == "trackpad-overdrag-top")
            return trackpadOverdrag(0, { 0, 300 });
        if (name == "trackpad-overdrag-bottom")
            return trackpadOverdrag(max, { 0, -300 });
        // out by 300 lp of finger travel, back in by 100: the fast rate eases back 1:1
        if (name == "trackpad-overdrag-back")
            return trackpadOverdrag(0, { 0, 300, 200 });
        if (name == "trackpad-fling")
            return fling(1000, 3000, true);
        if (name == "trackpad-fling-bottom-edge")
            return fling(max - 100, 3000, true);
        if (name == "trackpad-fling-top-edge")
            return fling(100, -8000, true);
        if (name == "trackpad-release-top")
            return fling(-120, 0, true);
        // accelerating, so that the macOS weights give another velocity than iOS's
        if (name == "trackpad-velocity" || name == "trackpad-velocity-stopped") {
            return trackpadVelocity({ 0, 7, 15, 24, 31, 40, 48, 57, 65 },
                                    { 0, -4, -10, -20, -34, -52, -76, -104, -136 },
                                    name.endsWith("stopped") ? 45 : 0);
        }
        // 12500 lp/s: beyond iOS's limit of 8000, within the fast rate's 64000
        if (name == "trackpad-velocity-fast") {
            return trackpadVelocity({ 0, 8, 16, 24, 32, 40, 48, 56, 64 },
                                    { 0, -100, -200, -300, -400, -500, -600, -700, -800 }, 0);
        }
        line("# unknown scenario");
        return false;
    }

    // ScrollBegin at t = 0, then one ScrollUpdate every 1000/120 ms of 5 lp of travel along
    // the waypoints, split as flutter_ref.py overdrag splits them (--finger-speed 600
    // --event-hz 120); rows per event
    bool trackpadOverdrag(double start, const QList<double> &waypoints)
    {
        const double dt = 1000.0 / 120;
        const double step = 600.0 / 120;
        setRel(start);
        QStringList drag;
        for (const double w : waypoints)
            drag << num(w);
        line(QStringLiteral("# drag=%1 start_pixels=%2").arg(drag.join(':'), num(start)));
        QList<double> fingers { waypoints.first() };
        for (int i = 1; i < waypoints.size(); ++i) {
            const double p0 = waypoints[i - 1], p1 = waypoints[i];
            const int n = std::max(1, int(std::ceil(std::abs(p1 - p0) / step)));
            for (int k = 1; k <= n; ++k)
                fingers << p0 + (p1 - p0) * k / n;
        }
        s->trackpadBegin(0);
        row(0, rel());
        for (int i = 1; i < fingers.size(); ++i) {
            s->trackpadUpdate(fingers[i] - fingers[i - 1], i * dt);
            row(i * dt, rel());
        }
        reset();
        return true;
    }

    // a trackpad swipe: ScrollBegin, ScrollUpdates with the pan's steps, ScrollEnd
    // `liftDelay` ms after the last one; then the fling
    bool trackpadVelocity(const QList<double> &ts, const QList<double> &pans, double liftDelay)
    {
        setRel(2000);
        const double lift = ts.last() + liftDelay;
        line(QStringLiteral("# samples=%1 lift_ms=%2 tap_member=0")
                 .arg(samplesArg(ts, pans), num(lift)));
        s->trackpadBegin(ts[0]);
        row(ts[0], rel());
        for (int i = 1; i < ts.size(); ++i) {
            s->trackpadUpdate(pans[i] - pans[i - 1], ts[i]);
            row(ts[i], rel());
        }
        const VelocityEstimate e = s->m_panTracker.estimate(lift);
        line(QStringLiteral("# macos_v=%1 macos_offset=%2 fling_v=%3")
                 .arg(num(e.vy), num(e.offsetY),
                      num(-verticalFlingVelocity(e, kBouncingMinFlingVelocity,
                                                 kMaxFlingVelocityFast))));
        line(QStringLiteral("# drag_end_pixels=%1").arg(num(rel())));
        s->trackpadEnd(lift);
        runBallistic(1.0);
        reset();
        return true;
    }

    // ---------------------------------------------------------------- Clamping
    //
    // A run: an optional goBallistic(velocity) at t = 0 with pre_frames frames every
    // frame_ms; then an optional touch (samples "t:y" from its down, one frame after each
    // event) and its lift at lift_ms; then a frame every frame_ms until the scroller and the
    // stretch are at rest. A frame is the stretch's tick, then the fling's, as the two
    // Tickers run in Flutter. Rows "t_ms,pixels,stretch" are written after each frame, with
    // the stretch as StretchController has it (-1..1). tools/compare_physics.py replays the
    // same run with the reference's ClampingScrollable.

    // times are written with all their digits, so that the replay computes with the same
    static QString full(double v) { return QString::number(v, 'g', 17); }

    struct Path {
        explicit Path(double t0 = 0, double dt = 0) : dt(dt), ts { t0 }, ys { 0 } {}
        // `count` moves of `step` lp each, one every dt ms
        Path &moves(int count, double step)
        {
            for (int i = 0; i < count; ++i) {
                ts << ts.first() + (ts.size()) * dt;
                ys << ys.last() + step;
            }
            return *this;
        }
        double dt;
        QList<double> ts, ys;
    };

    void frameRow(double t)
    {
        s->stretchTick(t);
        s->frameTick(t);
        line(full(t) + ',' + num(rel()) + ',' + num(s->m_stretch.overscroll()));
    }

    void settle(double from, double frameMs)
    {
        for (int n = 0; n <= 30000; ++n) {
            frameRow(from + n * frameMs);
            if (s->m_activity != PlatformScroller::Activity::Ballistic && !s->m_stretch.animating())
                break;
        }
    }

    // velocity NaN: no fling first; a path without moves: no touch
    bool clampingRun(double start, double velocity, const Path &path, double y, double liftDelay,
                     double frameMs)
    {
        setRel(start);
        const bool touch = path.ts.size() > 1;
        line(QStringLiteral("# frame_ms=%1").arg(full(frameMs)));
        if (!qIsNaN(velocity)) {
            line(QStringLiteral("# velocity=%1").arg(num(velocity)));
            s->goBallistic(velocity);
        }
        if (!touch) {
            settle(0, frameMs);
            reset();
            return true;
        }
        QStringList samples;
        for (int i = 0; i < path.ts.size(); ++i)
            samples << full(path.ts[i]) + ':' + num(path.ys[i]);
        const double lift = path.ts.last() + liftDelay;
        int preFrames = 0;
        while (preFrames * frameMs < path.ts[0])
            frameRow(preFrames++ * frameMs);
        s->pointerDown(QPointF(200, y), path.ts[0]);
        line(QStringLiteral("# samples=%1 lift_ms=%2 pre_frames=%3 finger_y=%4 tap_member=%5")
                 .arg(samples.join(','), full(lift)).arg(preFrames).arg(num(y))
                 .arg(int(s->m_touch.state == PlatformScroller::Touch::Possible)));
        frameRow(path.ts[0]);
        for (int i = 1; i < path.ts.size(); ++i) {
            s->pointerMove(QPointF(200, y + path.ys[i]), path.ts[i]);
            frameRow(path.ts[i]);
        }
        const VelocityEstimate e = s->m_plainTracker.estimate(lift);
        const bool dragging = s->m_touch.state == PlatformScroller::Touch::Dragging;
        line(QStringLiteral("# lsq_v=%1 lsq_offset=%2 fling_v=%3")
                 .arg(num(e.vy), num(e.offsetY),
                      num(dragging ? -verticalFlingVelocity(e, kMinFlingVelocity) : 0.0)));
        s->pointerUp(QPointF(200, y + path.ys.last()), lift);
        settle(lift, frameMs);
        reset();
        return true;
    }

    bool runClamping(const QString &name)
    {
        const double hz120 = 1000.0 / 120;
        const double none = qQNaN();
        if (name == "clamping-fling")
            return clampingRun(1000, 3000, Path(), 0, 0, 1);
        if (name == "clamping-fling-slow")
            return clampingRun(1000, 300, Path(), 0, 0, 1);
        if (name == "clamping-fling-fast")
            return clampingRun(1000, 8000, Path(), 0, 0, 1);
        if (name == "clamping-fling-bottom-edge")
            return clampingRun(max - 100, 3000, Path(), 0, 0, 1);
        if (name == "clamping-fling-top-edge")
            return clampingRun(100, -8000, Path(), 0, 0, 1);
        // resting at the edge it is flung toward: no simulation, no stretch
        if (name == "clamping-fling-at-edge")
            return clampingRun(0, -3000, Path(), 0, 0, 1);
        // out of range, as after the content shrank: a spring to the edge; a velocity away
        // from the top is dropped, one toward the top kept
        if (name == "clamping-release-top")
            return clampingRun(-120, 900, Path(), 0, 0, 1);
        if (name == "clamping-release-bottom")
            return clampingRun(max + 120, -900, Path(), 0, 0, 1);
        if (name == "clamping-overdrag-top")
            return clampingRun(0, none, Path(0, hz120).moves(60, 5), 400, 0, hz120);
        if (name == "clamping-overdrag-top-noslop")
            return clampingRun(0, none, Path(0, hz120).moves(60, 5), topFreeY(), 0, hz120);
        if (name == "clamping-overdrag-bottom")
            return clampingRun(max, none, Path(0, hz120).moves(60, -5), 400, 0, hz120);
        // out, 10 lp back in (the stretch starts to recede), out again while it recedes,
        // rest, lift
        if (name == "clamping-overdrag-back") {
            return clampingRun(0, none,
                               Path(0, hz120).moves(30, 5).moves(2, -5).moves(30, 5).moves(12, 0),
                               topFreeY(), 0, hz120);
        }
        // the edge is crossed in the middle of a move
        if (name == "clamping-drag-into-edge")
            return clampingRun(100, none, Path(0, hz120).moves(40, 7), 300, 0, hz120);
        // a swipe whose fling runs into the top edge
        if (name == "clamping-swipe-into-edge")
            return clampingRun(300, none, Path(0, hz120).moves(8, 25), 300, 0, hz120);
        if (name == "clamping-velocity" || name == "clamping-velocity-stopped") {
            Path swipe;
            swipe.ts = { 0, 7, 15, 24, 31, 40, 48, 57, 65 };
            swipe.ys = { 0, -6, -15, -29, -47, -69, -94, -121, -148 };
            return clampingRun(2000, none, swipe, 600, name.endsWith("stopped") ? 45 : 0, 1);
        }
        // a fling into the bottom edge, then a touch that pulls while the stretch recedes
        if (name == "clamping-hold-pull") {
            return clampingRun(max - 600, 4000, Path(40 * hz120, hz120).moves(10, -6), 400, 0,
                               hz120);
        }
        if (name == "clamping-gestures")
            return clampingGestures();
        line("# unknown scenario");
        return false;
    }

    // whether the content item is drawn with the stretch of `overscroll`: the edge of the
    // viewport the stretch starts from stays in place, the other one is scaled away
    bool drawn(double overscroll) const
    {
        const StretchScale stretch = stretchScale(overscroll);
        const double top = -s->m_content->y();
        const double h = s->viewport();
        const double y0 = s->m_content->mapToItem(s->m_target, QPointF(0, top)).y();
        const double y1 = s->m_content->mapToItem(s->m_target, QPointF(0, top + h)).y();
        const double grown = h * (stretch.scale - 1);
        const double want0 = stretch.fromLeadingEdge ? 0 : -grown;
        const double want1 = stretch.fromLeadingEdge ? h + grown : h;
        // the transform is a float matrix
        return std::abs(y0 - want0) < 0.05 && std::abs(y1 - want1) < 0.05;
    }

    bool clampingGestures()
    {
        using A = PlatformScroller::Activity;
        using T = PlatformScroller::Touch;
        const double dt = 1000.0 / 120;
        const bool tapBefore = s->m_tapEnabled;
        s->m_tapEnabled = false; // the drag starts at touch down

        s->setPhysics(PlatformScroller::Platform);
        const bool android
                = QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Android;
        check("Platform is Clamping on Android only", s->clamping() == android);
        s->setPhysics(PlatformScroller::Clamping);

        // no start threshold: the first 2 lp of a drag move the content by 2 lp
        setRel(1000);
        s->pointerDown(QPointF(200, 400), 0);
        s->pointerMove(QPointF(200, 398), dt);
        check("first move scrolls 1:1", s->m_touch.state == T::Dragging && rel() == 1002,
              QStringLiteral("pixels %1").arg(num(rel())));
        s->pointerCancel(dt);

        // a touch during a fling stops it, and the drag it starts carries no momentum
        setRel(1000);
        s->goBallistic(4000);
        for (int n = 0; n <= 12; ++n)
            s->frameTick(n * dt);
        const bool flinging = s->m_activity == A::Ballistic && rel() > 1000;
        s->pointerDown(QPointF(200, 400), 1000);
        const double stoppedAt = rel();
        const bool noMomentum = s->m_drag && s->m_drag->endVelocity(4000) == 4000;
        s->pointerUp(QPointF(200, 400), 1030);
        check("touch during fling: stops, no momentum", flinging && noMomentum
                  && s->m_activity == A::Idle && rel() == stoppedAt);

        // pulled at the top: the content stays, and its item is drawn stretched from the top
        setRel(0);
        s->pointerDown(QPointF(200, 400), 0);
        s->pointerMove(QPointF(200, 600), dt);
        const double pulledTop = s->m_stretch.overscroll();
        check("pull at the top: stretched from the top",
              rel() == 0 && pulledTop < 0 && drawn(pulledTop),
              QStringLiteral("stretch %1").arg(num(pulledTop)));
        // back in by 50: the content follows at once and the stretch starts to recede
        s->pointerMove(QPointF(200, 550), 2 * dt);
        check("drag back in: 1:1, the stretch recedes", rel() == 50 && s->m_stretch.animating()
                  && s->m_stretch.overscroll() == pulledTop && drawn(pulledTop));
        s->pointerCancel(2 * dt);

        setRel(max);
        s->pointerDown(QPointF(200, 400), 0);
        s->pointerMove(QPointF(200, 200), dt);
        const double pulledBottom = s->m_stretch.overscroll();
        check("pull at the bottom: stretched from the bottom", rel() == max && pulledBottom > 0
                  && drawn(pulledBottom), QStringLiteral("stretch %1").arg(num(pulledBottom)));
        // the other behavior has no stretch
        s->setPhysics(PlatformScroller::Bouncing);
        check("no stretch under Bouncing", s->m_stretch.overscroll() == 0 && drawn(0));
        s->pointerCancel(dt);
        s->setPhysics(PlatformScroller::Clamping);

        s->m_tapEnabled = tapBefore;
        reset();
        setRel(0);
        return true;
    }

public:
    // runs `scenario` (or "all") on the scroller and writes the CSV(s)
    static bool runAll(PlatformScroller *s, const QString &scenario, const QString &outPath)
    {
        if (!s->m_target)
            return false;
        if (scenario == "live-fling" || scenario == "clamping-live-fling") {
            s->m_touch = PlatformScroller::Touch();
            s->setActivity(PlatformScroller::Activity::Idle, false);
            if (scenario == "live-fling") {
                s->setPhysics(PlatformScroller::Bouncing);
                return liveFling(s, s->minExtent(), outPath);
            }
            s->setPhysics(PlatformScroller::Clamping);
            return clampingLiveFling(s, s->minExtent(), outPath);
        }
        const PlatformScroller::Physics physicsBefore = s->physics();
        s->m_testMode = true;
        s->stopClock();
        s->m_testDpr = 0;
        for (const QString &arg : QCoreApplication::arguments())
            if (arg.startsWith("--physics-dpr="))
                s->m_testDpr = arg.section('=', 1).toDouble();
        const double startPixels = s->pixels();
        PhysicsTest test(s);
        const QStringList names = scenario == "all" ? scenarios() : QStringList { scenario };
        bool ok = true;
        for (const QString &name : names) {
            ok &= test.run(name);
            QString path = outPath;
            if (scenario == "all") {
                QDir().mkpath(outPath.isEmpty() ? "." : outPath);
                path = QDir(outPath.isEmpty() ? "." : outPath).filePath(name + ".csv");
            }
            if (path.isEmpty()) {
                QTextStream(stdout) << test.out;
                continue;
            }
            QFile f(path);
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                qWarning("physics test: cannot write %s", qPrintable(path));
                ok = false;
                continue;
            }
            f.write(test.out.toUtf8());
        }
        s->setPixels(startPixels);
        s->setPhysics(physicsBefore);
        s->m_testMode = false;
        return ok;
    }

    // live-fling: a fling of 3000 lp/s from 1000 on the real frame clock (FrameClock,
    // sub-ms): where it starts, as time 0, then every frame, the first one a refresh later;
    // writes the CSV and quits when the fling has ended
    static bool liveFling(PlatformScroller *s, double min, const QString &outPath)
    {
        auto *out = new QString(QStringLiteral("# scenario=live-fling min=0 max=%1 viewport=%2 dpr=%3 offset=%4\n"
                                               "# velocity=3000\n")
                                    .arg(s->maxExtent() - min).arg(s->height())
                                    .arg(s->window() ? s->window()->effectiveDevicePixelRatio() : 1.0).arg(min));
        s->setPixels(min + 1000);
        s->m_frameLog = [out, min](double t, double p) {
            *out += QString::number(t, 'g', 10) + ',' + QString::number(p - min, 'g', 10) + '\n';
        };
        s->m_frameLog(0.0, s->pixels());
        s->goBallistic(3000);
        QObject::connect(s, &PlatformScroller::scrollingChanged, s, [s, out, outPath] {
            s->m_frameLog = {};
            QFile f(outPath);
            const bool ok = !outPath.isEmpty() && f.open(QIODevice::WriteOnly | QIODevice::Truncate);
            if (ok)
                f.write(out->toUtf8());
            else
                QTextStream(stdout) << *out;
            delete out;
            QCoreApplication::exit(0);
        }, Qt::SingleShotConnection);
        return true;
    }


    // clamping-live-fling: a fling of 5000 lp/s from 400 lp before the end on the real
    // frame clock, which runs into the bottom edge and stretches the content. Logged from its
    // start (time 0) and per frame: the fling as "t_ms,pixels", then after "# stretch" the stretch's animation as
    // "t_ms,stretch" with its own t = 0 at the frame of the impact. Quits when that is done.
    static bool clampingLiveFling(PlatformScroller *s, double min, const QString &outPath)
    {
        const double max = s->maxExtent() - min;
        const auto out = std::make_shared<QString>(
                QStringLiteral("# scenario=clamping-live-fling min=0 max=%1 viewport=%2 dpr=%3 "
                               "offset=%4\n# velocity=5000\n")
                        .arg(QString::number(max, 'g', 17)).arg(s->height())
                        .arg(s->window() ? s->window()->effectiveDevicePixelRatio() : 1.0)
                        .arg(min));
        s->setPixels(min + max - 400);
        s->m_frameLog = [out, min](double t, double p) {
            *out += QString::number(t, 'g', 10) + ',' + QString::number(p - min, 'g', 17) + '\n';
        };
        s->m_stretchLog = [s, out, outPath](double t, double stretch) {
            if (!out->contains(QLatin1String("# stretch\n")))
                *out += QLatin1String("# stretch\n");
            *out += QString::number(t, 'g', 10) + ',' + QString::number(stretch, 'g', 10) + '\n';
            if (s->m_stretch.animating())
                return;
            QFile f(outPath);
            if (!outPath.isEmpty() && f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                f.write(out->toUtf8());
            else
                QTextStream(stdout) << *out;
            QCoreApplication::exit(0);
        };
        s->m_frameLog(0.0, s->pixels());
        s->goBallistic(5000);
        return true;
    }
};

bool runPhysicsTest(PlatformScroller *scroller, const QString &scenario, const QString &outPath)
{
    return scroller && PhysicsTest::runAll(scroller, scenario, outPath);
}

} // namespace NativeExtras
