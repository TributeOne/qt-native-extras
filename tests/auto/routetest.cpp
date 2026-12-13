// SPDX-License-Identifier: BSD-3-Clause
// Page transition test of the test host (--route-test=<scenario|all>
// [--route-out=<file or directory>]): drives the host's own functions (openItem, goBack in
// Main.qml), real QTouchEvents sent to the window (Qt's delivery, the page's
// PlatformScroller, its gesture arena) and the navigators' frameTick() on a fixed 1 ms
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
// - an AppShell whose ShellTabs hold those navigators;
// - openInsetPage(plain): pushes a list page whose margins are AppShell.topInset and
//   AppShell.bottomInset and that sets no NavigationBar property, as a plain ListView or
//   with a PlatformScroller; setTopTitle(title) and addTopAction() set NavigationBar
//   properties of the top page.
//
// The bar model: while the test runs, the shell's backend is TestShellBackend
// (testshellbackend.h), a backend without bars that counts what the shell tells it: pushes and pops of each tab's
// bar and its depth. The checks use it to see that the shell reports each page change
// exactly once and at the right moment. It can also tap its own back button (backTap()),
// as a native bar does: the "native back" checks of the logic scenario. It also reports
// insets and accessibility settings as bars would (the "insets", "late bar" and "drawn
// effect" checks of the logic scenario, see insetChecks, lateBarChecks, drawnEffectChecks).
//
// CSV: comment lines "# key=value ..." (width, samples, decision, bar model counts),
// "# check name: OK|FAIL" lines, then "t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha".
// A back swipe has two blocks: one row per touch move ("# drag", t = ms since touch down),
// then one row per frame after the release ("# release", t = ms since the first frame).
//
// The scenarios named "fade-..." run with PageNavigator.FadeTransition (Flutter's Android
// page transition), all others with SlideTransition, whatever the platform's own is. Their
// rows are "t_ms,controller," and for the top and the bottom page each: x and y of its top
// left corner in the navigator, its scale, its opacity and the radius of its round corners.
// The system's back gesture is reported to SystemBack, as the platform does it: one row
// per progress ("# drag", t = its number), then one per frame after the system's commit or
// cancel ("# release"). tools/compare_route.py checks them against
// tools/flutter_ref.py androidroute/predictiveback.
#include "routetest.h"

#include "appshell.h"
#include "platformscroller.h"
#include "pagenavigator.h"
#include "systemback_p.h"
#include "testshellbackend.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QKeyEvent>
#include <QOperatingSystemVersion>
#include <QPointingDevice>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>
#include <QTouchEvent>
#include <QtGui/private/qhighdpiscaling_p.h>
#include <qpa/qwindowsysteminterface.h>

#include <functional>
#include <memory>

using namespace flutter;

namespace NativeExtras {

namespace {

// an item with the focus that takes the back key, as a Keys.onBackPressed handler does
class BackKeyTaker : public QQuickItem
{
public:
    int taken = 0;

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Back)
            ++taken;
        else
            event->ignore();
    }
};

} // namespace

class RouteTest
{
public:
    explicit RouteTest(PageNavigator *n) : n(n) {}

    static QStringList scenarios()
    {
        return { "push", "pop", "backswipe-complete", "backswipe-cancel", "decide-200-v500",
                 "decide-100-v0", "decide-300-v-500", "during-push-100-complete", "during-push-100-cancel",
                 "during-push-250-complete", "during-push-250-cancel", "backswipe-plain-complete",
                 "backswipe-plain-cancel", "logic", "fade-push", "fade-pop", "fade-back-commit",
                 "fade-back-cancel", "fade-back-right-commit", "fade-back-during-push",
                 "fade-logic" };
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
        transitionBefore = n->pageTransition();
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
            nav->setPageTransition(transitionBefore);
            nav->m_testMode = false;
        }
        backend = nullptr;
        TestShellBackend::uninstall(shell);
    }

    bool run(const QString &name)
    {
        out.clear();
        fade = name.startsWith("fade-");
        for (PageNavigator *nav : navs) {
            nav->setPageTransition(fade ? PageNavigator::FadeTransition
                                        : PageNavigator::SlideTransition);
        }
        reset();
        line(QStringLiteral("# scenario=%1 width=%2").arg(name, num(n->width())));
        if (name == "fade-push")
            return pushPop(true);
        if (name == "fade-pop")
            return pushPop(false);
        if (name == "fade-back-commit")
            return fadeBack(true, false);
        if (name == "fade-back-cancel")
            return fadeBack(false, false);
        if (name == "fade-back-right-commit")
            return fadeBack(true, true);
        if (name == "fade-back-during-push")
            return fadeBackDuringPush();
        if (name == "fade-logic")
            return fadeLogic();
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
    bool fade = false;            // a "fade-..." scenario: its rows, see the top of this file
    PageNavigator::PageTransition transitionBefore = PageNavigator::PlatformTransition;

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
    // What a page shows, read from the items: its top left corner in the navigator and its
    // scale (from where its corners are mapped to), the opacity of the item that holds it
    // and the radius of the shape it is clipped to.
    struct Shown {
        double x, y, scale, opacity, radius;
    };
    Shown shown(const Route *r) const
    {
        const QPointF origin = n->mapToScene(QPointF());
        const QPointF corner = r->page->mapToScene(QPointF()) - origin;
        const double right = r->page->mapToScene(QPointF(r->page->width(), 0)).x() - origin.x();
        const QObject *mask = r->frame->findChild<QObject *>("cornerMask");
        return { corner.x(), corner.y(), (right - corner.x()) / r->page->width(),
                 r->page->parentItem()->opacity(),
                 mask ? mask->property("radius").toDouble() : qQNaN() };
    }
    // the scale is a quotient of mapped positions: the last bit is not its own
    static bool unscaled(const Shown &s) { return std::abs(s.scale - 1) < 1e-12; }
    static bool identity(const Shown &s)
    {
        return s.x == 0 && s.y == 0 && unscaled(s) && s.opacity == 1 && s.radius == 0;
    }
    static QString text(const Shown &s)
    {
        return QStringLiteral("%1,%2,%3,%4,%5")
                .arg(num(s.x), num(s.y), num(s.scale), num(s.opacity), num(s.radius));
    }
    const char *header() const
    {
        return fade ? "t_ms,controller,top_x,top_y,top_scale,top_opacity,top_radius,"
                      "bottom_x,bottom_y,bottom_scale,bottom_opacity,bottom_radius"
                    : "t_ms,controller,top_x,bottom_x,shadow_alpha,barrier_alpha";
    }
    void row(double t, const Route *topRoute, const Route *bottom)
    {
        if (fade) {
            line(QStringLiteral("%1,%2,%3,%4")
                     .arg(num(t), num(topRoute->controller.value()), text(shown(topRoute)),
                          text(shown(bottom))));
            return;
        }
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
        line(header());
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

    // ---------------------------------------------------------------- fade scenarios

    // rows per frame until the route is gone or its animation ended; the number of frames
    int framesUntilDone(const Route *t, const Route *b, int id)
    {
        line("# release");
        line(header());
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
        return done;
    }

    // The system's back gesture on a pushed page, reported to SystemBack as the platform
    // does: the start, progress events with the touch's y (in the system's unit), then the
    // system's commit or cancel.
    bool fadeBack(bool commit, bool rightEdge)
    {
        SystemBack *back = SystemBack::instance();
        if (!back)
            return false;
        openItem(5, true);
        advance(1);
        baseline();
        Route *t = top();
        Route *b = first();
        const int id = t->id;
        const double startY = 300;
        // progress and touch y; the last one is where the system ends the gesture
        QList<QPointF> events { { 0.1, 300 },   { 0.25, 340 }, { 0.5, 400 }, { 0.75, 1300 },
                                { 1.0, 5000 }, { 0.6, 120 },  { 0.3, -900 } };
        events << (commit ? QPointF(0.35, 520) : QPointF(0.6, 180));
        back->started(startY, rightEdge);
        const bool takenAtStart = n->userGestureInProgress();
        QStringList reported;
        line("# drag");
        line(header());
        for (int i = 0; i < events.size(); ++i) {
            advance(8);
            back->progressed(events[i].x(), events[i].y());
            reported << QStringLiteral("%1:%2").arg(num(events[i].x()), num(events[i].y()));
            row(i, t, b);
        }
        const bool previewed = n->userGestureInProgress() && t->preview.has_value()
                && b->frame->isVisible() && !b->frame->property("backdrop").toBool();
        const QSizeF screen = n->screenSize();
        line(QStringLiteral("# events=%1 start_y=%2 edge=%3 end=%4 height=%5 screen_width=%6 "
                            "screen_height=%7")
                     .arg(reported.join(','), num(startY), rightEdge ? "right" : "left",
                          commit ? "commit" : "cancel", num(n->height()), num(screen.width()),
                          num(screen.height())));
        advance(8);
        if (commit)
            back->invoked();
        else
            back->cancelled();
        check("fade back: the page is taken with the first progress, the page below shows",
              !takenAtStart && previewed);
        check(commit ? "fade back commit: one pop reported at once, the gesture goes on"
                     : "fade back cancel: no pop reported, the gesture goes on",
              pops() == (commit ? 1 : 0) && pushes() == 0 && t->popping == commit
                  && n->userGestureInProgress() && n->depth() == (commit ? 1 : 2),
              barInfo());
        const int done = framesUntilDone(t, b, id);
        check(commit ? "fade back commit: gesture over, page removed, the page below in place"
                     : "fade back cancel: gesture over, page in place, the page below offstage",
              !n->userGestureInProgress() && n->depth() == (commit ? 1 : 2)
                  && int(n->m_routes.size()) == n->depth() && barDepth(0) == (commit ? 0 : 1)
                  && (commit ? identity(shown(b))
                             : identity(shown(top())) && !top()->preview && !b->frame->isVisible()),
              barInfo());
        return done > 0;
    }

    // A back gesture that begins while the page is still pushed: no preview (Flutter's
    // popGestureEnabled), the push goes on; the system's commit pops the page, and the
    // push's transition runs backwards from where it is.
    bool fadeBackDuringPush()
    {
        SystemBack *back = SystemBack::instance();
        if (!back)
            return false;
        baseline();
        openItem(5, false);
        Route *t = top();
        Route *b = first();
        const int id = t->id;
        advance(136); // frames at 0..135 ms: 0.3
        const double value = t->controller.value();
        back->started(300, false);
        back->progressed(0.2, 320);
        advance(8);
        back->progressed(0.4, 340);
        check("fade back during a push: no preview, the push goes on",
              !n->userGestureInProgress() && !t->preview && t->controller.isAnimating()
                  && t->controller.value() > value
                  && t->controller.status() == AnimationStatus::Forward,
              num(t->controller.value()));
        // the reference starts where the pop does
        for (int k = 0; k < 2000 && t->controller.value() < 0.5; ++k)
            advance(1);
        line(QStringLiteral("# start_value=%1").arg(num(t->controller.value())));
        back->invoked();
        check("fade back during a push: the commit is a plain pop",
              pops() == 1 && t->popping && !n->userGestureInProgress()
                  && t->controller.status() == AnimationStatus::Reverse, barInfo());
        const int done = framesUntilDone(t, b, id);
        check("fade back during a push: page removed", n->m_routes.size() == 1 && n->depth() == 1
                  && identity(shown(first())), barInfo());
        return done > 0;
    }

    bool fadeLogic()
    {
        PageNavigator *a = navs[0];
        SystemBack *back = SystemBack::instance();
        const double y = 400;
        const double width = a->width();
        QPointF p;
        const auto routes = [](PageNavigator *nav) { return int(nav->m_routes.size()); };
        const auto flag = [](const Route *r, const char *name) {
            return r->frame->property(name).toBool();
        };
        const auto alpha = [](const Route *r, const char *name) {
            return r->frame->property(name).toDouble();
        };
        const auto layered = [](const Route *r) {
            return QQmlProperty::read(r->page->parentItem(), "layer.enabled").toBool();
        };
        bool ok = true;
        const auto c = [&](const QString &name, bool cond, const QString &detail = {}) {
            ok &= cond;
            check(name, cond, detail);
        };
        if (!back) {
            c("fade: system back available", false);
            return true;
        }

        // the platform's own transition: the fade on Android, the slide everywhere else
        const bool android
                = QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Android;
        a->setPageTransition(PageNavigator::PlatformTransition);
        const PageNavigator::PageTransition platform = a->m_activeTransition;
        a->setPageTransition(PageNavigator::FadeTransition);
        c("fade: PlatformTransition is FadeTransition on Android and SlideTransition elsewhere",
          platform == (android ? PageNavigator::FadeTransition : PageNavigator::SlideTransition)
              && a->m_activeTransition == PageNavigator::FadeTransition);

        // a push: the page below fades on the page color, no barrier color, no shadow; the
        // barrier still takes the touches
        openItem(3, false);
        advance(60);
        const Shown below = shown(first());
        const Shown above = shown(top());
        c("fade push: both pages fade and slide a part of a quarter of the width",
          above.x > 0 && above.x < 0.25 * width && above.opacity > 0 && above.opacity < 1
              && below.x < 0 && below.x > -0.25 * width && below.opacity > 0 && below.opacity < 1
              && unscaled(above) && unscaled(below) && above.radius == 0,
          text(above) + " / " + text(below));
        c("fade push: page color behind the page below, pages drawn as one, no barrier color, "
          "no shadow",
          flag(first(), "backdrop") && !flag(top(), "backdrop") && layered(first())
              && layered(top())
              && alpha(top(), "barrierAlpha") == 0 && alpha(top(), "shadowAlpha") == 0);
        tap(QPointF(200, y));
        c("fade push: barrier absorbs taps on the page below", pushes() == 1 && a->depth() == 2,
          barInfo());
        advance(60);
        c("fade push: the page below is gone after a quarter of the time",
          shown(first()).opacity == 0 && shown(top()).opacity < 1 && first()->frame->isVisible());
        settle();
        c("fade push done: 450 ms, pages plain again, the page below offstage",
          top()->controller.status() == AnimationStatus::Completed && identity(shown(top()))
              && !layered(top()) && !flag(first(), "backdrop") && !first()->frame->isVisible());

        // no back swipe from the left edge: Android has the system's gesture
        c("fade: no edge strip", !top()->scroller->m_edgeEnabled && !a->edgeGestureEnabled(top()));
        p = QPointF(5, y);
        press(p);
        drag(p, 300, 4);
        const bool swiped = a->userGestureInProgress() || top()->controller.value() != 1.0;
        advance(60);
        release(p);
        settle();
        c("fade: a drag from the left edge is no back swipe", !swiped && a->depth() == 2
              && pops() == 0, barInfo());

        // the system's back without a preview (a button, a key): a plain pop
        back->started();
        back->invoked();
        c("fade back without progress: a plain pop, no gesture", top()->popping && !top()->preview
              && !a->userGestureInProgress() && pops() == 1
              && top()->controller.status() == AnimationStatus::Reverse, barInfo());
        advance(60);
        const Shown leaving = shown(top());
        const Shown returning = shown(first());
        c("fade pop: the popped page fades out to the right, the page below comes back on the "
          "page color",
          leaving.x > 0 && leaving.opacity > 0 && leaving.opacity < 1 && returning.x < 0
              && returning.opacity > 0 && returning.opacity < 1 && flag(first(), "backdrop"),
          text(leaving) + " / " + text(returning));
        settle();
        c("fade pop: page removed, the first page plain", routes(a) == 1 && identity(shown(first()))
              && !flag(first(), "backdrop") && !layered(first()));

        // the gesture's preview
        openItem(4, true);
        advance(1);
        int popsBefore = pops();
        back->started(300, false);
        back->progressed(0.5, 300);
        Shown held = shown(top());
        c("fade back: progress 0.5: scale 0.95, radius 16, shifted by half of width / 20 - 8, "
          "drawn as one",
          a->userGestureInProgress() && std::abs(held.scale - 0.95) < 1e-12 && held.radius == 16
              && std::abs(held.x - (0.025 * width + 0.95 * 0.5 * (width / 20 - 8))) < 1e-9
              && held.opacity == 1 && layered(top()), text(held));
        c("fade back: the page below shows unchanged, without the page color behind it; pages "
          "ignore touches",
          first()->frame->isVisible() && identity(shown(first())) && !flag(first(), "backdrop")
              && top()->scroller->m_contentIgnored && first()->scroller->m_contentIgnored);
        back->progressed(0.5, 5300);
        c("fade back: the finger's way down moves the page by at most height / 20 - 8",
          std::abs(shown(top()).y - (held.y + 0.95 * (a->screenSize().height() / 20 - 8))) < 1e-9,
          text(shown(top())));
        // the transition is changed during the gesture: the gesture keeps its own
        a->setPageTransition(PageNavigator::SlideTransition);
        const bool kept = a->m_activeTransition == PageNavigator::FadeTransition
                && std::abs(shown(top()).scale - 0.95) < 1e-12;
        back->progressed(0.0, 300);
        c("fade back: progress back to 0: the page is in place, the gesture still runs",
          identity(shown(top())) && a->userGestureInProgress() && !first()->frame->isVisible());
        back->cancelled();
        c("fade back canceled at 0: over at once, nothing to animate", !a->userGestureInProgress()
              && !top()->controller.isAnimating() && !top()->preview && pops() == popsBefore
              && a->depth() == 2, barInfo());
        c("fade: a transition set during a gesture applies when the gesture ends",
          kept && a->m_activeTransition == PageNavigator::SlideTransition
              && top()->scroller->m_edgeEnabled);
        a->setPageTransition(PageNavigator::FadeTransition);
        c("fade: set again: no edge strip", a->m_activeTransition == PageNavigator::FadeTransition
              && !top()->scroller->m_edgeEnabled);

        // canceled midway: back in 450 ms times the progress, the finger's y dropped at once
        back->started(300, false);
        back->progressed(0.4, 800);
        const bool shifted = shown(top()).y > 0.5 * a->height() * 0.04 + 1;
        back->cancelled();
        held = shown(top());
        advance(179); // frames at 0..178 ms
        const bool running = top()->controller.isAnimating() && a->userGestureInProgress();
        advance(3);
        c("fade back canceled at 0.4: y shift dropped, back after 180 ms",
          shifted && std::abs(held.y - 0.5 * a->height() * 0.04) < 1e-9 && running
              && !top()->controller.isAnimating() && !a->userGestureInProgress()
              && identity(shown(top())) && pops() == popsBefore, text(held));

        // committed at the gesture's end: the page is gone at once
        back->started(300, false);
        back->progressed(1.0, 300);
        const bool dismissed = top()->controller.status() == AnimationStatus::Dismissed
                && routes(a) == 2;
        back->invoked();
        c("fade back committed at progress 1: the page is removed at once", dismissed
              && routes(a) == 1 && a->depth() == 1 && pops() == popsBefore + 1
              && !a->userGestureInProgress() && identity(shown(first())), barInfo());

        // committed: the whole 450 ms whatever the progress was, invisible from 400 ms on
        openItem(4, true);
        advance(1);
        back->started(300, false);
        back->progressed(0.1, 300);
        back->invoked();
        advance(400); // frames at 0..399 ms
        const bool visibleBefore = shown(top()).opacity > 0;
        advance(1);
        const bool goneAt400 = shown(top()).opacity == 0 && routes(a) == 2;
        advance(50);
        const bool stillThere = routes(a) == 2 && a->userGestureInProgress();
        advance(1);
        c("fade back committed at 0.1: invisible after 400 ms, removed after 450 ms",
          visibleBefore && goneAt400 && stillThere && routes(a) == 1
              && !a->userGestureInProgress());

        // The round corners as the window renders them: a page with a color of its own
        // shows the page below in its corners and its own color between them, and has
        // square corners again when the gesture is over.
        openItem(4, true);
        advance(1);
        top()->frame->setProperty("pageColor", QColor(Qt::red));
        back->started(300, false);
        back->progressed(1.0, 300);
        const Shown small = shown(top());
        const QColor behind = first()->frame->property("pageColor").value<QColor>();
        const auto rendered = [&](double x, double y) {
            const QImage image = w->grabWindow();
            const QPointF at = n->mapToScene(QPointF(x, y)) * w->effectiveDevicePixelRatio();
            return image.pixelColor(qBound(0, int(at.x()), image.width() - 1),
                                    qBound(0, int(at.y()), image.height() - 1));
        };
        const auto isRed = [](const QColor &color) {
            return color.red() > 200 && color.green() < 60 && color.blue() < 60;
        };
        // 3 lp into the corner lies outside the arc of 0.9 * 32 lp
        const QColor corner = rendered(small.x + 3, small.y + 3);
        const QColor edge = rendered(small.x + 3, small.y + 0.25 * a->height());
        back->cancelled();
        settle();
        const QColor square = rendered(3, 3);
        c("fade back: rendered: round corners that show the page below, square ones afterwards",
          std::abs(corner.red() - behind.red()) <= 8 && std::abs(corner.green() - behind.green()) <= 8
              && std::abs(corner.blue() - behind.blue()) <= 8 && isRed(edge) && isRed(square),
          QStringLiteral("corner %1, edge %2, afterwards %3, page below %4")
                  .arg(corner.name(), edge.name(), square.name(), behind.name()));
        goBack();
        settle();

        // the tab is switched during the gesture: canceled, the page returns
        openItem(4, true);
        advance(1);
        popsBefore = pops();
        back->started(300, false);
        back->progressed(0.5, 300);
        setTab(1);
        const bool returns = !top()->gesture && !top()->popping && top()->controller.isAnimating();
        back->invoked();
        settle();
        setTab(0);
        c("fade back: tab switched during the gesture: canceled, the commit pops nothing",
          returns && a->depth() == 2 && pops() == popsBefore && identity(shown(top()))
              && !a->userGestureInProgress(), barInfo());

        // the other transition takes over the pages as they are
        a->setPageTransition(PageNavigator::SlideTransition);
        goBack();
        advance(100);
        const Shown sliding = shown(top());
        c("slide after fade: the pop slides, nothing left of the fade",
          sliding.x > 0 && sliding.opacity == 1 && unscaled(sliding) && !layered(top())
              && !flag(first(), "backdrop") && alpha(top(), "barrierAlpha") > 0, text(sliding));
        settle();
        a->setPageTransition(PageNavigator::FadeTransition);
        c("fade logic: stack back at its first page", routes(a) == 1 && a->depth() == 1);

        line(QStringLiteral("# logic=%1").arg(ok ? "OK" : "FAIL"));
        return true;
    }

    using Check = std::function<void(const QString &, bool, const QString &)>;

    // ScrollEdgeTracker::limit: the distance the shell reports for content far under a bar
    static constexpr double ScrollEdgeLimit = 64;
    // Of the mean luma of a band, in steps of an 8 bit channel. The flicker was 0.5 to 1;
    // a line that moves on under the blur changes the mean by a few hundredths.
    static constexpr double FlickerLimit = 0.15;

    // a list's scroll position and where it rests at its top and at its end
    static double contentY(const QQuickItem *list) { return list->property("contentY").toDouble(); }
    static double restTop(const QQuickItem *list)
    {
        return list->property("originY").toDouble() - list->property("topMargin").toDouble();
    }
    static double restEnd(const QQuickItem *list)
    {
        return list->property("originY").toDouble() + list->property("contentHeight").toDouble()
                + list->property("bottomMargin").toDouble() - list->height();
    }
    static bool near(double a, double b) { return std::abs(a - b) < 0.5; }
    static QString where(const QQuickItem *list)
    {
        return QStringLiteral("(contentY %1, top %2, end %3, margins %4/%5)")
                .arg(num(contentY(list)), num(restTop(list)), num(restEnd(list)),
                     num(list->property("topMargin").toDouble()),
                     num(list->property("bottomMargin").toDouble()));
    }
    void openInsetPage(bool plain) { QMetaObject::invokeMethod(root(), "openInsetPage", Q_ARG(QVariant, plain)); }

    // A list that rests at its top (or at its end) stays there when the bars' insets, and
    // with them its margins, change. A plain ListView keeps its contentY when a margin
    // grows, so without the shell its first rows end up under the bars. The test backend
    // reports the insets as bars would.
    // the back key as Qt for Android delivers it: to the window. True if Qt would not
    // close the window for it (the release or the last press before it was accepted).
    bool backKey(int repeats = 0)
    {
        bool accepted = false;
        for (int i = 0; i < repeats + 2; ++i) {
            const bool release = i == repeats + 1;
            QKeyEvent ev(release ? QEvent::KeyRelease : QEvent::KeyPress, Qt::Key_Back,
                         Qt::NoModifier, QString(), i > 0 && !release);
            ev.ignore();
            QCoreApplication::sendEvent(w, &ev);
            accepted = ev.isAccepted() || (release && accepted);
        }
        return accepted;
    }

    // The system's back (systemback_p.h): what the platform reports there reaches the
    // navigator the user sees, and the back key pops after everything else in the window.
    // The numbers: the progress p of the system's gesture puts the pages where a back swipe
    // puts them for a finger that has travelled p widths (CupertinoPageTransition with
    // linearTransition: the top page at p, the page below at -(1 - p) / 3 of the width).
    void systemBackChecks(const Check &report)
    {
        const auto c = [&](const QString &name, bool ok, const QString &detail = {}) {
            report(name, ok, detail);
        };
        PageNavigator *a = navs[0];
        PageNavigator *b = navs[1];
        SystemBack *back = SystemBack::instance();
        const double width = a->width();
        const auto routes = [](PageNavigator *nav) { return int(nav->m_routes.size()); };
        const auto at = [&](double progress) {
            return std::abs(x(top()) - progress * width) < 1e-9
                    && std::abs(x(first()) - kParallax * (1.0 - progress) * width) < 1e-9
                    && std::abs(top()->controller.value() - (1.0 - progress)) < 1e-12;
        };
        const auto where = [&] {
            return QStringLiteral("top %1, below %2, value %3")
                    .arg(num(x(top())), num(x(first())), num(top()->controller.value()));
        };

        // a first page: nobody takes the back, the key stays unaccepted (Qt closes)
        c("system back: first page: no navigator takes it, the key is not accepted",
          back && !back->target() && !backKey() && a->depth() == 1);
        if (!back)
            return;

        // the gesture with its preview, canceled by the system
        openItem(4, true);
        int popsBefore = pops();
        back->started();
        const bool untouched = !a->userGestureInProgress() && top()->controller.value() == 1.0;
        back->progressed(0.25);
        c("system back: taken by the visible navigator with a pushed page, at the first progress",
          back->target() == a && untouched && a->userGestureInProgress() && top()->gesture);
        c("system back: progress 0.25: pages where the linear back swipe has them", at(0.25),
          where());
        back->progressed(0.6);
        c("system back: progress 0.6: pages follow", at(0.6), where());
        back->progressed(0.1);
        c("system back: progress back to 0.1: pages follow", at(0.1), where());
        back->cancelled();
        c("system back canceled: no pop reported", pops() == popsBefore && a->depth() == 2
              && !top()->popping, barInfo());
        settle();
        c("system back canceled: back in the pushed state", top()->controller.value() == 1.0
              && x(top()) == 0.0 && routes(a) == 2 && !a->userGestureInProgress(), where());

        // committed by the system below the position at which a finger's swipe would pop
        // (0.5): the system decides
        back->started();
        back->progressed(0.3);
        back->invoked();
        c("system back committed at 0.3: one pop reported at once, the page goes on from there",
          pops() == popsBefore + 1 && a->depth() == 1 && barDepth(0) == 0 && top()->popping
              && at(0.3),
          barInfo() + ' ' + where());
        advance(1);
        const bool movedOn = x(top()) > 0.3 * width;
        settle();
        c("system back committed: page removed, gesture over, nothing left to take a back",
          movedOn && routes(a) == 1 && !a->userGestureInProgress() && !back->target());

        // without a preview (a button, a key through the system; Android 13): a plain pop
        openItem(1, true);
        openItem(2, true);
        popsBefore = pops();
        back->started();
        back->invoked();
        const bool plainPop = a->depth() == 2 && top()->popping && !a->userGestureInProgress()
                && top()->controller.status() == AnimationStatus::Reverse;
        back->invoked();
        c("system back without progress: plain pops, two backs pop two pages",
          plainPop && a->depth() == 1 && pops() == popsBefore + 2, barInfo());
        settle();
        c("system back without progress: pages removed", routes(a) == 1);

        // while a push runs the gesture grabs the page like a finger, without a jump
        openItem(3, false);
        advance(100);
        const double xBefore = x(top());
        back->started();
        back->progressed(0.1);
        c("system back during a push: grabs the page, which moves by the progress",
          top()->grab.has_value() && !top()->controller.isAnimating()
              && std::abs(x(top()) - xBefore - 0.1 * width) < 1e-9, num(x(top()) - xBefore));
        back->invoked();
        settle();
        c("system back during a push: popped", routes(a) == 1 && !a->userGestureInProgress());

        // the back key through Qt: pops when it goes up; a key held down pops once and is
        // not passed on. A press without a release pops nothing: Android reports the back
        // of that key itself when its callbacks are enabled.
        openItem(1, true);
        openItem(2, true);
        QKeyEvent pressOnly(QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier);
        QCoreApplication::sendEvent(w, &pressOnly);
        c("back key: the press alone pops nothing", a->depth() == 3 && !top()->popping);
        const bool keyTaken = backKey();
        c("back key: accepted, pops one page", keyTaken && a->depth() == 2 && top()->popping);
        settle();
        const bool heldTaken = backKey(3);
        settle();
        c("back key held down: accepted, pops one page only", heldTaken && a->depth() == 1
              && routes(a) == 1);

        // after everything else: an item with the focus that takes the key keeps it
        openItem(1, true);
        auto *taker = new BackKeyTaker;
        taker->setParentItem(w->contentItem());
        taker->forceActiveFocus();
        const bool takerFirst = backKey() && taker->taken == 1 && a->depth() == 2;
        delete taker;
        c("back key: an item with the focus comes first", takerFirst);

        // only a navigator the user sees: a hidden tab's pages stay, a disabled one's too
        setTab(1);
        c("system back: hidden tab with a pushed page: not taken", !back->target() && !backKey()
              && a->depth() == 2 && b->depth() == 1);
        setTab(0);
        a->setEnabled(false);
        const bool disabledOut = !back->target();
        a->setEnabled(true);
        c("system back: disabled navigator: not taken; enabled and visible again: taken",
          disabledOut && back->target() == a);
        // the tab is switched during the gesture: the page returns, and the commit that
        // follows pops nothing, in neither tab
        back->started();
        back->progressed(0.5);
        setTab(1);
        const bool returned = !top()->gesture && !top()->popping;
        openItem(5, true); // in the tab that shows now
        const bool otherTab = back->target() == b;
        back->invoked();
        settle();
        c("system back: tab switched during the gesture: canceled, the commit pops nothing",
          returned && otherTab && a->depth() == 2 && b->depth() == 2
              && a->m_routes.back()->controller.value() == 1.0, barInfo());
        back->invoked();
        settle();
        c("system back: goes to the visible tab's navigator", a->depth() == 2 && b->depth() == 1);
        setTab(0);
        back->invoked();
        settle();
        c("system back: all pages popped", a->depth() == 1 && routes(a) == 1 && !back->target());
        baseline();
    }

    void insetChecks(const Check &c)
    {
        PageNavigator *a = navs[0];
        PageNavigator *b = navs[1];
        const auto topPage = [](PageNavigator *nav) { return nav->m_routes.back()->page; };

        // First show: the pages exist before the bars report anything. One in the tab that
        // is shown, one in a tab that was never shown and takes the first report as well.
        setTab(1);
        openInsetPage(true);
        QQuickItem *hidden = topPage(b);
        setTab(0);
        openInsetPage(true);
        QQuickItem *list = topPage(a);
        const bool before = near(contentY(list), 0) && near(contentY(hidden), 0);
        backend->reportInsets(0, 100, 80);
        c("insets: plain list stays at its top when the insets arrive after its layout",
          before && list->property("topMargin").toDouble() == 100 && near(contentY(list), -100),
          where(list));
        c("insets: also in a tab that was not shown yet", !hidden->isVisible()
              && hidden->property("topMargin").toDouble() == 100 && near(contentY(hidden), -100),
          where(hidden));
        setTab(1);
        c("insets: that tab shown: its list is at its top", near(contentY(hidden), restTop(hidden)),
          where(hidden));
        QMetaObject::invokeMethod(root(), "goBack");
        settle();
        setTab(0);

        // a page that is pushed with the bars in place: its margins come with its place in
        // the tab, after it was created
        openInsetPage(true);
        QQuickItem *second = topPage(a);
        c("insets: plain list pushed with the bars in place starts below them",
          second->property("topMargin").toDouble() == 100 && near(contentY(second), -100),
          where(second));
        // ... while the page below it is covered: rotation, or the accessory bar
        backend->reportInsets(0, 130, 80);
        c("insets: a covered page's list stays at its top too", !list->isVisible()
              && near(contentY(list), -130) && near(contentY(second), -130), where(list));
        goBack();
        settle();

        // a list that was scrolled keeps its place
        list->setProperty("contentY", 300);
        backend->reportInsets(0, 100, 140);
        const bool grown = near(contentY(list), 300);
        backend->reportInsets(0, 130, 80);
        c("insets: a scrolled list is left alone", grown && near(contentY(list), 300), where(list));

        // at its end: the accessory bar comes (the bottom inset grows) and goes
        list->setProperty("contentY", restEnd(list));
        backend->reportInsets(0, 130, 140);
        const bool atEnd = list->property("bottomMargin").toDouble() == 140
                && near(contentY(list), restEnd(list));
        const QString grownEnd = where(list);
        backend->reportInsets(0, 130, 80);
        c("insets: a list at its end stays there when the bottom bars grow and shrink",
          atEnd && near(contentY(list), restEnd(list)), grownEnd + ' ' + where(list));

        // the top inset shrinks (rotation to landscape)
        list->setProperty("contentY", restTop(list));
        backend->reportInsets(0, 60, 80);
        c("insets: at its top when the top inset shrinks", near(contentY(list), -60), where(list));

        // a finger on the list: the insets change during the drag, the list is the finger's
        platformTouches = true;
        QPointF p(200, 500);
        press(p);
        for (int i = 0; i < 10; ++i) {
            advance(8);
            p.ry() -= 8;
            move(p);
        }
        const bool dragging = list->property("dragging").toBool();
        const double dragged = contentY(list);
        backend->reportInsets(0, 100, 80);
        const bool untouched = contentY(list) == dragged;
        release(p);
        QMetaObject::invokeMethod(list, "cancelFlick");
        platformTouches = false;
        c("insets: a list under the finger is not moved", dragging && dragged > -60 + 1 && untouched,
          QStringLiteral("dragging %1 %2").arg(dragging).arg(where(list)));
        goBack();
        settle();

        // PlatformScroller pages keep their own rule: the place relative to the content's
        // start, so the top stays the top and a scrolled list moves with the margin
        openInsetPage(false);
        QQuickItem *bouncing = topPage(a);
        const bool startsAtTop = near(contentY(bouncing), -100);
        backend->reportInsets(0, 120, 80);
        const bool staysAtTop = near(contentY(bouncing), -120);
        bouncing->setProperty("contentY", 300);
        backend->reportInsets(0, 100, 80);
        c("insets: PlatformScroller page as before (top stays the top, a scrolled list keeps its place in the content)",
          startsAtTop && staysAtTop && near(contentY(bouncing), 320), where(bouncing));
        bouncing->setProperty("contentY", restEnd(bouncing));
        backend->reportInsets(0, 100, 140);
        c("insets: PlatformScroller page at its end stays there", near(contentY(bouncing), restEnd(bouncing)),
          where(bouncing));
        goBack();
        settle();
        backend->reportInsets(0, 0, 0);
        baseline();
    }

    // NavigationBar properties that a page sets for the first time after its push: the
    // attached object does not exist when the shell takes the page over.
    void lateBarChecks(const Check &c)
    {
        openInsetPage(true);
        const QString before = backend->titles.value(0);
        const int actionsBefore = backend->actions.value(0);
        QMetaObject::invokeMethod(root(), "setTopTitle", Q_ARG(QVariant, QStringLiteral("Late")));
        c("late bar: a title set for the first time after the push reaches the bar",
          before.isEmpty() && backend->titles.value(0) == "Late", backend->titles.value(0));
        QMetaObject::invokeMethod(root(), "setTopTitle", Q_ARG(QVariant, QStringLiteral("Later")));
        c("late bar: and its later changes", backend->titles.value(0) == "Later", backend->titles.value(0));
        QMetaObject::invokeMethod(root(), "addTopAction");
        c("late bar: an action added after the push reaches the bar",
          actionsBefore == 0 && backend->actions.value(0) == 1,
          QString::number(backend->actions.value(0)));
        // the first page of the other tab, which is not shown: its title replaces the tab's
        setTab(1);
        const QString tabTitle = backend->titles.value(1);
        QMetaObject::invokeMethod(root(), "setTopTitle", Q_ARG(QVariant, QStringLiteral("First")));
        const QString first = backend->titles.value(1);
        QMetaObject::invokeMethod(root(), "setTopTitle", Q_ARG(QVariant, QString()));
        setTab(0);
        c("late bar: a first page's late title replaces the tab's title, and gives way to it again",
          tabTitle == "Tab 2" && first == "First" && backend->titles.value(1) == "Tab 2", first);
        c("late bar: no push or pop reported for it", pushes() == 1 && pops() == 0, barInfo());
        goBack();
        settle();
        baseline();
    }

    // The effect the shell draws for a backend without a system effect over Qt content
    // (iOS 26): the test backend asks for it, and the item gets the accessibility settings
    // the backend reports, also when they change.
    void drawnEffectChecks(const Check &c)
    {
        backend->edgeEffect = ShellBackend::ScrollEdgeEffect::Drawn;
        TestShellBackend::updateScrollEdges(shell);
        const QQuickItem *blur = TestShellBackend::edgeBlur(shell);
        const auto flag = [&](const char *name) { return blur && blur->property(name).toBool(); };
        c("drawn effect: created for a backend that asks for it, settings off",
          blur && !flag("reduceTransparency") && !flag("increaseContrast"), {});
        backend->setAccessibility(true, false);
        const bool reduced = flag("reduceTransparency") && !flag("increaseContrast");
        backend->setAccessibility(false, true);
        const bool contrast = !flag("reduceTransparency") && flag("increaseContrast");
        backend->setAccessibility(false, false);
        c("drawn effect: follows Reduce Transparency and Increase Contrast while it runs",
          reduced && contrast && !flag("reduceTransparency") && !flag("increaseContrast"), {});
        drawnEffectScrollChecks(c, blur);
        backend->edgeEffect = ShellBackend::ScrollEdgeEffect::None;
        TestShellBackend::updateScrollEdges(shell);
        c("drawn effect: gone with a backend that has none", !TestShellBackend::edgeBlur(shell), {});
    }

    // Mean luma of a part of the window as it is rendered now, in steps of an 8 bit
    // channel: rows y0..y1 (lp) of the columns right of the rows' squares and texts, where
    // only the rows' dividing lines are. `sharpest`: how far the mean of one pixel row is
    // from that of its neighbour at most, which is large where a line is not blurred.
    double bandLuma(double y0, double y1, double *sharpest = nullptr)
    {
        const QImage image = w->grabWindow().convertToFormat(QImage::Format_Grayscale8);
        // the window's scale factor, not the image's width by the window's: a window that
        // fills a screen has a whole number of logical pixels, the screen need not (1080
        // pixels at 2.625 are 411 lp and a rest)
        const double scale = w->effectiveDevicePixelRatio();
        const int left = int(0.55 * image.width());
        const int right = int(0.97 * image.width());
        const int first = qBound(0, int(y0 * scale), image.height() - 1);
        const int last = qBound(first + 1, int(y1 * scale), image.height());
        double sum = 0;
        double before = 0;
        for (int row = first; row < last; ++row) {
            const uchar *pixels = image.constScanLine(row);
            long rowSum = 0;
            for (int column = left; column < right; ++column)
                rowSum += pixels[column];
            const double mean = double(rowSum) / (right - left);
            if (sharpest && row > first)
                *sharpest = qMax(*sharpest, std::abs(mean - before));
            before = mean;
            sum += mean;
        }
        return sum / (last - first);
    }

    // The drawn effect while a finger moves a list slowly under the bars, with both looks.
    // What drives the effect (the distances the shell gives it) must come in without going
    // back and then hold still, and the rendered bands must not change from one frame to
    // the next by more than a small part of one step of an 8 bit channel: on a screen with
    // three pixels per logical pixel the blur of a row's dividing line used to come and go
    // from frame to frame, a full step over the whole width, which showed as a flicker.
    void drawnEffectScrollChecks(const Check &c, const QQuickItem *blur)
    {
        if (!blur)
            return;
        const AppShell::ScrollEdgeEffect effectBefore = shell->scrollEdgeEffect();
        const double topBar = 100;
        const double bottomBar = 140;
        // inside the part of each band that is opaque with the soft look too
        const double height = shell->height();
        const double top0 = 8;
        const double top1 = 0.7 * topBar;
        const double bottom0 = height - 0.7 * bottomBar;
        const double bottom1 = height - 8;
        const auto distance = [&](const char *name) { return blur->property(name).toDouble(); };
        for (const bool hard : { false, true }) {
            const QString look = hard ? QStringLiteral("hard") : QStringLiteral("soft");
            shell->setScrollEdgeEffect(hard ? AppShell::HardEdgeEffect : AppShell::SoftEdgeEffect);
            openInsetPage(false);
            backend->reportInsets(0, topBar, bottomBar);
            const QQuickItem *list = n->m_routes.back()->page;
            const bool rests = near(contentY(list), restTop(list)) && distance("topDistance") == 0
                    && distance("bottomDistance") == ScrollEdgeLimit;

            platformTouches = true;
            QPointF p(200, 500);
            press(p);
            // the list goes under the top bars: the top distance only grows, through the
            // range in which the band fades in, and the bottom one stays
            bool grows = true;
            bool fades = false;
            bool bottomStays = true;
            double last = 0;
            for (int i = 0; i < 300; ++i) {
                advance(8);
                p.ry() -= 0.5;
                move(p);
                const double now = distance("topDistance");
                grows &= now >= last;
                fades |= now > 0 && now < 12;
                bottomStays &= distance("bottomDistance") == ScrollEdgeLimit;
                last = now;
            }
            c(QStringLiteral("drawn effect (%1): nothing at rest; the top distance only grows as a list goes under the bars").arg(look),
              rests && grows && fades && last == ScrollEdgeLimit && bottomStays,
              QStringLiteral("rests %1 grows %2 fades %3 top %4 %5").arg(rests).arg(grows).arg(fades)
                      .arg(num(last), where(list)));

            // back and forth under the finger, a third of a logical pixel per frame
            bool still = true;
            double topJump = 0;
            double bottomJump = 0;
            double blurred = 0;
            double topBefore = 0;
            double bottomBefore = 0;
            for (int i = 0; i < 120; ++i) {
                advance(8);
                p.ry() += (i / 30) % 2 ? 1.0 / 3 : -1.0 / 3;
                move(p);
                still &= distance("topDistance") == ScrollEdgeLimit
                        && distance("bottomDistance") == ScrollEdgeLimit;
                const double topNow = bandLuma(top0, top1, &blurred);
                const double bottomNow = bandLuma(bottom0, bottom1, &blurred);
                if (i > 0) {
                    topJump = qMax(topJump, std::abs(topNow - topBefore));
                    bottomJump = qMax(bottomJump, std::abs(bottomNow - bottomBefore));
                }
                topBefore = topNow;
                bottomBefore = bottomNow;
            }
            release(p);
            QMetaObject::invokeMethod(n->m_routes.back()->page, "cancelFlick");
            platformTouches = false;
            // the rows between the bars, for comparison
            double sharp = 0;
            bandLuma(topBar + 20, height - bottomBar - 30, &sharp);
            const double backdrop = qGray(w->color().rgb());
            c(QStringLiteral("drawn effect (%1): the distances hold still while the list moves under the bars").arg(look),
              still, {});
            // a dividing line that is not blurred makes its pixel row differ by tens of
            // steps; blurred it lightens the window's color by less than one
            c(QStringLiteral("drawn effect (%1): the bands show the blurred rows on the window's color").arg(look),
              sharp > 10 && blurred < 2 && topBefore > backdrop && topBefore < backdrop + 3
                  && bottomBefore > backdrop && bottomBefore < backdrop + 3,
              QStringLiteral("sharpest row step: %1 between the bars, %2 in the bands; luma: top %3, bottom %4, window %5")
                      .arg(num(sharp), num(blurred), num(topBefore), num(bottomBefore), num(backdrop)));
            c(QStringLiteral("drawn effect (%1): no flicker in the bands while the list moves slowly").arg(look),
              topJump < FlickerLimit && bottomJump < FlickerLimit,
              QStringLiteral("largest change between two frames: top %1, bottom %2 (limit %3)")
                      .arg(num(topJump), num(bottomJump), num(FlickerLimit)));
            goBack();
            settle();
            backend->reportInsets(0, 0, 0);
            baseline();
        }
        shell->setScrollEdgeEffect(effectBefore);
    }

    // The Qt Quick backend instead of the test's: its bars lie over the pages too and
    // report their heights after the pages exist; a switch of the backend at run time takes
    // the insets away and brings new ones.
    void backendSwitchChecks(const Check &c)
    {
        openInsetPage(true);
        QQuickItem *list = n->m_routes.back()->page;
        backend = nullptr;
        TestShellBackend::uninstall(shell);
        // the bars are laid out with the next frame
        QElapsedTimer waited;
        waited.start();
        while (shell->bottomInset() == 0 && waited.elapsed() < 2000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        const double top = shell->topInset();
        c("backend switch: plain list rests below the Qt Quick backend's bars",
          TestShellBackend::installed(shell) && top > 0 && shell->bottomInset() > 0
              && list->property("topMargin").toDouble() == top && near(contentY(list), -top),
          QStringLiteral("insets %1/%2 %3").arg(num(top), num(shell->bottomInset()), where(list)));
        backend = TestShellBackend::install(shell);
        c("backend switch: and at its top without bars again",
          list->property("topMargin").toDouble() == 0 && near(contentY(list), 0), where(list));
        goBack();
        settle();
        baseline();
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
        const bool rootTook = rootScroller()->m_touch.state != PlatformScroller::Touch::None;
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

        // the page refuses: it stays, and so does its bar entry
        openItem(4, true);
        auto *attached = qobject_cast<PageNavigatorAttached *>(
                qmlAttachedPropertiesObject<PageNavigator>(top()->page));
        int refused = 0;
        QObject::connect(attached, &PageNavigatorAttached::popRefused, [&refused] { ++refused; });
        attached->setCanPop(false);
        backend->backTap();
        ++backend->depths[0]; // the model counted the pop with the tap
        c("native back: a page that refuses stays", refused == 1 && a->depth() == 2
              && !top()->popping && pops() == 1, barInfo());
        attached->setCanPop(true);
        backend->backTap();
        settle();
        c("native back: it goes once it may", refused == 1 && routes(a) == 1);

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

        systemBackChecks(c);
        insetChecks(c);
        lateBarChecks(c);
        drawnEffectChecks(c);
        backendSwitchChecks(c);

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
