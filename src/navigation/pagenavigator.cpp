// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior,
// constants and formulas of Flutter 3.41.7's Navigator with CupertinoPageRoute (push/pop transition,
// parallax, barrier, edge shadow, back swipe).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#include "pagenavigator.h"

#include "bouncingscroller.h"
#include "frameclock.h"
#include "framelog.h"
#include "systemback_p.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QTouchEvent>

#include <algorithm>

namespace NativeExtras {

using namespace flutter;

PageNavigator::PageNavigator(QQuickItem *parent) : QQuickItem(parent)
{
    // the edge strip of pages without a scroller: see childMouseEventFilter()
    setFiltersChildMouseEvents(true);
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    if (SystemBack *back = SystemBack::instance())
        back->add(this);
}

PageNavigator::~PageNavigator()
{
    if (SystemBack *back = SystemBack::instance())
        back->remove(this);
    FrameClock::instance()->unsubscribe(this);
}

void PageNavigator::setInitialPage(QQmlComponent *page)
{
    if (page == m_initialPage)
        return;
    m_initialPage = page;
    emit initialPageChanged();
    if (m_completed && m_routes.empty())
        componentComplete();
}

// every route's frame shows it, also the ones that exist (the system switching between its
// light and dark appearance while the app runs)
void PageNavigator::setPageColor(const QColor &color)
{
    if (color == m_pageColor)
        return;
    m_pageColor = color;
    for (const auto &r : m_routes) {
        if (r->frame)
            r->frame->setProperty("pageColor", m_pageColor);
    }
    emit pageColorChanged();
}

void PageNavigator::componentComplete()
{
    if (!m_completed)
        QQuickItem::componentComplete();
    m_completed = true;
    if (!m_initialPage || !m_routes.empty())
        return;
    if (Route *r = createRoute(m_initialPage, m_initialProperties)) {
        r->controller.setValue(1.0); // didAdd: an initial route does not animate
        announce();
    }
    finish();
}

// ---------------------------------------------------------------- queries

PageNavigator::Route *PageNavigator::find(int id) const
{
    for (const auto &r : m_routes)
        if (r->id == id && !r->removed)
            return r.get();
    return nullptr;
}

PageNavigator::Route *PageNavigator::topPresent() const
{
    for (auto it = m_routes.rbegin(); it != m_routes.rend(); ++it)
        if (!(*it)->removed && !(*it)->popping)
            return it->get();
    return nullptr;
}

PageNavigator::Route *PageNavigator::presentBelow(const Route *r) const
{
    bool below = false;
    for (auto it = m_routes.rbegin(); it != m_routes.rend(); ++it) {
        if (it->get() == r)
            below = true;
        else if (below && !(*it)->removed && !(*it)->popping)
            return it->get();
    }
    return nullptr;
}

// Route.isFirst: the first present route
bool PageNavigator::isFirst(const Route *r) const
{
    for (const auto &q : m_routes)
        if (!q->removed && !q->popping)
            return q.get() == r;
    return false;
}

int PageNavigator::depth() const
{
    int n = 0;
    for (const auto &r : m_routes)
        n += !r->removed && !r->popping;
    return n;
}

QQuickItem *PageNavigator::currentItem() const
{
    const Route *r = topPresent();
    return r ? r->page : nullptr;
}

QList<QQuickItem *> PageNavigator::pages() const
{
    QList<QQuickItem *> pages;
    for (const auto &r : m_routes) {
        if (!r->removed && !r->popping)
            pages.append(r->page);
    }
    return pages;
}

// value and status of a secondary animation's train; -1 is kAlwaysDismissedAnimation (also a
// finalized route: it ended dismissed)
double PageNavigator::trainValue(int id) const
{
    const Route *r = find(id);
    return r ? r->controller.value() : 0.0;
}

PageNavigator::Status PageNavigator::trainStatus(int id) const
{
    const Route *r = find(id);
    return r ? r->controller.status() : Status::Dismissed;
}

// ---------------------------------------------------------------- routes

PageNavigator::Route *PageNavigator::createRoute(QQmlComponent *component, const QVariantMap &properties)
{
    QQmlEngine *engine = qmlEngine(this);
    if (!engine || !component)
        return nullptr;
    if (!m_frameComponent)
        m_frameComponent = new QQmlComponent(engine, "NativeExtras.Navigation", "RouteFrame", QQmlComponent::PreferSynchronous, this);
    auto *frame = qobject_cast<QQuickItem *>(m_frameComponent->create(qmlContext(this)));
    if (!frame) {
        qWarning("PageNavigator: RouteFrame: %s", qPrintable(m_frameComponent->errorString()));
        return nullptr;
    }
    QQmlEngine::setObjectOwnership(frame, QQmlEngine::CppOwnership);
    frame->setParent(this);
    frame->setParentItem(this);
    frame->setProperty("pageColor", m_pageColor);

    QQmlContext *context = component->creationContext() ? component->creationContext() : qmlContext(this);
    // created at its final size, so e.g. a ListView lays out its header right from the start
    QVariantMap initial = properties;
    initial.insert("width", width());
    initial.insert("height", height());
    auto *page = qobject_cast<QQuickItem *>(component->createWithInitialProperties(initial, context));
    if (!page) {
        qWarning("PageNavigator: page: %s", qPrintable(component->errorString()));
        delete frame;
        return nullptr;
    }
    QQmlEngine::setObjectOwnership(page, QQmlEngine::CppOwnership);
    page->setParent(frame); // goes with the frame
    auto *slot = frame->property("slot").value<QQuickItem *>();
    page->setParentItem(slot);
    QQmlProperty(page, "anchors.fill").write(QVariant::fromValue(slot));

    auto route = std::make_unique<Route>();
    Route *r = route.get();
    r->id = m_nextId++;
    r->frame = frame;
    r->page = page;
    r->scroller = qobject_cast<BouncingScroller *>(page->property("scroller").value<QObject *>());
    const int id = r->id;
    r->controller.onStatusChanged = [this, id](Status status) { onStatus(id, status); };
    if (BouncingScroller *s = r->scroller) {
        connect(s, &BouncingScroller::edgeDragStarted, this, [this, id](qreal x, qreal, qreal) { onEdgeStart(id, x); });
        connect(s, &BouncingScroller::edgeDragUpdated, this, [this, id](qreal x, qreal, qreal) { onEdgeUpdate(id, x); });
        connect(s, &BouncingScroller::edgeDragEnded, this, [this, id, s](qreal, qreal, qreal t) {
            LsqVelocityTracker tracker;
            for (const QVariant &v : s->edgeSamples()) {
                const QVariantMap sample = v.toMap();
                tracker.addPosition(sample.value("t").toDouble(), sample.value("x").toDouble(),
                                    sample.value("y").toDouble());
            }
            onEdgeEnd(id, tracker, t);
        });
        connect(s, &BouncingScroller::edgeDragCanceled, this, [this, id] { onEdgeCancel(id); });
    }
    m_routes.push_back(std::move(route));
    return r;
}

QQuickItem *PageNavigator::push(QQmlComponent *page, const QVariantMap &properties, bool immediate)
{
    FrameLog::navCall(this);
    Route *r = createRoute(page, properties);
    if (!r)
        return nullptr;
    if (immediate)
        r->controller.setValue(1.0); // TransitionRoute.didAdd
    else
        r->controller.forward();     // TransitionRoute.didPush
    announce();
    armTickers();
    finish();
    return r->page;
}

bool PageNavigator::pop()
{
    Route *r = topPresent();
    if (!r || isFirst(r))
        return false;
    FrameLog::navCall(this);
    popRoute(r);
    armTickers();
    finish();
    return true;
}

// _RouteEntry.handlePop with TransitionRoute.didPop, then didPopNext on the route below
void PageNavigator::popRoute(Route *r)
{
    r->popping = true;
    r->controller.reverse(); // 500 ms times the remaining fraction
    if (Route *p = presentBelow(r)) {
        updateSecondary(p, r->id);
        p->lastAnnouncedPoppedNext = r->id;
    }
    announce();
    // finishedWhenPopped: already dismissed (e.g. swiped all the way), no status change follows
    if (!r->removed && r->controller.status() == Status::Dismissed && !r->controller.isAnimating())
        finalize(r);
}

void PageNavigator::popToRoot()
{
    const Route *first = nullptr;
    for (const auto &r : m_routes) {
        if (r->removed)
            continue;
        if (!first && !r->popping)
            first = r.get();
        else
            finalize(r.get());
    }
    finish();
}

// TransitionRoute._handleStatusChanged (dismissed and no longer active) -> finalizeRoute
void PageNavigator::finalize(Route *r)
{
    if (r->removed)
        return;
    r->removed = true;
    for (const auto &q : m_routes) {
        if (q->removed)
            continue;
        if (q->hopNext == r->id)
            q->hopNext = -1;
        if (q->secondary == r->id) {
            if (q->hopNext >= 0)
                q->secondary = -1; // the hop's current train stays at its end, dismissed
            else
                setSecondary(q.get(), -1); // the route's completed future resets it
        }
    }
    // the back gesture detector goes away during a drag: didStopUserGesture
    if (r->gesture || r->stopGestureOnStatus) {
        r->gesture = r->stopGestureOnStatus = false;
        didStopUserGesture();
    }
    r->grab.reset();
    if (r->scroller)
        disconnect(r->scroller, nullptr, this, nullptr);
    r->frame->setVisible(false);
    r->frame->deleteLater(); // with the page
    r->frame = nullptr;
    r->page = nullptr;
    announce();
}

// _flushRouteAnnouncement: each route hears about the next route above it that can take
// part in a transition (popping ones cannot), unless it just heard of a pop (didPopNext)
void PageNavigator::announce()
{
    for (int i = int(m_routes.size()) - 1; i >= 0; --i) {
        Route *r = m_routes[size_t(i)].get();
        if (r->removed)
            continue;
        int next = -1;
        for (size_t j = size_t(i) + 1; j < m_routes.size(); ++j) {
            if (!m_routes[j]->removed && !m_routes[j]->popping) {
                next = m_routes[j]->id;
                break;
            }
        }
        if (next == r->lastAnnouncedNext)
            continue;
        if (!(next < 0 && r->lastAnnouncedPoppedNext == r->lastAnnouncedNext))
            updateSecondary(r, next); // didChangeNext
        r->lastAnnouncedNext = next;
    }
}

// TransitionRoute._updateSecondaryAnimation
void PageNavigator::updateSecondary(Route *q, int next)
{
    const Route *n = find(next);
    if (!n) {
        setSecondary(q, -1);
        return;
    }
    const double current = trainValue(q->secondary); // the current train, also while hopping
    if (current == n->controller.value() || !n->controller.isAnimating()) {
        setSecondary(q, next);
    } else {
        // TrainHoppingAnimation: follow the current train until the next one meets it
        q->hopNext = next;
        q->hopMaximize = current > n->controller.value();
    }
}

// ProxyAnimation.parent = ...: a different status reaches the CurvedAnimation
void PageNavigator::setSecondary(Route *q, int id)
{
    const Status before = trainStatus(q->secondary);
    q->secondary = id;
    q->hopNext = -1;
    const Status after = trainStatus(id);
    if (after != before && !linear())
        q->secondaryLatch = latchCurveDirection(q->secondaryLatch, after);
}

// TrainHoppingAnimation._valueChangeHandler, checked once after the values changed
void PageNavigator::checkHops()
{
    for (const auto &q : m_routes) {
        if (q->removed || q->hopNext < 0)
            continue;
        const Route *n = find(q->hopNext);
        if (!n) {
            q->hopNext = -1;
            continue;
        }
        const double current = trainValue(q->secondary);
        const double next = n->controller.value();
        if (q->hopMaximize ? next >= current : next <= current)
            setSecondary(q.get(), n->id);
    }
}

// status listeners of a route's controller, in Flutter's order: the route itself, the
// curves on it, train hopping, and the back gesture's one-shot listener
void PageNavigator::onStatus(int id, Status status)
{
    Route *r = find(id);
    if (!r)
        return;
    if (!linear())
        r->primaryLatch = latchCurveDirection(r->primaryLatch, status);
    for (const auto &q : m_routes) {
        if (q->removed)
            continue;
        if (q->secondary == id && !linear())
            q->secondaryLatch = latchCurveDirection(q->secondaryLatch, status);
        if (q->hopNext == id && !isAnimating(status))
            setSecondary(q.get(), id); // jumpOnAnimationEnd
    }
    if (r->stopGestureOnStatus) {
        r->stopGestureOnStatus = false;
        r->grab.reset(); // at either end the mapping is the identity
        didStopUserGesture();
    }
    if (status == Status::Dismissed && r->popping)
        finalize(r);
}

void PageNavigator::didStartUserGesture()
{
    if (++m_userGestures == 1)
        relatch();
}

void PageNavigator::didStopUserGesture()
{
    if (m_userGestures > 0 && --m_userGestures == 0)
        relatch();
}

// linearTransition flipped: CupertinoPageTransition drops or builds its CurvedAnimations;
// a new one takes the direction of a running parent
void PageNavigator::relatch()
{
    for (const auto &r : m_routes) {
        r->primaryLatch = linear() ? std::nullopt : latchCurveDirection(std::nullopt, r->controller.status());
        r->secondaryLatch = linear() ? std::nullopt : latchCurveDirection(std::nullopt, trainStatus(r->secondary));
    }
}

// ---------------------------------------------------------------- back gesture

// _handleDragStart -> _CupertinoBackGestureController: navigator.didStartUserGesture()
void PageNavigator::onEdgeStart(int id, qreal x)
{
    Route *r = find(id);
    if (!r || r->gesture)
        return;
    if (r->controller.isAnimating()) {
        // grabbed during the push (deliberate deviation, see the header): stop it at the top
        // page's visible position and remember what the others show (before the user
        // gesture drops the curves)
        const Visible top = visible(r);
        const Route *below = presentBelow(r);
        const double secondary = below ? visible(below).secondary : 0.0;
        r->controller.setValue(top.primary);
        r->grab = Route::Grab { r->controller.value(), secondary, top.shadow, top.barrier };
    }
    r->gesture = true;
    r->gestureX = x;
    didStartUserGesture();
    finish();
}

// dragUpdate: controller.value -= primaryDelta / width (clamped by the controller)
void PageNavigator::onEdgeUpdate(int id, qreal x)
{
    Route *r = find(id);
    if (!r || !r->gesture || width() <= 0 || id == m_systemBack.route)
        return;
    const double delta = (x - r->gestureX) / width();
    r->gestureX = x;
    FrameLog::note(FrameLog::BackSwipe);
    r->controller.setValue(r->controller.value() - delta);
    checkHops();
    finish();
}

// _handleDragEnd: the recognizer's LSQ velocity in widths per second
void PageNavigator::onEdgeEnd(int id, const LsqVelocityTracker &tracker, qreal timestamp)
{
    Route *r = find(id);
    if (!r || !r->gesture || id == m_systemBack.route)
        return;
    const double velocity = width() > 0 ? horizontalFlingVelocity(tracker.estimate(timestamp)) / width() : 0.0;
    dragEnd(r, velocity);
    finish();
}

// _handleDragCancel: dragEnd(0.0), the position decides
void PageNavigator::onEdgeCancel(int id)
{
    if (Route *r = find(id); r && r->gesture && id != m_systemBack.route) {
        dragEnd(r, 0.0);
        finish();
    }
}

// _CupertinoBackGestureController.dragEnd (route.dart:851-912)
void PageNavigator::dragEnd(Route *r, double velocity)
{
    settleGesture(r, backGestureAnimateForward(r == topPresent(), !r->popping, velocity,
                                               r->controller.value()));
}

// the rest of dragEnd, after the decision: back in place (forward) or pop
void PageNavigator::settleGesture(Route *r, bool forward)
{
    r->gesture = false;
    const bool isCurrent = r == topPresent();
    if (forward) {
        r->controller.animateTo(1.0, kDroppedSwipeDurationUs, Curve::FastEaseInToSlowEaseOut);
    } else {
        if (isCurrent) {
            popRoute(r); // navigator.pop()
            emit gesturePopped();
        }
        // the pop may have finished inline if already at the target
        if (!r->removed && r->controller.isAnimating())
            r->controller.animateBack(0.0, kDroppedSwipeDurationUs, Curve::FastEaseInToSlowEaseOut);
    }
    // userGestureInProgress stays on until the animation's next status change
    if (!r->removed && r->controller.isAnimating()) {
        r->stopGestureOnStatus = true;
    } else {
        r->grab.reset();
        didStopUserGesture();
    }
    armTickers();
}

// ---------------------------------------------------------------- the system's back

// Whether a system back has a page to pop here. Visibility is SystemBack's part.
bool PageNavigator::canHandleSystemBack() const
{
    const Route *r = topPresent();
    return m_completed && r && !isFirst(r);
}

void PageNavigator::updateSystemBack()
{
    const bool can = canHandleSystemBack();
    if (can == m_lastSystemBack)
        return;
    m_lastSystemBack = can;
    if (SystemBack *back = SystemBack::instance())
        back->update();
}

void PageNavigator::systemBackStarted()
{
    systemBackCancelled(); // one that never ended
    m_systemBack.started = true;
}

// The top page follows the progress like a finger that went down in the edge strip and
// has travelled `progress` widths: the same linear positions, also for a page that is
// still being pushed (onEdgeStart).
void PageNavigator::systemBackProgressed(double progress)
{
    if (!m_systemBack.started)
        return;
    Route *r = find(m_systemBack.route);
    if (!r) {
        if (m_systemBack.route >= 0)
            return; // its page was removed under it
        // as for a finger: not a page a finger holds, and not during a transition the
        // swipe cannot take over. Such a back has no preview; it still pops when invoked.
        r = topPresent();
        if (!r || r->gesture || !edgeGestureEnabled(r))
            return;
        onEdgeStart(r->id, 0);
        m_systemBack.route = r->id;
        m_systemBack.startValue = r->controller.value();
    }
    FrameLog::note(FrameLog::BackSwipe);
    r->controller.setValue(m_systemBack.startValue - std::clamp(progress, 0.0, 1.0));
    checkHops();
    finish();
}

// the system decided against the back: the page returns, wherever it is
void PageNavigator::systemBackCancelled()
{
    const int id = m_systemBack.route;
    m_systemBack = SystemBackGesture();
    if (Route *r = find(id); r && r->gesture) {
        settleGesture(r, true);
        finish();
    }
}

// The system decided for the back: the page the gesture moved goes on from where it is,
// as after a back swipe. Without a gesture (a button, a key) it is a plain pop().
void PageNavigator::systemBackInvoked()
{
    const int id = m_systemBack.route;
    m_systemBack = SystemBackGesture();
    if (Route *r = find(id); r && r->gesture) {
        settleGesture(r, false);
        finish();
        return;
    }
    if (id >= 0)
        return; // the page the gesture moved is gone already
    // a finger holds a page: its release decides, as for a back button inside a page
    for (const auto &r : m_routes) {
        if (r->gesture)
            return;
    }
    pop();
}

// ---------------------------------------------------------------- the navigator's edge strip

// popGestureEnabled, plus a running push (deliberate deviation, see the header)
bool PageNavigator::edgeGestureEnabled(const Route *r) const
{
    return !isFirst(r) && (r->controller.status() == Status::Completed || pushGrabbable(r));
}

// The route whose strip a touch at `pos` (in this item) reaches and that has no scroller
// for it. From the top: a popped route lets the touch through (it ignores pointers); any
// other route either has the strip or its barrier keeps the touch from the routes below.
PageNavigator::Route *PageNavigator::edgeRouteAt(QPointF pos) const
{
    if (pos.x() >= m_edgeWidth || pos.y() < 0 || pos.y() >= height())
        return nullptr;
    for (auto it = m_routes.rbegin(); it != m_routes.rend(); ++it) {
        Route *r = it->get();
        if (r->removed)
            continue;
        if (edgeGestureEnabled(r))
            return r->scroller ? nullptr : r; // a scroller has the strip in its arena
        if (r->controller.status() != Status::Reverse)
            return nullptr;
    }
    return nullptr;
}

// A touch down. True if the back swipe starts with it: while a user gesture runs the routes
// ignore pointers, so the strip is alone in the arena and wins at once (as the scroller's).
// Else the touch stays with the item under it until the slop decides.
bool PageNavigator::edgePress(QPointF scene, double timestamp, int point, bool mouse)
{
    if (m_edgeTouch.state == EdgeTouch::Dragging)
        return false; // one finger at a time
    m_edgeTouch = EdgeTouch();
    Route *r = edgeRouteAt(mapFromScene(scene));
    if (!r)
        return false;
    m_edgeTouch.state = EdgeTouch::Possible;
    m_edgeTouch.route = r->id;
    m_edgeTouch.point = point;
    m_edgeTouch.mouse = mouse;
    m_edgeTouch.lastScene = scene;
    m_edgeTouch.lastTimestamp = timestamp;
    m_edgeTouch.tracker.addPosition(timestamp, scene.x(), scene.y());
    if (!linear())
        return false;
    m_edgeTouch.state = EdgeTouch::Dragging;
    onEdgeStart(r->id, scene.x());
    return true;
}

// A move of the followed touch. True when the edge drag wins with it (the caller takes the
// grab); later moves update the back swipe.
bool PageNavigator::edgeMove(QPointF scene, double timestamp)
{
    if (m_edgeTouch.state == EdgeTouch::None)
        return false;
    const QPointF delta = scene - m_edgeTouch.lastScene;
    m_edgeTouch.lastScene = scene;
    m_edgeTouch.lastTimestamp = timestamp;
    m_edgeTouch.tracker.addPosition(timestamp, scene.x(), scene.y());
    if (m_edgeTouch.state == EdgeTouch::Dragging) {
        onEdgeUpdate(m_edgeTouch.route, scene.x());
        return false;
    }
    m_edgeTouch.pendingX += delta.x();
    m_edgeTouch.pendingY += delta.y();
    // DragStartBehavior.start: the travel so far is dropped
    if (std::abs(m_edgeTouch.pendingX) > kTouchSlop) {
        const Route *r = find(m_edgeTouch.route);
        // the route may have changed since the touch down (popped by a button, a pop ended)
        if (!r || r->gesture || !edgeGestureEnabled(r)) {
            m_edgeTouch.state = EdgeTouch::None;
            return false;
        }
        m_edgeTouch.state = EdgeTouch::Dragging;
        onEdgeStart(m_edgeTouch.route, scene.x());
        return true;
    }
    // what lies under the finger scrolls or drags vertically: the strip gives up
    if (std::abs(m_edgeTouch.pendingY) > kTouchSlop)
        m_edgeTouch.state = EdgeTouch::None;
    return false;
}

// the finger went up (the up position is not a sample, monodrag.dart:654-667)
void PageNavigator::edgeRelease(double timestamp)
{
    const EdgeTouch touch = m_edgeTouch;
    m_edgeTouch.state = EdgeTouch::None;
    if (touch.state != EdgeTouch::Dragging)
        return;
    setKeepTouchGrab(false);
    setKeepMouseGrab(false);
    onEdgeEnd(touch.route, touch.tracker, timestamp);
}

// the touch was canceled or the grab taken away
void PageNavigator::edgeCancel()
{
    const EdgeTouch touch = m_edgeTouch;
    m_edgeTouch.state = EdgeTouch::None;
    if (touch.state != EdgeTouch::Dragging)
        return;
    setKeepTouchGrab(false);
    setKeepMouseGrab(false);
    onEdgeCancel(touch.route);
}

// Called for the pointer events of every item inside the navigator, before the item gets
// them. The events pass on unchanged (false) until the edge drag wins; then the navigator
// takes the exclusive grab, which cancels the touch for the item that had it, and gets the
// rest of the touch in touchEvent() or the mouse handlers.
bool PageNavigator::childMouseEventFilter(QQuickItem *, QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
        return filterEdgeTouch(static_cast<QTouchEvent *>(event));
    case QEvent::TouchCancel:
        edgeCancel();
        return false;
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
        return filterEdgeMouse(static_cast<QMouseEvent *>(event));
    default:
        return false;
    }
}

// from the global position, like BouncingScroller: the same as scenePosition() when Qt
// delivers, and also right for events a test sends to the window itself
QPointF PageNavigator::edgeScenePosition(const QEventPoint &point) const
{
    return mapToScene(mapFromGlobal(point.globalPosition()));
}

bool PageNavigator::filterEdgeTouch(QTouchEvent *event)
{
    for (const QEventPoint &point : event->points()) {
        bool won = false;
        if (point.state() == QEventPoint::Pressed) {
            won = edgePress(edgeScenePosition(point), point.timestamp(), point.id(), false);
        } else if (m_edgeTouch.state == EdgeTouch::None || m_edgeTouch.mouse
                   || point.id() != m_edgeTouch.point) {
            continue;
        } else if (point.state() == QEventPoint::Updated) {
            won = edgeMove(edgeScenePosition(point), point.timestamp());
        } else if (point.state() == QEventPoint::Released) {
            edgeRelease(point.timestamp());
        }
        if (won) {
            setKeepTouchGrab(true);
            event->setExclusiveGrabber(point, this);
            event->accept();
            return true;
        }
    }
    return false;
}

// the mouse drags like a finger (handy on the desktop)
bool PageNavigator::filterEdgeMouse(QMouseEvent *event)
{
    // made from a touch for an item that takes mouse events only (the barrier): the touch
    // itself came through here
    if (event->pointingDevice()->type() == QInputDevice::DeviceType::TouchScreen)
        return false;
    const QEventPoint &point = event->points().first();
    bool won = false;
    if (event->type() == QEvent::MouseButtonPress) {
        if (event->button() == Qt::LeftButton)
            won = edgePress(edgeScenePosition(point), event->timestamp(), point.id(), true);
    } else if (m_edgeTouch.state == EdgeTouch::None || !m_edgeTouch.mouse) {
        return false;
    } else if (event->type() == QEvent::MouseMove) {
        won = edgeMove(edgeScenePosition(point), event->timestamp());
    } else if (event->button() == Qt::LeftButton) {
        edgeRelease(event->timestamp());
    }
    if (won) {
        setKeepMouseGrab(true);
        event->setExclusiveGrabber(point, this);
        event->accept();
        return true;
    }
    return false;
}

// the rest of a touch the edge drag won; any other touch is not the navigator's
void PageNavigator::touchEvent(QTouchEvent *event)
{
    if (m_edgeTouch.state != EdgeTouch::Dragging || m_edgeTouch.mouse) {
        event->ignore();
        return;
    }
    if (event->type() == QEvent::TouchCancel) {
        edgeCancel();
        return;
    }
    for (const QEventPoint &point : event->points()) {
        if (point.id() != m_edgeTouch.point)
            continue;
        if (point.state() == QEventPoint::Updated)
            edgeMove(edgeScenePosition(point), point.timestamp());
        else if (point.state() == QEventPoint::Released)
            edgeRelease(point.timestamp());
    }
    event->accept();
}

void PageNavigator::touchUngrabEvent()
{
    if (!m_edgeTouch.mouse)
        edgeCancel();
}

void PageNavigator::mouseMoveEvent(QMouseEvent *event)
{
    if (m_edgeTouch.state != EdgeTouch::Dragging || !m_edgeTouch.mouse) {
        event->ignore();
        return;
    }
    edgeMove(edgeScenePosition(event->points().first()), event->timestamp());
}

void PageNavigator::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_edgeTouch.state != EdgeTouch::Dragging || !m_edgeTouch.mouse) {
        event->ignore();
        return;
    }
    edgeRelease(event->timestamp());
}

void PageNavigator::mouseUngrabEvent()
{
    if (m_edgeTouch.mouse)
        edgeCancel();
}

// ---------------------------------------------------------------- frames

bool PageNavigator::inFrame() const
{
    return m_inTick || (!m_testMode && FrameClock::instance()->inFrame());
}

// Ticker.start for every controller that started a simulation: inside a frame the start
// time is that frame's, else the next frame's (its first tick is t = 0)
void PageNavigator::armTickers()
{
    const bool in = inFrame();
    const double now = m_inTick ? m_frameTime : FrameClock::instance()->frameTime();
    for (const auto &r : m_routes) {
        if (r->removed || !r->controller.isAnimating() || r->tickerSerial == r->controller.simulationSerial())
            continue;
        r->tickerSerial = r->controller.simulationSerial();
        r->tickerStart = in ? now : qQNaN();
    }
}

void PageNavigator::frameTick(double frameTime)
{
    m_inTick = true;
    m_frameTime = frameTime;
    for (size_t i = 0; i < m_routes.size(); ++i) {
        Route *r = m_routes[i].get();
        // a ticker started during this frame ticks from the next one on
        if (r->removed || !r->controller.isAnimating() || r->tickerSerial != r->controller.simulationSerial())
            continue;
        if (qIsNaN(r->tickerStart))
            r->tickerStart = frameTime;
        // for the frame log: the drop after a back swipe, else push or pop
        FrameLog::note(linear() ? FrameLog::Settle
                       : r->controller.status() == Status::Reverse ? FrameLog::Pop : FrameLog::Push);
        const double elapsed = frameTime - r->tickerStart;
        // AnimationController._tick gets a Duration: whole microseconds
        r->controller.tick(std::round(elapsed * 1000.0) / 1e6);
    }
    checkHops();
    armTickers();
    m_inTick = false;
    finish();
}

void PageNavigator::finish()
{
    m_routes.erase(std::remove_if(m_routes.begin(), m_routes.end(),
                                  [](const std::unique_ptr<Route> &r) { return r->removed; }),
                   m_routes.end());
    layout();
    bool animating = false;
    for (const auto &r : m_routes)
        animating |= r->controller.isAnimating();
    if (!m_testMode) {
        if (animating)
            FrameClock::instance()->subscribe(this, [this](double t) { frameTick(t); });
        else
            FrameClock::instance()->unsubscribe(this);
    }
    // the top route (incl. a popping one) and the present route below it
    Transition transition;
    transition.routes = int(m_routes.size());
    transition.running = animating || m_userGestures > 0;
    if (!m_routes.empty() && width() > 0) {
        const Route *top = m_routes.back().get();
        transition.top = top->frame->property("pageX").toDouble() / width();
        if (const Route *below = presentBelow(top))
            transition.below = below->frame->property("pageX").toDouble() / width();
    }
    const bool transitionDiffers = transition.top != m_transition.top || transition.below != m_transition.below
            || transition.routes != m_transition.routes || transition.running != m_transition.running;
    m_transition = transition;
    const int d = depth();
    QQuickItem *current = currentItem();
    const bool gesture = userGestureInProgress();
    const bool depthDiffers = d != m_lastDepth;
    const bool currentDiffers = current != m_lastCurrent;
    const bool gestureDiffers = gesture != m_lastGesture;
    m_lastDepth = d;
    m_lastCurrent = current;
    m_lastGesture = gesture;
    if (depthDiffers)
        emit depthChanged();
    if (currentDiffers)
        emit currentItemChanged();
    if (transitionDiffers)
        emit transitionChanged(transition.top, transition.below, transition.routes, transition.running);
    if (gestureDiffers)
        emit userGestureInProgressChanged();
    updateSystemBack();
}

namespace {

// a grabbed push (see the header): piecewise linear through (0, 0), (value, shown), (1, 1)
double grabMap(double c, double value, double shown)
{
    if (c == value)
        return shown;
    if (c < value)
        return shown * c / value;
    return shown + (1.0 - shown) * (c - value) / (1.0 - value);
}

} // namespace

// CupertinoPageTransition (route.dart:531-573): position fractions and the shadow, and the
// argument of the barrier's Curves.ease
PageNavigator::Visible PageNavigator::visible(const Route *r) const
{
    const double pv = r->controller.value();
    const double sv = trainValue(r->secondary);
    Visible v { pv, sv, pv, pv }; // linear during a user gesture
    if (!linear()) {
        const bool primaryReverse = r->primaryLatch.value_or(r->controller.status()) == Status::Reverse;
        v.primary = flutter::transform(primaryReverse ? Curve::FastEaseInToSlowEaseOutFlipped : Curve::FastEaseInToSlowEaseOut, pv);
        const bool secondaryReverse = r->secondaryLatch.value_or(trainStatus(r->secondary)) == Status::Reverse;
        v.secondary = flutter::transform(secondaryReverse ? Curve::EaseInToLinear : Curve::LinearToEaseOut, sv);
        v.shadow = flutter::transform(Curve::LinearToEaseOut, pv); // no reverse curve
        return v;
    }
    if (r->grab) {
        v.shadow = grabMap(pv, r->grab->value, r->grab->shadow);
        v.barrier = grabMap(pv, r->grab->value, r->grab->barrier);
    }
    if (const Route *above = find(r->secondary); above && above->grab)
        v.secondary = grabMap(sv, above->grab->value, above->grab->secondary);
    return v;
}

// deliberate deviation: the back swipe may grab a route while its push runs, as long as the
// page below follows it directly (no train hopping), so the grab can keep every value
bool PageNavigator::pushGrabbable(const Route *r) const
{
    if (linear() || r->popping || r->controller.status() != Status::Forward || !r->controller.isAnimating())
        return false;
    const Route *below = presentBelow(r);
    return below && below->secondary == r->id && below->hopNext < 0;
}

// the modal barrier (routes.dart:2281-2313), _ModalScope's IgnorePointer
// (routes.dart:1157-1225) and the overlay's opaque entries
void PageNavigator::layout()
{
    const double w = width();
    const bool lin = linear();
    bool covered = false; // below a route whose animation completed: offstage
    for (int i = int(m_routes.size()) - 1; i >= 0; --i) {
        Route *r = m_routes[size_t(i)].get();
        if (r->removed)
            continue;
        const Status ps = r->controller.status();
        const Visible v = visible(r);
        // Offset tweens, FractionalTranslation by the page width
        const double primaryX = (1.0 - v.primary) * w;
        const double secondaryX = kParallax * v.secondary * w;
        r->frame->setVisible(!covered);
        r->frame->setProperty("pageX", primaryX + secondaryX);
        if (i == int(m_routes.size()) - 1)
            FrameLog::navLayout(this, primaryX + secondaryX);
        r->frame->setProperty("shadowAlpha", kShadowAlpha * v.shadow);
        // the first route's barrier lies under its own opaque page
        r->frame->setProperty("barrierAlpha", i == 0 ? 0.0 : kBarrierAlpha * flutter::transform(Curve::Ease, v.barrier));
        r->frame->setProperty("barrierAbsorbs", ps == Status::Forward || ps == Status::Completed);
        if (BouncingScroller *s = r->scroller) {
            s->setContentIgnored(ps == Status::Reverse || lin);
            s->setHitShift(-secondaryX); // transformHitTests: false for the parallax
            // the strip at the navigator's left edge, which is the page's once it has arrived
            s->setEdgeGesture(edgeGestureEnabled(r), m_edgeWidth, this);
        }
        if (ps == Status::Completed)
            covered = true;
    }
}

void PageNavigator::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.width() != oldGeometry.width())
        layout();
}

// a hidden tab: its touches end as canceled (a back swipe then decides by position), and a
// system back gesture on it too (the page returns)
void PageNavigator::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (change == ItemVisibleHasChanged || change == ItemEnabledHasChanged
        || change == ItemSceneChange) {
        // which navigator a system back goes to depends on these
        if (SystemBack *back = SystemBack::instance()) {
            if (change == ItemSceneChange && value.window)
                back->watch(value.window);
            back->update();
        }
    }
    if (change == ItemVisibleHasChanged && !value.boolValue) {
        systemBackCancelled();
        QList<QPointer<BouncingScroller>> scrollers;
        for (const auto &r : m_routes)
            scrollers.append(r->scroller);
        for (const QPointer<BouncingScroller> &s : scrollers)
            if (s)
                s->cancelTouch();
        if (m_edgeTouch.state == EdgeTouch::Dragging) {
            ungrabTouchPoints();
            ungrabMouse();
            edgeCancel(); // if the ungrab did not report it
        }
        m_edgeTouch.state = EdgeTouch::None;
    }
}

} // namespace NativeExtras
