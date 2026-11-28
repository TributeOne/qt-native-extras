// SPDX-License-Identifier: BSD-3-Clause
// Page transition test of the test host (--route-test=<scenario|all>
// [--route-out=<file or directory>]): drives the host's own functions (openItem, goBack in
// Main.qml), real QTouchEvents sent to the window (Qt's delivery, the page's
// BouncingScroller, its gesture arena) and the navigators' frameTick() on a fixed 1 ms
// grid, and reads back the real item positions: the pages' x in the navigator, the
// barrier's and the shadow's colour alpha. tools/compare_route.py checks the CSVs against
// tools/flutter_ref.py route/backswipe.
//
// The host's window is the root object. The test needs from it (see Main.qml):
// - at least two PageNavigators as children, each with a QML property `tab` (0, 1), and
//   `currentTab`, which shows one of them;
// - openItem(index, immediate): pushes a page on the current tab's navigator; goBack(): pops
//   (a back button inside the page);
// - openControls(immediate): pushes a page without a scroller that has a button in the
//   back swipe strip at y = 400 and counts its clicks in `clicks`;
// - an AppShell whose ShellTabs hold those navigators.
//
// The bar model: while the test runs, the shell's backend is TestShellBackend
// (testshellbackend.h), a backend without bars that counts what the shell tells it: pushes and pops of each tab's
// bar and its depth. The checks use it to see that the shell reports each page change
// exactly once and at the right moment. It can also tap its own back button (backTap()),
// as a native bar does: the "native back" checks of the logic scenario.
//
// CSV: comment lines "# key=value ..." (width, samples, decision, bar model counts),
// "# check name: OK|FAIL" lines, then "t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha".
// A back swipe has two blocks: one row per touch move ("# drag", t = ms since touch down),
// then one row per frame after the release ("# release", t = ms since the first frame).
#include "routetest.h"

#include "appshell.h"
#include "bouncingscroller.h"
#include "pagenavigator.h"
#include "testshellbackend.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QPointingDevice>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>
#include <QTouchEvent>
#include <QtGui/private/qhighdpiscaling_p.h>
#include <qpa/qwindowsysteminterface.h>

#include <memory>

using namespace flutter;

namespace NativeExtras {

class RouteTest
{
public:
    explicit RouteTest(PageNavigator *n) : n(n) {}

    static QStringList scenarios()
    {
        return { "push", "pop", "backswipe-complete", "backswipe-cancel", "decide-200-v500",
                 "decide-100-v0", "decide-300-v-500", "during-push-100-complete", "during-push-100-cancel",
                 "during-push-250-complete", "during-push-250-cancel", "backswipe-plain-complete",
                 "backswipe-plain-cancel", "logic" };
    }

    bool setUp()
    {
        w = n->window();
        if (!w)
            return false;
        navs.clear();
        for (PageNavigator *nav : w->findChildren<PageNavigator *>())
            navs.append(nav);
        std::sort(navs.begin(), navs.end(), [](auto *a, auto *b) { return tabOf(a) < tabOf(b); });
        shell = w->findChild<AppShell *>();
        if (navs.size() < 2 || !shell)
            return false;
        // the test's backend instead of the host's bars, until tearDown
        backend = TestShellBackend::install(shell);
        for (PageNavigator *nav : navs) {
            nav->m_testMode = true; // frames come from here, not from the FrameClock
            nav->finish();
        }
        return true;
    }

    void tearDown()
    {
        for (PageNavigator *nav : navs) {
            nav->popToRoot();
            nav->m_testMode = false;
        }
        backend = nullptr;
        TestShellBackend::uninstall(shell);
    }

    bool run(const QString &name)
    {
        out.clear();
        reset();
        line(QStringLiteral("# scenario=%1 width=%2").arg(name, num(n->width())));
        if (name == "push")
            return pushPop(true);
        if (name == "pop")
            return pushPop(false);
        // slow drags (250 lp/s), position decides
        if (name == "backswipe-complete")
            return backswipe(swipe(2, 150), 8);
        if (name == "backswipe-cancel")
            return backswipe(swipe(2, 60), 8);
        // the same two on a page of controls, without a scroller: the navigator's own edge
        // strip; the touch goes down on a button
        if (name == "backswipe-plain-complete")
            return backswipe(swipe(2, 150), 8, true);
        if (name == "backswipe-plain-cancel")
            return backswipe(swipe(2, 60), 8, true);
        // the selftest cases of flutter_ref.py at 500 lp/s
        if (name == "decide-200-v500")
            return backswipe(swipe(4, 50), 8);
        if (name == "decide-100-v0")
            return backswipe(swipe(4, 25), 50); // lifted after 50 ms: 40 ms rule, v = 0
        if (name == "decide-300-v-500") {
            QList<double> xs = swipe(4, 88);
            for (int i = 0; i < 13; ++i)
                xs << xs.last() - 4; // 104 ms to the left: the 100 ms window sees only that
            return backswipe(xs, 8);
        }
        // back swipe that grabs the page while it is pushed (deliberate deviation from
        // Flutter): the edge drag wins 100 or 250 ms after the push started
        if (name == "during-push-100-complete")
            return duringPush(100, 2, 30, 8); // 250 lp/s, the position (0.41) decides
        if (name == "during-push-100-cancel")
            return duringPush(100, 2, 3, 8);  // 0.53: cancel, the push ends in 350 ms
        if (name == "during-push-250-complete")
            return duringPush(250, 4, 12, 8); // 500 lp/s flick: pop
        if (name == "during-push-250-cancel")
            return duringPush(250, 2, 30, 8); // 0.80: cancel
        if (name == "logic")
            return logic();
        line("# unknown scenario");
        return false;
    }

    QString out;

private:
    using Route = PageNavigator::Route;
    PageNavigator *n;
    QQuickWindow *w = nullptr;
    AppShell *shell = nullptr;
    TestShellBackend *backend = nullptr; // owned by the shell
    QList<PageNavigator *> navs;
    double now = 0;           // frame clock of the test, ms
    double touchBase = 100000;
    int pushes0 = 0, pops0 = 0;
    bool platformTouches = false; // see platformTouch()

    static QString num(double v) { return QString::number(v, 'g', 10); }
    void line(const QString &l) { out += l + '\n'; }
    void check(const QString &name, bool ok, const QString &detail = {})
    {
        line(QStringLiteral("# check %1: %2 %3").arg(name, ok ? "OK" : "FAIL", detail));
    }

    QObject *root() const { return w; }
    void call(const char *fn, const QVariant &a = {}, const QVariant &b = {})
    {
        if (b.isValid())
            QMetaObject::invokeMethod(root(), fn, Q_ARG(QVariant, a), Q_ARG(QVariant, b));
        else
            QMetaObject::invokeMethod(root(), fn, Q_ARG(QVariant, a));
    }
    void openItem(int i, bool immediate) { call("openItem", i, immediate); }
    void goBack() { QMetaObject::invokeMethod(root(), "goBack"); }
    // a page of controls without a scroller, with a button in the edge strip at y = 400
    void openControls(bool immediate) { call("openControls", immediate); }
    int buttonClicks() const { return top()->page->property("clicks").toInt(); }
    void setTab(int tab) { root()->setProperty("currentTab", tab); }
    static int tabOf(const PageNavigator *nav) { return nav->property("tab").toInt(); }

    // the bar model (see the top of this file)
    int pushes() const { return backend->pushes - pushes0; }
    int pops() const { return backend->pops - pops0; }
    int barDepth(int tab) const { return backend->depths.value(tab, -1); }
    QString barInfo() const
    {
        return QStringLiteral("(pushes %1, pops %2, bar depths %3/%4, Qt depths %5/%6, routes %7, gestures %8)")
                .arg(pushes()).arg(pops()).arg(barDepth(0)).arg(barDepth(1))
                .arg(navs[0]->depth()).arg(navs[1]->depth()).arg(navs[0]->m_routes.size())
                .arg(navs[0]->m_userGestures);
    }

    // every navigator, one frame per ms
    void advance(double ms)
    {
        for (int k = 0; k < int(ms); ++k) {
            for (PageNavigator *nav : navs)
                nav->frameTick(now);
            now += 1;
        }
    }

    // every stack back to its first page, the bar model's too
    void reset()
    {
        setTab(tabOf(n));
        for (PageNavigator *nav : navs)
            nav->popToRoot();
        advance(1);
        baseline();
    }
    void baseline()
    {
        pushes0 = backend->pushes;
        pops0 = backend->pops;
    }

    // ---------------------------------------------------------------- reading items

    Route *top() const { return n->m_routes.empty() ? nullptr : n->m_routes.back().get(); }
    Route *first() const { return n->m_routes.empty() ? nullptr : n->m_routes.front().get(); }
    double x(const Route *r) const
    {
        return r->page->mapToScene(QPointF()).x() - n->mapToScene(QPointF()).x();
    }
    static double alphaOf(const QQuickItem *frame, const char *name)
    {
        const QObject *o = frame->findChild<QObject *>(name);
        return o ? o->property("color").value<QColor>().alphaF() : qQNaN();
    }
    void row(double t, const Route *topRoute, const Route *bottom)
    {
        line(QStringLiteral("%1,%2,%3,%4,%5,%6")
                 .arg(num(t), num(topRoute->controller.value()), num(x(topRoute)), num(x(bottom)),
                      num(alphaOf(topRoute->frame, "shadowStop")), num(alphaOf(topRoute->frame, "barrier"))));
    }

    // ---------------------------------------------------------------- touches

    void touch(QEvent::Type type, QEventPoint::State state, QPointF scene)
    {
        static QPointingDevice device("route-test touch", 4712, QInputDevice::DeviceType::TouchScreen,
                                      QPointingDevice::PointerType::Finger,
                                      QInputDevice::Capability::Position, 1, 0);
        if (platformTouches) {
            platformTouch(state, scene);
            return;
        }
        QTouchEvent ev(type, &device, Qt::NoModifier, { QEventPoint(1, state, scene, w->mapToGlobal(scene)) });
        ev.setTimestamp(quint64(touchBase + now));
        QCoreApplication::sendEvent(w, &ev);
    }
    // The same touch as the platform plugin reports one, delivered at once. An event sent to
    // the window (above) cannot carry its position, so Qt Quick hit tests it at (0, 0);
    // enough for a page whose scroller covers everything, not for a control that has to be
    // hit. This is how Qt's own tests make touches (QTest::touchEvent), with the test's time
    // stamp.
    void platformTouch(QEventPoint::State state, QPointF scene)
    {
        static QPointingDevice *device = nullptr;
        if (!device) {
            device = new QPointingDevice("route-test platform touch", 4714,
                                         QInputDevice::DeviceType::TouchScreen,
                                         QPointingDevice::PointerType::Finger,
                                         QInputDevice::Capability::Position, 1, 0);
            QWindowSystemInterface::registerInputDevice(device);
        }
        QWindowSystemInterface::TouchPoint point;
        point.id = 1;
        point.state = state;
        point.pressure = state == QEventPoint::Released ? 0 : 1;
        const QPointF global = QHighDpi::toNativePixels(QPointF(w->mapToGlobal(scene)), w);
        point.area = QRectF(global - QPointF(0.5, 0.5), QSizeF(1, 1));
        QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                w, ulong(touchBase + now), device, { point });
    }
    void press(QPointF p) { touch(QEvent::TouchBegin, QEventPoint::Pressed, p); }
    void move(QPointF p) { touch(QEvent::TouchUpdate, QEventPoint::Updated, p); }
    void release(QPointF p) { touch(QEvent::TouchEnd, QEventPoint::Released, p); }
    // a drag from the current finger position by dx, steps of `step` lp every 8 ms
    void drag(QPointF &p, double dx, double step)
    {
        const int n = int(std::round(std::abs(dx) / step));
        for (int i = 0; i < n; ++i) {
            advance(8);
            p.rx() += dx > 0 ? step : -step;
            move(p);
        }
    }
    void tap(QPointF p)
    {
        press(p);
        advance(5);
        release(p);
    }

    // x positions of a swipe from x = 5: the slop (5 or 10 moves) and then `moves` more
    static QList<double> swipe(double step, int moves)
    {
        QList<double> xs { 5 };
        const int slop = int(std::floor(kTouchSlop / step)) + 1;
        for (int i = 0; i < slop + moves; ++i)
            xs << xs.last() + step;
        return xs;
    }

    // ---------------------------------------------------------------- scenarios

    bool pushPop(bool push)
    {
        if (!push) {
            openItem(5, true);
            baseline();
        } else {
            openItem(5, false);
        }
        Route *t = top();
        Route *b = first();
        const int id = t->id;
        if (!push)
            goBack();
        line(QStringLiteral("# direction=%1").arg(push ? "forward" : "reverse"));
        line("t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha");
        int done = -1;
        for (int k = 0; k <= 2000; ++k) {
            for (PageNavigator *nav : navs)
                nav->frameTick(now + k);
            if (!n->find(id)) { // finalized after the pop
                done = k;
                break;
            }
            row(k, t, b);
            if (t->controller.status() == AnimationStatus::Completed) {
                done = k;
                break;
            }
        }
        now += done + 1;
        line(QStringLiteral("# done_ms=%1").arg(done));
        if (push) {
            check("push: one push reported, no pop", pushes() == 1 && pops() == 0, barInfo());
            check("push: covered page offstage", !b->frame->isVisible());
        } else {
            check("pop: one pop reported", pushes() == 0 && pops() == 1 && barDepth(0) == 0, barInfo());
            check("pop: page removed", n->m_routes.size() == 1 && n->depth() == 1);
        }
        return done > 0;
    }

    // a back swipe through real touch events: rows per move, release, rows per frame
    bool backswipe(const QList<double> &xs, double liftAfter, bool plain = false)
    {
        if (plain)
            openControls(true);
        else
            openItem(5, true);
        platformTouches = plain;
        advance(1);
        baseline();
        Route *t = top();
        Route *b = first();
        const int id = t->id;
        const double y = 400;
        QStringList samples;
        const double t0 = now;
        line("# drag");
        line("t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha");
        press(QPointF(xs[0], y));
        samples << QStringLiteral("0:%1").arg(num(xs[0]));
        const bool startedAtDown = n->userGestureInProgress();
        for (int i = 1; i < xs.size(); ++i) {
            advance(8);
            move(QPointF(xs[i], y));
            samples << QStringLiteral("%1:%2").arg(num(now - t0), num(xs[i]));
            row(now - t0, t, b);
        }
        const bool gesture = n->userGestureInProgress();
        const double releaseX = x(t);
        const double lastMove = now - t0;
        advance(liftAfter);
        release(QPointF(xs.last(), y));
        const bool popped = !n->find(id) || t->popping;
        line(QStringLiteral("# samples=%1 lift_ms=%2 release_x=%3 decision=%4")
                 .arg(samples.join(','), num(now - t0), num(releaseX), popped ? "complete" : "cancel"));
        line(QStringLiteral("# bar_pops=%1 last_move_ms=%2").arg(pops()).arg(num(lastMove)));
        check("swipe: edge drag won, not at touch down", gesture && !startedAtDown);
        check(popped ? "complete: exactly one pop reported at the decision" : "cancel: no pop reported",
              pops() == (popped ? 1 : 0) && pushes() == 0, barInfo());
        line("# release");
        line("t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha");
        int done = -1;
        for (int k = 0; k <= 2000; ++k) {
            for (PageNavigator *nav : navs)
                nav->frameTick(now + k);
            if (!n->find(id)) {
                done = k;
                break;
            }
            row(k, t, b);
            if (!t->controller.isAnimating()) {
                done = k;
                break;
            }
        }
        now += done + 1;
        platformTouches = false;
        line(QStringLiteral("# done_ms=%1").arg(done));
        check("after the release: gesture over, depth right", !n->userGestureInProgress()
                  && n->depth() == (popped ? 1 : 2) && int(n->m_routes.size()) == n->depth()
                  && barDepth(0) == (popped ? 0 : 1), barInfo());
        return done > 0;
    }

    // a back swipe that grabs a page during its push: frames of the push (1 ms grid) with
    // the touch down and the slop moves in between, the accepting move at grabMs, then a
    // drag of `moves` steps every 8 ms and the release. CSV blocks: "# push" (t = ms since
    // the push), "# grab" (the state right after the accepting move), "# drag", "# release".
    bool duringPush(int grabMs, double step, int moves, double liftAfter)
    {
        baseline();
        openItem(5, false);
        Route *t = top();
        Route *b = first();
        const int id = t->id;
        const double y = 400;
        const QList<double> xs = swipe(step, moves);
        const int slopMoves = int(std::floor(kTouchSlop / step)) + 1;
        const int downMs = grabMs - 8 * slopMoves;
        QStringList samples;
        double t0 = 0;
        QString lastPushRow;
        double last[4] = {}, grabbed[4] = {};
        const auto state = [&](double *v) {
            v[0] = x(t);
            v[1] = x(b);
            v[2] = alphaOf(t->frame, "shadowStop");
            v[3] = alphaOf(t->frame, "barrier");
        };
        line("# push");
        line("t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha");
        double pushValue = 0;
        bool accepted = false;
        for (int k = 0; k <= grabMs; ++k) {
            for (PageNavigator *nav : navs)
                nav->frameTick(now);
            row(k, t, b);
            state(last);
            pushValue = t->controller.value();
            if (k == downMs) {
                t0 = now;
                press(QPointF(xs[0], y));
                samples << QStringLiteral("0:%1").arg(num(xs[0]));
            } else if (k > downMs && (k - downMs) % 8 == 0) {
                const int i = (k - downMs) / 8;
                move(QPointF(xs[i], y));
                samples << QStringLiteral("%1:%2").arg(num(now - t0), num(xs[i]));
                accepted = n->userGestureInProgress();
                if (accepted != (k == grabMs))
                    break;
            }
            now += 1;
        }
        // the grab frame: what the next frame shows (nothing ticks for the grabbed route)
        line("# grab");
        line("t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha");
        row(grabMs, t, b);
        state(grabbed);
        double jumpLp = 0, jumpAlpha = 0;
        for (int i = 0; i < 4; ++i)
            (i < 2 ? jumpLp : jumpAlpha) = std::max(i < 2 ? jumpLp : jumpAlpha, std::abs(grabbed[i] - last[i]));
        const auto g = t->grab.value_or(Route::Grab { qQNaN(), qQNaN(), qQNaN(), qQNaN() });
        line(QStringLiteral("# push_value=%1 grab_value=%2 grab_secondary=%3 grab_shadow=%4 grab_barrier=%5 jump_lp=%6 jump_alpha=%7")
                 .arg(num(pushValue), num(g.value), num(g.secondary), num(g.shadow), num(g.barrier),
                      num(jumpLp), num(jumpAlpha)));
        check("during push: edge drag wins at the accepting move, the push stops",
              accepted && !t->controller.isAnimating() && t->grab.has_value());
        check("grab frame: no jump (slop dropped, so no finger travel counts)", jumpLp < 1e-9 && jumpAlpha < 1e-12,
              QStringLiteral("%1 lp, alpha %2").arg(num(jumpLp), num(jumpAlpha)));
        line("# drag");
        line("t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha");
        for (int i = slopMoves + 1; i < xs.size(); ++i) {
            advance(i == slopMoves + 1 ? 7 : 8); // the push loop already went 1 ms on
            move(QPointF(xs[i], y));
            samples << QStringLiteral("%1:%2").arg(num(now - t0), num(xs[i]));
            row(now - t0, t, b);
        }
        const double releaseX = x(t);
        const double releaseValue = t->controller.value();
        const double lastMove = now - t0;
        advance(liftAfter);
        release(QPointF(xs.last(), y));
        const bool popped = !n->find(id) || t->popping;
        line(QStringLiteral("# samples=%1 lift_ms=%2 release_x=%3 release_value=%4 decision=%5")
                 .arg(samples.join(','), num(now - t0), num(releaseX), num(releaseValue), popped ? "complete" : "cancel"));
        line(QStringLiteral("# bar_pops=%1 last_move_ms=%2").arg(pops()).arg(num(lastMove)));
        check(popped ? "complete: exactly one pop reported at the decision" : "cancel: no pop reported",
              pops() == (popped ? 1 : 0) && pushes() == 1, barInfo());
        line("# release");
        line("t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha");
        int done = -1;
        for (int k = 0; k <= 2000; ++k) {
            for (PageNavigator *nav : navs)
                nav->frameTick(now + k);
            if (!n->find(id)) {
                done = k;
                break;
            }
            row(k, t, b);
            if (!t->controller.isAnimating()) {
                done = k;
                break;
            }
        }
        now += done + 1;
        line(QStringLiteral("# done_ms=%1").arg(done));
        check("after the release: gesture over, depth right, grab dropped", !n->userGestureInProgress()
                  && n->depth() == (popped ? 1 : 2) && int(n->m_routes.size()) == n->depth()
                  && barDepth(0) == (popped ? 0 : 1) && (popped || (!t->grab && t->controller.value() == 1.0
                  && t->controller.status() == AnimationStatus::Completed)), barInfo());
        return done > 0;
    }

    void settle()
    {
        advance(700);
    }

    bool logic()
    {
        PageNavigator *a = navs[0];
        PageNavigator *b = navs[1];
        const double y = 400;
        QPointF p;
        const auto routes = [](PageNavigator *nav) { return int(nav->m_routes.size()); };
        const auto rootScroller = [&] { return a->m_routes.front()->scroller.data(); };
        bool ok = true;
        const auto c = [&](const QString &name, bool cond, const QString &detail = {}) {
            ok &= cond;
            check(name, cond, detail);
        };
        c("test backend active", TestShellBackend::installed(shell) == backend);

        // push: one push reported. While it runs the edge strip is ON: deliberate deviation
        // from Flutter (popGestureEnabled waits for the completed push).
        // A flick at 500 lp/s from the screen edge grabs the page and pops it.
        openItem(3, false);
        c("push: one push reported", pushes() == 1 && a->depth() == 2 && barDepth(0) == 1, barInfo());
        advance(100);
        p = QPointF(5, y);
        press(p);
        drag(p, 40, 4);
        c("push running: back swipe grabs the page (deliberate deviation from Flutter)",
          a->userGestureInProgress() && !top()->controller.isAnimating() && top()->grab.has_value(),
          num(top()->controller.value()));
        release(p);
        c("push running: grabbed and flicked: one pop reported", pops() == 1 && a->depth() == 1 && barDepth(0) == 0,
          barInfo());
        settle();
        c("push running: grabbed page removed, gesture over", routes(a) == 1 && !a->userGestureInProgress());
        // a tap at the screen edge during the push does not grab (the slop), the push goes on
        baseline();
        openItem(3, false);
        advance(100);
        const double valueBefore = top()->controller.value();
        tap(QPointF(5, y));
        advance(1);
        c("push running: tap at the edge does not stop the push", !a->userGestureInProgress()
              && top()->controller.isAnimating() && top()->controller.value() > valueBefore,
          num(top()->controller.value()));
        // the barrier takes a tap on the uncovered part of the page below
        tap(QPointF(20, y));
        c("push running: barrier absorbs taps on the page below", pushes() == 1 && a->depth() == 2, barInfo());
        settle();
        c("push done: edge strip on, page below offstage",
          top()->controller.status() == AnimationStatus::Completed && top()->scroller->m_edgeEnabled
              && !a->m_routes.front()->frame->isVisible());

        // swipe and cancel: nothing reported
        p = QPointF(5, y);
        press(p);
        drag(p, 80, 2);
        c("swipe: user gesture, pages linear", a->userGestureInProgress() && top()->scroller->m_contentIgnored
              && rootScroller()->m_contentIgnored);
        advance(8);
        release(p);
        c("swipe cancel: no pop reported", pops() == 0 && a->depth() == 2, barInfo());
        settle();
        c("swipe cancel: back in place", top()->controller.value() == 1.0 && !a->userGestureInProgress());

        // swipe and complete: exactly one pop reported, at the decision
        p = QPointF(5, y);
        press(p);
        drag(p, 300, 4);
        advance(60); // still: v = 0, the position decides
        release(p);
        c("swipe complete: one pop reported at once", pops() == 1 && a->depth() == 1 && barDepth(0) == 0, barInfo());
        // pages ignore touches while the drop animation runs (user gesture)
        advance(100);
        press(QPointF(200, y));
        const bool rootTook = rootScroller()->m_touch.state != BouncingScroller::Touch::None;
        advance(40);
        release(QPointF(200, y));
        c("drop animation: pages ignore touches", !rootTook && pushes() == 1, barInfo());
        settle();
        c("swipe complete: page removed, gesture over", routes(a) == 1 && !a->userGestureInProgress());

        // native back button: the bar asks the shell to go back; no pop reported to the bar
        openItem(4, true);
        backend->backTap();
        c("native back: Qt pops, no native pop call", pops() == 1 && a->depth() == 1 && barDepth(0) == 0
              && top()->popping, barInfo());
        settle();
        c("native back: page removed", routes(a) == 1);

        // double tap on the native back button
        openItem(1, true);
        openItem(2, true);
        backend->backTap();
        backend->backTap();
        c("native double back: two Qt pops", a->depth() == 1 && barDepth(0) == 0 && pops() == 1, barInfo());
        settle();
        c("native double back: pages removed", routes(a) == 1);

        // double tap on the back button during the pop
        openItem(1, true);
        openItem(2, true);
        goBack();
        advance(30);
        goBack();
        c("double back: two pops, two pops reported", a->depth() == 1 && barDepth(0) == 0 && pops() == 3,
          barInfo());
        settle();
        c("double back: pages removed", routes(a) == 1);

        // during a pop the revealed page takes touches: a tap opens an item (push during pop)
        openItem(6, true);
        const int pushesBefore = pushes();
        goBack();
        advance(100);
        tap(QPointF(200, y));
        c("pop running: tap on the revealed list pushes", pushes() == pushesBefore + 1 && a->depth() == 2
              && barDepth(0) == 1
              && routes(a) == 3, barInfo());
        settle();
        c("push during pop: popped page gone, page below follows the new one",
          routes(a) == 2 && a->m_routes.front()->secondary == top()->id
              && top()->controller.status() == AnimationStatus::Completed);
        goBack();
        settle();

        // tab switch while a push runs: it ends in the hidden tab
        openItem(9, false);
        advance(100);
        setTab(1);
        settle();
        c("tab switch during push", a->depth() == 2 && top()->controller.status() == AnimationStatus::Completed
              && b->depth() == 1 && barDepth(0) == 1 && barDepth(1) == 0, barInfo());
        setTab(0);

        // tab switch during a swipe: canceled, the position (0.3) decides: pop in tab 0
        p = QPointF(5, y);
        press(p);
        drag(p, 300, 4);
        const int popsBefore = pops();
        setTab(1);
        c("tab switch during swipe: pop of tab 0 reported", pops() == popsBefore + 1 && a->depth() == 1
              && barDepth(0) == 0 && barDepth(1) == 0, barInfo());
        release(p);
        settle();
        c("tab switch during swipe: settled", routes(a) == 1 && !a->userGestureInProgress());
        setTab(0);

        const int popsMid = pops();
        // native back while swiping: the shell waits for the swipe's end (in Flutter the
        // page's back button ignores touches during a swipe). Swipe canceled: then the
        // pending pop runs; no pop reported to the bar.
        openItem(4, true);
        p = QPointF(5, y);
        press(p);
        drag(p, 100, 2);
        backend->backTap();
        const bool waited = !top()->popping && a->depth() == 2 && barDepth(0) == 0;
        drag(p, 20, 2);
        advance(8);
        release(p);
        const bool canceled = !top()->popping;
        advance(360); // the cancel animation ends, the pending pop starts
        const bool poppedAfter = a->depth() == 1;
        settle();
        c(QStringLiteral("native back during swipe, swipe canceled: pop afterwards (waited %1, canceled %2, popped %3)")
                  .arg(waited).arg(canceled).arg(poppedAfter),
          waited && canceled && poppedAfter && pops() == popsMid && routes(a) == 1 && barDepth(0) == 0
              && !a->userGestureInProgress(), barInfo());

        // the same with a swipe that completes: its pop is the pending one, none reported
        openItem(4, true);
        p = QPointF(5, y);
        press(p);
        drag(p, 300, 4);
        backend->backTap();
        advance(60);
        release(p);
        settle();
        c("native back during swipe, swipe completes: one pop in all", pops() == popsMid && routes(a) == 1
              && a->depth() == 1 && barDepth(0) == 0 && !a->userGestureInProgress(), barInfo());

        // swipe right after the push completed (501 ms)
        openItem(2, false);
        advance(505);
        p = QPointF(5, y);
        press(p);
        drag(p, 300, 4);
        advance(60);
        release(p);
        settle();
        c("swipe right after push", routes(a) == 1 && barDepth(0) == 0 && pops() == popsMid + 1, barInfo());

        // a second swipe on the page below while the first one's drop animation runs: that
        // page is not the first, its strip lies outside the IgnorePointer and is alone
        openItem(1, true);
        openItem(2, true);
        p = QPointF(5, y);
        press(p);
        drag(p, 300, 4);
        advance(60);
        release(p);
        advance(50);
        p = QPointF(5, y);
        press(p);
        const bool secondAtDown = a->m_userGestures == 2;
        drag(p, 300, 4);
        advance(60);
        release(p);
        settle();
        c("second swipe during the drop animation", secondAtDown && routes(a) == 1 && a->depth() == 1
              && barDepth(0) == 0 && pops() == popsMid + 3 && !a->userGestureInProgress(), barInfo());

        // a page of controls, without a scroller: the navigator's own edge strip. A tap on a
        // button inside the strip reaches the button.
        openControls(true);
        advance(1);
        platformTouches = true;
        const int popsPlain = pops();
        c("plain page: no scroller", !top()->scroller && a->depth() == 2);
        tap(QPointF(10, y));
        c("plain page: tap in the edge strip reaches the button", buttonClicks() == 1
              && !a->userGestureInProgress() && a->depth() == 2,
          QStringLiteral("clicks %1").arg(buttonClicks()));
        // a drag from the button: the button's until the slop, then the back swipe; the
        // button is not clicked
        p = QPointF(5, y);
        press(p);
        const bool plainAtDown = a->userGestureInProgress();
        drag(p, 16, 2);
        const bool plainBeforeSlop = a->userGestureInProgress();
        drag(p, 64, 2);
        c("plain page: edge drag wins past the slop, not before",
          !plainAtDown && !plainBeforeSlop && a->userGestureInProgress()
              && top()->controller.value() < 1.0 && rootScroller()->m_contentIgnored,
          num(top()->controller.value()));
        advance(8);
        release(p);
        c("plain page: swipe cancel: no pop, no click", pops() == popsPlain && a->depth() == 2
              && buttonClicks() == 1, barInfo());
        settle();
        c("plain page: swipe cancel: back in place", top()->controller.value() == 1.0
              && !a->userGestureInProgress());
        // a vertical drag in the strip is not a back swipe
        p = QPointF(5, 600);
        press(p);
        for (int i = 0; i < 20; ++i) {
            advance(8);
            p.ry() -= 4;
            move(p);
        }
        drag(p, 60, 4);
        const bool verticalSwiped = a->userGestureInProgress();
        release(p);
        c("plain page: vertical drag in the strip is no back swipe", !verticalSwiped && a->depth() == 2);
        // swipe and complete from the page's background
        p = QPointF(5, 600);
        press(p);
        drag(p, 300, 4);
        advance(60);
        release(p);
        c("plain page: swipe complete: one pop reported at once", pops() == popsPlain + 1 && a->depth() == 1
              && barDepth(0) == 0, barInfo());
        settle();
        c("plain page: swipe complete: page removed, gesture over", routes(a) == 1
              && !a->userGestureInProgress());
        // while a push runs the strip grabs a plain page too (deliberate deviation)
        openControls(false);
        advance(100);
        p = QPointF(5, 600);
        press(p);
        drag(p, 40, 4);
        const bool plainGrabbed = a->userGestureInProgress() && !top()->controller.isAnimating()
                && top()->grab.has_value();
        release(p);
        settle();
        c("plain page: push running: back swipe grabs the page", plainGrabbed && routes(a) == 1
              && pops() == popsPlain + 2 && !a->userGestureInProgress(), barInfo());
        platformTouches = false;

        // pageColor changed while pages exist (the system's appearance switches): every
        // route's background follows, also the first one's
        openControls(true);
        const QColor colorBefore = a->pageColor();
        const QColor newColor(0x12, 0x34, 0x56);
        const auto background = [](const Route *r) {
            return r->frame->property("pageColor").value<QColor>();
        };
        a->setProperty("pageColor", newColor);
        c("pageColor change reaches the existing routes", background(first()) == newColor
              && background(top()) == newColor, background(first()).name());
        a->setProperty("pageColor", colorBefore);
        goBack();
        settle();

        line(QStringLiteral("# logic=%1").arg(ok ? "OK" : "FAIL"));
        return true;
    }

public:
    // runs `scenario` (or "all") and writes the CSV(s)
    static bool runAll(PageNavigator *navigator, const QString &scenario, const QString &outPath)
    {
        RouteTest test(navigator);
        if (!test.setUp())
            return false;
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
                qWarning("route test: cannot write %s", qPrintable(path));
                ok = false;
                continue;
            }
            f.write(test.out.toUtf8());
        }
        test.tearDown();
        return ok;
    }
};

bool runRouteTest(PageNavigator *navigator, const QString &scenario, const QString &outPath)
{
    return navigator && RouteTest::runAll(navigator, scenario, outPath);
}

// a back swipe in real time: the frames come from the real render loop and FrameClock (no
// test mode), so the frame log sees it like a finger's
void sendBackSwipe(PageNavigator *navigator, qreal distance, int durationMs)
{
    QQuickWindow *w = navigator ? navigator->window() : nullptr;
    if (!w)
        return;
    static QPointingDevice device("back-swipe touch", 4713, QInputDevice::DeviceType::TouchScreen,
                                  QPointingDevice::PointerType::Finger,
                                  QInputDevice::Capability::Position, 1, 0);
    static QElapsedTimer clock;
    if (!clock.isValid())
        clock.start();
    const QPointer<QQuickWindow> win(w);
    const auto send = [win](QEvent::Type type, QEventPoint::State state, QPointF scene) {
        if (!win)
            return;
        QTouchEvent ev(type, &device, Qt::NoModifier,
                       { QEventPoint(1, state, scene, win->mapToGlobal(scene)) });
        ev.setTimestamp(quint64(100000 + clock.elapsed())); // not 0: Qt takes 0 as unset
        QCoreApplication::sendEvent(win, &ev);
    };
    const qreal y = navigator->height() / 2;
    const int steps = std::max(1, durationMs / 8);
    const qreal startX = 5;
    send(QEvent::TouchBegin, QEventPoint::Pressed, QPointF(startX, y));
    auto *timer = new QTimer(navigator);
    timer->setTimerType(Qt::PreciseTimer);
    timer->setInterval(8);
    auto step = std::make_shared<int>(0);
    QObject::connect(timer, &QTimer::timeout, navigator, [=] {
        const int k = ++*step;
        const QPointF p(startX + distance * std::min(k, steps) / steps, y);
        if (k <= steps) {
            send(QEvent::TouchUpdate, QEventPoint::Updated, p);
        } else {
            send(QEvent::TouchEnd, QEventPoint::Released, p);
            timer->stop();
            timer->deleteLater();
        }
    });
    timer->start();
}

} // namespace NativeExtras
