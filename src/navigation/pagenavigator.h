// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior,
// constants and formulas of Flutter 3.41.7's Navigator with CupertinoPageRoute (push/pop transition,
// parallax, barrier, edge shadow, back swipe) and with MaterialPageRoute on Android (the
// FadeForwards transition and the predictive back transition).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#pragma once

#include "flutterroute.h"
#include "pressrival_p.h"

#include <QColor>
#include <QEventPoint>
#include <QPointer>
#include <QQmlComponent>
#include <QQuickItem>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>
#include <optional>
#include <vector>

namespace NativeExtras {

class HeldPresses;
class PageNavigatorAttached;
class PlatformScroller;

// A page stack that moves like Flutter 3.41.7's Navigator: with CupertinoPageRoutes on iOS
// (docs/flutter-reference.md section 6; replaces StackView, whose transitions cannot follow a
// finger) or with MaterialPageRoutes on Android (section 17); `pageTransition` chooses.
// Each page sits in a RouteFrame (RouteFrame.qml: modal barrier, opaque page
// background, edge shadow); this class runs one AnimationController per route on the shared
// FrameClock and writes the positions every frame.
//
// SlideTransition (CupertinoPageRoute):
//
// - push: the new page comes in with fastEaseInToSlowEaseOut, the page below moves to -1/3
//   of the width with linearToEaseOut, 500 ms; pop runs the controller back with the flipped
//   curve and easeInToLinear. Curve directions stay latched like CurvedAnimation's.
// - barrier Color(0x18000000) (barrierColor) with Curves.ease over the page below, edge shadow
// 0x04000000
//   to transparent over 5 % of the width, outside the left edge of the moving page.
// - back swipe from the left edge strip (edgeWidth) of the top page, whatever the page
//   contains (below): while a user gesture runs every position is linear in the controller
//   value; on release the LSQ velocity (widths per second, fling from 1.0) or the position
//   (> 0.5) decides, then 350 ms of fastEaseInToSlowEaseOut on the value.
// - the routes below a pushed route follow its animation as their secondary animation,
//   with Flutter's announcements (didChangeNext/didPopNext) and train hopping when a push
//   meets a running pop.
// - pointers like ModalRoute: a route ignores them while it is popped (status reverse) and
//   while a back gesture holds them: while a finger (or the system's back) moves a page, and
//   while a page that was let go settles back in place. Deliberate deviation from Flutter,
//   where they stay out until the release animation ends, a pop's too: once a back swipe's
//   pop is decided, the page it uncovers takes a finger at once, as after a pop by the back
//   button. Its barrier absorbs them while the route is pushed or shown;
//   the edge strip works only on a route that is not the first and whose animation is done,
//   or (deliberate deviation, below) that is being pushed.
//   A press on a page that ignores it goes to what lies below, so the page a pop uncovers
//   takes it, and at once where its parts will be: the parallax moves only its picture
//   (transformHitTests: false), so a second tap on the same Back button goes back again. A page
//   that is pushed takes touches where it is drawn. Hovering and wheel events reach the top page
//   only, and none during a user gesture.
//   What is held down when the page changes is canceled (heldpresses_p.h), except during a user
//   gesture: the page stays under the finger that moves it.
// - a covered page (below a route whose animation completed) is offstage, as under Flutter's
//   Offstage: it keeps its layout and its place, and is not drawn, not in the tab chain, not
//   there for assistive technology and no target of the system's back. It stays visible, so a
//   Qt Quick Controls Page keeps its header in its layout and a list at its end stays there.
//   `visible` is no sign of a covered page; isCurrent is.
//
// Deliberate deviation from Flutter (like native iOS): the back
// swipe also starts while a route is still being pushed (Flutter's popGestureEnabled
// refuses it until the animation completed, widgets/routes.dart:1913). The strip then lies
// at the navigator's (screen's) left edge, where the page has not arrived yet. When the
// edge drag wins, the push stops and the controller jumps to the top page's visible curve
// value (fastEaseInToSlowEaseOut(v)), so the top page stays where it is and from then on
// moves linearly as in any back swipe. The page below, the shadow and the barrier showed
// their own curves (linearToEaseOut, ease) of v; each of them is mapped from the controller
// value piecewise linearly through (0, 0), (grab value, its visible value), (1, 1), so
// nothing jumps in the grab frame, all of them follow the finger and they meet Flutter's
// linear values at both ends. Release, decision and the 350 ms drop are Flutter's.
//
// The edge strip (Flutter: a translucent _CupertinoBackGestureDetector over the page) has two
// implementations, chosen by what lies under the finger:
// - the scroller a page declares (`property PlatformScroller scroller`): it takes every touch it
//   lies under anyway, so the strip's horizontal drag is a member of its gesture arena
//   (against the vertical scroll drag and a row tap), and the route's pointer rules go
//   through it too;
// - anything else, such as a bar above that scroller or over it: the navigator watches the
//   touches and mouse presses that go to its children (childMouseEventFilter, like Flickable).
//   One that starts in the strip stays with the control under it, so a tap there works; once
//   it has travelled more than the touch slop horizontally, the navigator takes the grab (the
//   control sees a cancel) and the drag is the back swipe from that point on
//   (DragStartBehavior.start). If the vertical travel passes the slop first, the strip gives
//   up, like the scroller's strip outside its page. The page needs nothing for this.
// Popped routes stay visible until their animation ends.
//
// A navigator inside a page of another one: the innermost one that can go back does, so the outer
// one's strip rests while the inner one shows a page above its first and has its strip there too,
// even if it covers only a part of the outer one's height. A page inside that refuses (canPop)
// keeps the outer page as well, wherever the inner navigator lies, and gets popRefused(). In
// Flutter the inner strip wins the arena likewise, but only a NavigatorPopHandler around the inner
// navigator makes its "no" count outside. Navigators that are hidden or disabled do not count.
//
// FadeTransition (MaterialPageRoute on Android: PredictiveBackPageTransitionsBuilder, which
// draws FadeForwardsPageTransitionsBuilder's transition unless a back gesture runs):
//
// - push: the new page comes in from a quarter of the width to the right with
//   easeInOutCubicEmphasized and fades in over the first three quarters of the 450 ms; the
//   page below moves a quarter to the left and fades out over the first quarter, on the
//   page color. pop: the same backwards, the popped page fading out over the first quarter.
//   A transition that is turned around runs backwards as it is (DualTransitionBuilder).
//   No barrier color and no shadow; the routes take pointers as above.
// - no back swipe from an edge strip: Android has the system's gesture, and Flutter's
//   MaterialPageRoute has no detector of its own there.
// - the system's back gesture (below) with a preview is Flutter's predictive back
//   transition: the top page shrinks to 0.9, moves by width / 20 - 8 towards the middle and
//   up or down with the finger, and gets round corners, all linear in the progress, over
//   the unchanged page below. Committed, it fades out, grows back and moves to the right in
//   400 ms; canceled, it returns in 450 ms times the progress. Not during a transition:
//   then there is no preview and the back is a plain pop.
//
// Focus: the navigator and every page are focus scopes. A new top page gets the focus when it
// begins to come in, and within it the item that had it last or asks for it (focus: true); the
// page below gets it back when a pop begins, in the same item, so its keyboard opens again. A
// back swipe takes it from the pages as it begins, and none gets it back when the swipe ends.
// A page that is covered cannot take it: what it asks for is noted for when it is back.
// Only where the navigator has the focus itself: a field beside it or a dialog keeps it. An app
// sets focus: true on the navigator, also on one inside a page; without that the navigator takes
// the focus only for a page that asks for it, and if nothing else around it has it.
//
// The system's own back (Android's back gesture, button and key; systemback_p.h) pops the
// top page with either transition. Where the system previews a back gesture and the
// transition is SlideTransition, its progress moves the top page like a finger in the edge
// strip that has travelled that fraction of the width. In both cases the system decides
// between pop and cancel, not the velocity rule above.
class PageNavigator : public QQuickItem, public PressRival
{
    Q_OBJECT
    Q_INTERFACES(NativeExtras::PressRival)
    QML_ELEMENT
    QML_ATTACHED(NativeExtras::PageNavigatorAttached)
    Q_PROPERTY(QQmlComponent *initialPage READ initialPage WRITE setInitialPage NOTIFY initialPageChanged)
    Q_PROPERTY(QVariantMap initialProperties MEMBER m_initialProperties NOTIFY initialPageChanged)
    // background of every page (Flutter's pages are opaque, the QML pages are not)
    Q_PROPERTY(QColor pageColor READ pageColor WRITE setPageColor NOTIFY pageColorChanged)
    // SlideTransition: what dims the page below while it is covered. The default is
    // CupertinoPageRoute's; a MaterialPageRoute on iOS moves the same way and has none
    // (transparent: nothing is drawn). Either way the page below takes no touches.
    Q_PROPERTY(QColor barrierColor READ barrierColor WRITE setBarrierColor
               NOTIFY barrierColorChanged FINAL)
    // width of the back swipe strip: max(20, left safe area) in Flutter
    Q_PROPERTY(qreal edgeWidth MEMBER m_edgeWidth NOTIFY edgeWidthChanged)
    // number of present routes (popping ones not counted) and the top one's page
    Q_PROPERTY(int depth READ depth NOTIFY depthChanged)
    Q_PROPERTY(QQuickItem *currentItem READ currentItem NOTIFY currentItemChanged)
    // Navigator.userGestureInProgress: a back swipe or its release animation runs
    Q_PROPERTY(bool userGestureInProgress READ userGestureInProgress NOTIFY userGestureInProgressChanged)
    // whether pages move or a user gesture holds one: from the start of a push, a pop or a back
    // swipe until all pages are at rest (the last value of transitionChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged FINAL)
    // how the pages move (see above); a change during a user gesture applies when it ends
    Q_PROPERTY(PageTransition pageTransition READ pageTransition WRITE setPageTransition
               NOTIFY pageTransitionChanged FINAL)

public:
    enum PageTransition {
        PlatformTransition, // FadeTransition on Android, SlideTransition everywhere else
        SlideTransition,    // pages slide in from the right; back swipe from the left edge
        FadeTransition,     // pages fade in over a short slide; the system's back shrinks them
    };
    Q_ENUM(PageTransition)

    explicit PageNavigator(QQuickItem *parent = nullptr);
    ~PageNavigator() override;

    QQmlComponent *initialPage() const { return m_initialPage; }
    void setInitialPage(QQmlComponent *page);
    QColor pageColor() const { return m_pageColor; }
    void setPageColor(const QColor &color);
    QColor barrierColor() const { return m_barrierColor; }
    void setBarrierColor(const QColor &color);
    int depth() const;
    QQuickItem *currentItem() const;
    // the pages of the present routes (popping ones not counted), first route first; what a
    // bar outside the navigator mirrors (NativeExtras.Shell)
    QList<QQuickItem *> pages() const;
    bool userGestureInProgress() const { return m_userGestures > 0; }
    bool running() const { return m_transition.running; }
    PageTransition pageTransition() const { return m_pageTransition; }
    void setPageTransition(PageTransition transition);

    // Navigator.push; immediate = like an initial route (didAdd, no animation)
    Q_INVOKABLE QQuickItem *push(QQmlComponent *page, const QVariantMap &properties = {}, bool immediate = false);
    // Navigator.pop of the top present route; false if it is the first one. immediate = no
    // animation (Navigator.removeRoute); pages still leaving above it go at once too
    Q_INVOKABLE bool pop(bool immediate = false);
    // Navigator.popUntil: pops every route above the one of `page`, which push() returned, all at
    // the same time; false, and nothing happens, if no present route has it
    Q_INVOKABLE bool popTo(QQuickItem *page, bool immediate = false);
    // a user's way back, what the system's back and a back button outside the pages
    // (NativeExtras.Shell) do: pop(), unless the page says no (canPop). False if nothing popped
    bool goBack();
    // drops every route above the first at once
    Q_INVOKABLE void popToRoot();
    // a new first page in place of all pages, without an animation, as after a sign-out. It is
    // made while the old pages are still there; if that fails they stay, and the result is null
    Q_INVOKABLE QQuickItem *replaceAll(QQmlComponent *page, const QVariantMap &properties = {});

    static PageNavigatorAttached *qmlAttachedProperties(QObject *object);

signals:
    void initialPageChanged();
    void pageColorChanged();
    void barrierColorChanged();
    void edgeWidthChanged();
    void depthChanged();
    void currentItemChanged();
    void userGestureInProgressChanged();
    void runningChanged();
    void pageTransitionChanged();
    // the back swipe decided to pop the route (navigator.pop in dragEnd); an app
    // with a native navigation bar pops that here. Not emitted for pop().
    void gesturePopped();
    // after each change, e.g. for a native navigation bar that follows the pages: x of
    // the top route's page (incl. a popping one) and of the present route's page below it,
    // as fractions of the width; the number of routes incl. popping ones; whether any
    // route animates or a user gesture runs
    void transitionChanged(qreal top, qreal below, int routes, bool running);

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    // the edge strip of pages without a scroller (see above)
    bool childMouseEventFilter(QQuickItem *item, QEvent *event) override;
    bool mayTakePressAt(QPointF scenePos) const override;
    bool edgeStripFree() const override;
    void touchEvent(QTouchEvent *event) override;
    void touchUngrabEvent() override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private:
    friend class RouteTest; // tests/auto/routetest.cpp; not part of the library
    friend class FlingStartTest; // tests/auto/flingstarttest.cpp
    friend class PopVetoTest; // tests/auto/popvetotest.cpp
    friend class BarSwipeTest; // tests/auto/barswipetest.cpp
    friend class SystemBack; // systemback_p.h
    using Status = flutter::AnimationStatus;

    struct Route {
        int id = 0;
        QQuickItem *frame = nullptr;
        QQuickItem *page = nullptr;
        QPointer<QQuickItem> leftPage; // the page of a removed route, until finish() deletes it
        bool offstage = false; // covered: laid out, not drawn (setOffstage())
        QPointer<PlatformScroller> scroller;
        QPointer<PageNavigatorAttached> attached; // the page's canPop
        flutter::AnimationController controller;
        double tickerStart = qQNaN();  // frame time of t = 0, NaN = the next frame
        int tickerSerial = 0;          // controller.simulationSerial() the ticker started for
        bool popping = false;          // popped, waiting for the animation (not present)
        bool removed = false;          // finalized
        // secondary animation: the route whose controller it follows (-1: dismissed), and
        // while train hopping the route it hops on to
        int secondary = -1;
        int hopNext = -1;
        bool hopMaximize = false;
        int lastAnnouncedNext = -2;        // -2: nothing announced yet
        int lastAnnouncedPoppedNext = -3;
        // CurvedAnimation directions of the primary and the secondary curves
        std::optional<Status> primaryLatch, secondaryLatch;
        // back swipe
        bool gesture = false;
        double gestureX = 0;
        bool stopGestureOnStatus = false;
        // a back swipe that grabbed the route during its push: the controller value and the
        // visible values at that moment (fractions of the page below, the shadow, and the
        // barrier's ease argument); kept until the swipe and its drop animation end
        struct Grab {
            double value, secondary, shadow, barrier;
        };
        std::optional<Grab> grab;
        // The system's back gesture on this route with FadeTransition: what Flutter's
        // predictive back transition knows of it, until the gesture and the animation
        // after it end.
        struct Preview {
            bool fromRightEdge = false;
            double yShift = 0;      // from the touch; 0 once the gesture is canceled
            bool committed = false; // the system committed the back: the page leaves
            double bounce = 0, dx = 0, dy = 0; // what the gesture showed last
        };
        std::optional<Preview> preview;
    };
    // what a route shows: primary/secondary position and shadow fractions, barrier argument
    struct Visible {
        double primary, secondary, shadow, barrier;
    };

    Route *find(int id) const;
    Route *topPresent() const;
    Route *presentBelow(const Route *r) const;
    bool isFirst(const Route *r) const;
    PageNavigatorAttached *refusing(const Route *r) const;
    template<typename Predicate>
    const PageNavigator *findInner(const Route *r, Predicate predicate) const;
    bool innerGoesFirst(const Route *r) const;
    bool linear() const { return m_userGestures > 0; }
    bool gestureHoldsPointers() const;
    double trainValue(int id) const;
    Status trainStatus(int id) const;

    Route *createRoute(QQmlComponent *page, const QVariantMap &properties);
    void popRoute(Route *r);
    void cancelHeldPresses();
    void popAbove(const Route *keep, bool immediate);
    void finalize(Route *r);
    void announce();
    void updateSecondary(Route *q, int next);
    void setSecondary(Route *q, int id);
    void checkHops();
    void onStatus(int id, Status status);
    void didStartUserGesture();
    void didStopUserGesture();
    void relatch();

    void onEdgeStart(int id, qreal x);
    void onEdgeUpdate(int id, qreal x);
    void onEdgeEnd(int id, const flutter::LsqVelocityTracker &tracker, qreal timestamp);
    void onEdgeCancel(int id);
    void dragEnd(Route *r, double velocity);
    void settleGesture(Route *r, bool forward);

    // the system's back, called by SystemBack for the navigator it chose
    bool canHandleSystemBack() const;
    void systemBackStarted(double touchY, bool fromRightEdge);
    void systemBackProgressed(double progress, double touchY);
    void systemBackCancelled();
    void systemBackInvoked();
    void updateSystemBack();
    void settlePreview(Route *r, bool commit);

    // the transition in use
    bool fade() const { return m_activeTransition == FadeTransition; }
    void applyPageTransition();
    double transitionDurationUs() const;
    bool popGestureEnabled(const Route *r) const;
    flutter::PagePlacement fadePlacement(const Route *r) const;
    QSizeF screenSize() const;

    // the navigator's own edge strip, beside a scroller the page declares
    bool edgeGestureEnabled(const Route *r) const;
    bool hasEdgeStrip(const Route *r) const;
    bool refuseSwipe(const Route *r) const;
    Route *edgeRouteAt(QPointF pos) const;
    bool edgePress(QPointF scene, double timestamp, int point, bool mouse);
    bool edgeMove(QPointF scene, double timestamp);
    void edgeRelease(double timestamp);
    void edgeCancel();
    bool ignoresPointers(const QQuickItem *item) const;
    QPointF edgeScenePosition(const QEventPoint &point) const;
    bool filterEdgeTouch(QTouchEvent *event);
    bool filterEdgeMouse(QMouseEvent *event);

    Visible visible(const Route *r) const;
    bool pushGrabbable(const Route *r) const;

    // one frame on the given time (ms); the FrameClock calls this, the test mode directly
    void frameTick(double frameTime);
    bool inFrame() const;
    void armTickers();
    // after every operation: drop finalized routes, write the positions, update the
    // properties and the clock subscription
    void finish();
    void layout();
    // a covered route's frame: laid out, not drawn, not in the tab chain (Flutter's Offstage)
    void setOffstage(Route *r, bool offstage);
    // cancels the pointers that items in `frame` hold, as hiding it would
    void dropGrabs(QQuickItem *frame);
    // whether `item` lies in a route's page that a navigator keeps offstage
    static bool isOffstage(const QQuickItem *item);
    void tellPages();
    void focusTopPage(bool byGesture);
    void releaseFocus();
    void pageTookFocus(QQuickItem *frame);

    QQmlComponent *m_initialPage = nullptr;
    QVariantMap m_initialProperties;
    QQmlComponent *m_frameComponent = nullptr;
    QColor m_pageColor = Qt::black;
    QColor m_barrierColor = QColor::fromRgba(flutter::kBarrierColor);
    qreal m_edgeWidth = flutter::kBackGestureWidth;
    std::vector<std::unique_ptr<Route>> m_routes;
    int m_nextId = 1;
    HeldPresses *m_heldPresses;
    QPointer<QQuickWindow> m_watchedWindow; // until a pointer that hovers has been seen in it
    bool m_pointerSeen = false;
    int m_userGestures = 0;
    bool m_focusReleased = false; // by a gesture, and no page has had it since
    bool m_movingFocus = false;
    int m_tellings = 0; // of tellPages(), as one may begin within another
    int m_lastDepth = 0;
    QQuickItem *m_lastCurrent = nullptr;
    bool m_lastGesture = false;
    bool m_completed = false;
    PageTransition m_pageTransition = PlatformTransition;
    PageTransition m_activeTransition = SlideTransition; // never PlatformTransition

    // the touch (or mouse press) the navigator's own edge strip follows
    struct EdgeTouch {
        enum State { None, Possible, Dragging, Refused } state = None;
        int route = -1;
        int point = -1;     // id of the touch point
        bool mouse = false;
        QPointF lastScene;  // window coordinates: the page moves under the finger
        double lastTimestamp = 0;
        double pendingX = 0, pendingY = 0; // travel before the slop decided
        flutter::LsqVelocityTracker tracker; // down and moves, not the up
    } m_edgeTouch;

    // The system's back gesture between its start and its end. It takes its route with the
    // first progress, not at the start: a back without a preview (a button, a key) starts
    // and ends without one, and is goBack().
    struct SystemBackGesture {
        bool started = false;
        int route = -1;        // the route it moves
        double startValue = 1; // that route's controller value when it was taken
        double startTouchY = 0; // the touch at the start, as the system reports it
        bool fromRightEdge = false;
    } m_systemBack;
    bool m_lastSystemBack = false; // canHandleSystemBack() as SystemBack knows it

    bool m_testMode = false;
    bool m_inTick = false;
    double m_frameTime = 0;
    // transitionChanged: the values last emitted (routes -1: nothing yet)
    struct Transition {
        double top = 0, below = 0;
        int routes = -1;
        bool running = false;
    };
    Transition m_transition;
};

// What a page tells its PageNavigator, attached to the page's root item (anywhere else it has
// no effect).
class PageNavigatorAttached : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    // Whether the user may go back from this page, as Flutter's PopScope.canPop: false while a
    // form has unsaved input or something is being saved, say. May change at any time.
    // - A back swipe does not move the page then. The page gets popRefused() once, as the finger
    //   has passed the touch slop, so that it can ask what to do; what lies under the finger is
    //   canceled, as by any back swipe. Deliberate deviation from Flutter, where nothing happens.
    // - The system's back (Android) and the back button of an AppShell's bar keep the page and
    //   send popRefused(). On a first page a system back then does not leave the app.
    // - In a navigator inside a page of another one, that page stays too.
    // - Code is not asked: PageNavigator's pop(), popTo() and popToRoot() work as always. A back
    //   button of the app's own has to look at canPop itself.
    // Deliberate deviation from Flutter: when canPop turns false while a finger or the system's
    // gesture already moves the page, the page returns at the end, with popRefused() if it
    // would have gone. In Flutter only the gesture's start counts, so a page could go that
    // began to save under the finger.
    Q_PROPERTY(bool canPop READ canPop WRITE setCanPop NOTIFY canPopChanged FINAL)
    // Whether this is the page of currentItem, as Flutter's ModalRoute.isCurrent: from the start
    // of its push, and again from the start of the pop that uncovers it. A back swipe changes it
    // when the page really goes, not before. In a navigator inside a page it is about that
    // navigator only, also while the page around it is covered.
    Q_PROPERTY(bool isCurrent READ isCurrent NOTIFY isCurrentChanged FINAL)
    // Whether the page has come in once; it stays so while the page is covered. What should wait
    // for the first transition, loading a list say, binds to isCurrent && arrived.
    // Both are still false in the page's Component.onCompleted and turn true with a signal, also
    // for a first page; without a transition arrived does so right before isCurrent.
    Q_PROPERTY(bool arrived READ arrived NOTIFY arrivedChanged FINAL)

public:
    explicit PageNavigatorAttached(QObject *parent = nullptr) : QObject(parent) { }

    bool canPop() const { return m_canPop; }
    void setCanPop(bool can);
    bool isCurrent() const { return m_isCurrent; }
    bool arrived() const { return m_arrived; }

signals:
    void canPopChanged();
    void isCurrentChanged();
    void arrivedChanged();
    void popRefused(); // the user wanted to go back

private:
    friend class PageNavigator;
    void setIsCurrent(bool current);
    void setArrived();

    bool m_canPop = true;
    bool m_isCurrent = false;
    bool m_arrived = false;
};

} // namespace NativeExtras
