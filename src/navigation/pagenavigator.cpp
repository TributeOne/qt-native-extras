// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior,
// constants and formulas of Flutter 3.41.7's Navigator with CupertinoPageRoute (push/pop transition,
// parallax, barrier, edge shadow, back swipe) and with MaterialPageRoute on Android (the
// FadeForwards transition and the predictive back transition).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#include "pagenavigator.h"

#include "platformscroller.h"
#include "frameclock.h"
#include "framelog.h"
#include "heldpresses_p.h"
#include "keyboardfirst_p.h"
#include "systemback_p.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QOperatingSystemVersion>
#include <QPointer>
#include <QQmlProperty>
#include <QQuickWindow>
#include <QScopedValueRollback>
#include <QTouchEvent>
#include <QtQuick/private/qquickdeliveryagent_p_p.h>
#include <QtQuick/private/qquickitem_p.h>

#include <algorithm>

namespace NativeExtras {

using namespace flutter;

PageNavigator::PageNavigator(QQuickItem *parent)
    : QQuickItem(parent), m_heldPresses(new HeldPresses(this))
{
    // the edge strip of pages without a scroller: see childMouseEventFilter()
    setFiltersChildMouseEvents(true);
    setFlag(ItemIsFocusScope);
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    applyPageTransition();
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

void PageNavigator::setBarrierColor(const QColor &color)
{
    if (color == m_barrierColor)
        return;
    m_barrierColor = color;
    for (const auto &r : m_routes) {
        if (r->frame)
            r->frame->setProperty("barrierColor", m_barrierColor);
    }
    layout();
    emit barrierColorChanged();
}

void PageNavigator::setPageTransition(PageTransition transition)
{
    if (transition == m_pageTransition)
        return;
    m_pageTransition = transition;
    emit pageTransitionChanged();
    applyPageTransition();
    if (m_completed)
        finish();
}

// The transition in use follows the property, except while a user gesture runs: the gesture
// keeps the transition it began with (page_transitions_theme.dart:914-921).
void PageNavigator::applyPageTransition()
{
    if (linear())
        return;
    PageTransition transition = m_pageTransition;
    if (transition == PlatformTransition) {
        const bool android
                = QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Android;
        transition = android ? FadeTransition : SlideTransition;
    }
    if (transition == m_activeTransition)
        return;
    m_activeTransition = transition;
    relatch(); // the other transition's widgets are built anew, on the animations as they are
}

// PageTransitionsBuilder.transitionDuration, for a push and a pop alike
double PageNavigator::transitionDurationUs() const
{
    return fade() ? kFadeForwardsDurationUs : kTransitionDurationUs;
}

// MediaQuery.sizeOf: the window, which the navigator need not fill
QSizeF PageNavigator::screenSize() const
{
    const QQuickWindow *w = window();
    return w ? w->contentItem()->size() : size();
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

// a navigator the user sees in the route's page
template<typename Predicate>
const PageNavigator *PageNavigator::findInner(const Route *r, Predicate predicate) const
{
    const SystemBack *back = SystemBack::instance();
    if (!back)
        return nullptr;
    for (const PageNavigator *inner : back->navigators()) {
        if (inner->isVisible() && inner->isEnabled() && r->page->isAncestorOf(inner)
            && predicate(inner)) {
            return inner;
        }
    }
    return nullptr;
}

// PopScope.canPop, as ModalRoute.popDisposition asks it: the page that says no to popping the
// route, its own or one in a navigator inside it
PageNavigatorAttached *PageNavigator::refusing(const Route *r) const
{
    if (r->attached && !r->attached->canPop())
        return r->attached;
    PageNavigatorAttached *page = nullptr;
    findInner(r, [&page](const PageNavigator *inner) {
        const Route *top = inner->topPresent();
        page = top ? inner->refusing(top) : nullptr;
        return page != nullptr;
    });
    return page;
}

// Whether a navigator inside the route's page is in the way of its back swipe: one that can go
// back itself, with its strip over this one, or one whose page says no. Asked for each touch and
// not kept: it also depends on where the other navigator lies.
bool PageNavigator::innerGoesFirst(const Route *r) const
{
    const QRectF strip(0, 0, m_edgeWidth, height());
    return findInner(r, [this, &strip](const PageNavigator *inner) {
        const Route *top = inner->topPresent();
        if (!top)
            return false;
        const QRectF other(0, 0, std::min(inner->m_edgeWidth, inner->width()), inner->height());
        return !inner->isFirst(top) && strip.intersects(inner->mapRectToItem(this, other));
    });
}

// for the scroller of the top page (PressRival)
bool PageNavigator::edgeStripFree() const
{
    const Route *r = topPresent();
    return !r || !innerGoesFirst(r);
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
    connect(frame, &QQuickItem::focusChanged, this, [this, frame](bool focus) {
        if (focus)
            pageTookFocus(frame);
    });
    frame->setProperty("pageColor", m_pageColor);
    frame->setProperty("barrierColor", m_barrierColor);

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
    if (page->isFocusScope()) // a Page of Qt Quick Controls, say: the way to its items
        page->setFocus(true);

    auto route = std::make_unique<Route>();
    Route *r = route.get();
    r->id = m_nextId++;
    r->frame = frame;
    r->page = page;
    r->scroller = qobject_cast<PlatformScroller *>(page->property("scroller").value<QObject *>());
    const int id = r->id;
    r->controller.onStatusChanged = [this, id](Status status) { onStatus(id, status); };
    if (PlatformScroller *s = r->scroller) {
        connect(s, &PlatformScroller::edgeDragStarted, this, [this, id](qreal x, qreal, qreal) {
            const Route *r = find(id);
            if (r && !refuseSwipe(r))
                onEdgeStart(id, x);
        });
        connect(s, &PlatformScroller::edgeDragUpdated, this, [this, id](qreal x, qreal, qreal) { onEdgeUpdate(id, x); });
        connect(s, &PlatformScroller::edgeDragEnded, this, [this, id, s](qreal, qreal, qreal t) {
            LsqVelocityTracker tracker;
            for (const QVariant &v : s->edgeSamples()) {
                const QVariantMap sample = v.toMap();
                tracker.addPosition(sample.value("t").toDouble(), sample.value("x").toDouble(),
                                    sample.value("y").toDouble());
            }
            onEdgeEnd(id, tracker, t);
        });
        connect(s, &PlatformScroller::edgeDragCanceled, this, [this, id] { onEdgeCancel(id); });
    }
    r->attached = qobject_cast<PageNavigatorAttached *>(
            qmlAttachedPropertiesObject<PageNavigator>(page, true));
    connect(r->attached, &PageNavigatorAttached::canPopChanged, this,
            &PageNavigator::updateSystemBack);
    m_routes.push_back(std::move(route));
    return r;
}

QQuickItem *PageNavigator::push(QQmlComponent *page, const QVariantMap &properties, bool immediate)
{
    FrameLog::navCall(this);
    Route *r = createRoute(page, properties);
    if (!r)
        return nullptr;
    // MaterialRouteTransitionMixin.didPush: the duration of the transition in use now
    r->controller.durationUs = transitionDurationUs();
    if (immediate)
        r->controller.setValue(1.0); // TransitionRoute.didAdd
    else
        r->controller.forward();     // TransitionRoute.didPush
    announce();
    armTickers();
    QQuickItem *made = r->page;
    finish();
    cancelHeldPresses();
    return made;
}

bool PageNavigator::pop(bool immediate)
{
    const Route *r = topPresent();
    if (!r || isFirst(r))
        return false;
    popAbove(presentBelow(r), immediate);
    return true;
}

bool PageNavigator::popTo(QQuickItem *page, bool immediate)
{
    for (const auto &r : m_routes) {
        if (r->removed || r->popping || r->page != page)
            continue;
        popAbove(r.get(), immediate);
        return true;
    }
    return false;
}

// Navigator._afterNavigation. Last in an operation: what is canceled may change the page again.
void PageNavigator::cancelHeldPresses()
{
    if (!userGestureInProgress())
        m_heldPresses->cancel();
}

void PageNavigator::popAbove(const Route *keep, bool immediate)
{
    FrameLog::navCall(this);
    const bool changes = topPresent() != keep;
    if (immediate) {
        for (auto it = m_routes.rbegin(); it != m_routes.rend() && it->get() != keep; ++it)
            finalize(it->get());
    } else {
        for (Route *r = topPresent(); r != keep; r = topPresent())
            popRoute(r);
        armTickers();
    }
    finish();
    if (changes)
        cancelHeldPresses();
}

bool PageNavigator::goBack()
{
    const Route *r = topPresent();
    if (PageNavigatorAttached *page = r ? refusing(r) : nullptr) {
        emit page->popRefused();
        return false;
    }
    return pop();
}

PageNavigatorAttached *PageNavigator::qmlAttachedProperties(QObject *object)
{
    return new PageNavigatorAttached(object);
}

void PageNavigatorAttached::setCanPop(bool can)
{
    if (can == m_canPop)
        return;
    m_canPop = can;
    emit canPopChanged();
}

void PageNavigatorAttached::setIsCurrent(bool current)
{
    if (current == m_isCurrent)
        return;
    m_isCurrent = current;
    emit isCurrentChanged();
}

void PageNavigatorAttached::setArrived()
{
    if (m_arrived)
        return;
    m_arrived = true;
    emit arrivedChanged();
}

// _RouteEntry.handlePop with TransitionRoute.didPop, then didPopNext on the route below
void PageNavigator::popRoute(Route *r)
{
    r->popping = true;
    r->controller.reverseDurationUs = transitionDurationUs(); // ...Mixin.didPop
    r->controller.reverse(); // the duration times the remaining fraction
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
    for (const auto &r : m_routes) {
        if (isFirst(r.get())) {
            popAbove(r.get(), true);
            return;
        }
    }
}

QQuickItem *PageNavigator::replaceAll(QQmlComponent *page, const QVariantMap &properties)
{
    FrameLog::navCall(this);
    Route *first = createRoute(page, properties);
    if (!first)
        return nullptr;
    first->controller.setValue(1.0); // as an initial route
    for (auto it = m_routes.rbegin(); it != m_routes.rend(); ++it) {
        if (it->get() != first)
            finalize(it->get());
    }
    announce();
    finish();
    return first->page;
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
    r->preview.reset();
    if (r->scroller)
        disconnect(r->scroller, nullptr, this, nullptr);
    r->frame->setVisible(false); // finish() deletes it, with the page
    r->leftPage = r->page;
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
        r->preview.reset();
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
    if (m_userGestures > 0 && --m_userGestures == 0) {
        applyPageTransition(); // a change that waited for the gesture's end
        relatch();
    }
}

// linearTransition flipped: CupertinoPageTransition drops or builds its CurvedAnimations;
// a new one takes the direction of a running parent. The same for FadeTransition, whose
// DualTransitionBuilders exist only without a user gesture and start with the animations'
// statuses as they are (dual_transition_builder.dart:95-100).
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

// the rest of dragEnd, after the decision: back in place (forward) or pop, unless the page
// says no by now (deliberate deviation, see PageNavigatorAttached)
void PageNavigator::settleGesture(Route *r, bool forward)
{
    r->gesture = false;
    const bool isCurrent = r == topPresent();
    const QPointer<PageNavigatorAttached> refused
            = !forward && isCurrent ? refusing(r) : nullptr;
    if (refused)
        forward = true;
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
    if (refused)
        emit refused->popRefused(); // last: a handler may remove the page
}

// ---------------------------------------------------------------- the system's back

// Whether a system back has a page to pop here, or one that refuses: the first page too,
// else the system would leave the app. Visibility is SystemBack's part.
bool PageNavigator::canHandleSystemBack() const
{
    const Route *r = topPresent();
    return m_completed && r && (!isFirst(r) || refusing(r));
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

void PageNavigator::systemBackStarted(double touchY, bool fromRightEdge)
{
    systemBackCancelled(); // one that never ended
    m_systemBack.started = true;
    m_systemBack.startTouchY = touchY;
    m_systemBack.fromRightEdge = fromRightEdge;
}

// SlideTransition: the top page follows the progress like a finger that went down in the
// edge strip and has travelled `progress` widths: the same linear positions, also for a
// page that is still being pushed (onEdgeStart).
// FadeTransition: Flutter's predictive back (_PredictiveBackGestureDetector and
// TransitionRoute.handleStartBackGesture/handleUpdateBackGestureProgress,
// widgets/routes.dart:566-580): the route's controller is 1 - progress, and the transition
// draws the page from that and from the touch's y (fadePlacement).
void PageNavigator::systemBackProgressed(double progress, double touchY)
{
    if (!m_systemBack.started)
        return;
    Route *r = find(m_systemBack.route);
    if (!r) {
        if (m_systemBack.route >= 0)
            return; // its page was removed under it
        // as for a finger: not a page a finger holds, and not during a transition the
        // swipe cannot take over (FadeTransition: any transition, as Flutter's
        // popGestureEnabled). Such a back has no preview; it still pops when invoked.
        r = topPresent();
        if (!r || r->gesture)
            return;
        if (fade()) {
            if (!popGestureEnabled(r))
                return;
            r->gesture = true;
            r->preview = Route::Preview { m_systemBack.fromRightEdge };
            didStartUserGesture();
        } else {
            if (!edgeGestureEnabled(r))
                return;
            onEdgeStart(r->id, 0);
        }
        m_systemBack.route = r->id;
        m_systemBack.startValue = r->controller.value();
    }
    FrameLog::note(FrameLog::BackSwipe);
    const double travelled = std::clamp(progress, 0.0, 1.0);
    if (r->preview) {
        r->preview->yShift = predictiveBackYShift(touchY - m_systemBack.startTouchY,
                                                  screenSize().height());
        // not for a route that is no longer the current one (routes.dart:574-579)
        if (r == topPresent())
            r->controller.setValue(1.0 - travelled);
    } else {
        r->controller.setValue(m_systemBack.startValue - travelled);
    }
    checkHops();
    finish();
}

// the system decided against the back: the page returns, wherever it is
void PageNavigator::systemBackCancelled()
{
    const int id = m_systemBack.route;
    m_systemBack = SystemBackGesture();
    if (Route *r = find(id); r && r->gesture) {
        if (r->preview)
            settlePreview(r, false);
        else
            settleGesture(r, true);
        finish();
    }
}

// The end of a back gesture with FadeTransition: TransitionRoute._handleDragEnd
// (widgets/routes.dart:592-620), and what the predictive back transition does with its
// phase (predictive_back_page_transitions_builder.dart:268-282, 422-457).
void PageNavigator::settlePreview(Route *r, bool commit)
{
    r->gesture = false;
    const bool isCurrent = r == topPresent();
    const QPointer<PageNavigatorAttached> refused // as in settleGesture()
            = commit && isCurrent ? refusing(r) : nullptr;
    if (refused)
        commit = false;
    if (commit) {
        // The transition goes on from what the gesture showed last. Flutter takes that from
        // its last built frame, this from the last progress; the same unless the system
        // reports a progress and the commit within one frame.
        const PagePlacement shown = fadePlacement(r);
        r->preview->committed = true;
        r->preview->bounce = 1.0 - r->controller.value();
        r->preview->dx = shown.dx;
        r->preview->dy = shown.dy;
        if (isCurrent) {
            popRoute(r); // navigator.pop()
            emit gesturePopped();
            // The pop may have finished inline (the gesture was at its end). Else the
            // whole transition runs, from 1, whatever the progress was.
            if (!r->removed && r->controller.isAnimating())
                r->controller.reverse(1.0);
        }
    } else {
        r->preview->yShift = 0; // the touch is gone with the gesture's events (:273, :407)
        if (isCurrent && r->controller.status() != Status::Completed)
            r->controller.forward(); // linear, the duration times what is left
    }
    // userGestureInProgress stays on until the animation's next status change
    if (!r->removed && r->controller.isAnimating()) {
        r->stopGestureOnStatus = true;
    } else {
        r->preview.reset();
        didStopUserGesture();
    }
    armTickers();
    if (refused)
        emit refused->popRefused();
}

// The system decided for the back: the page the gesture moved goes on from where it is,
// as after a back swipe. Without a gesture (a button, a key) it is goBack().
void PageNavigator::systemBackInvoked()
{
    const int id = m_systemBack.route;
    m_systemBack = SystemBackGesture();
    if (Route *r = find(id); r && r->gesture) {
        if (r->preview)
            settlePreview(r, true);
        else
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
    goBack();
}

// ---------------------------------------------------------------- the navigator's edge strip

// ModalRoute.popGestureEnabled (widgets/routes.dart:1913-1936): not the first route, its
// own animation completed, and the page does not refuse
bool PageNavigator::popGestureEnabled(const Route *r) const
{
    return !isFirst(r) && r->attached && r->attached->canPop()
            && r->controller.status() == Status::Completed;
}

// popGestureEnabled, plus a running push (deliberate deviation, see the header). Never with
// FadeTransition: MaterialPageRoute has no back swipe detector on Android, where the
// system's gesture owns the screen's edges.
bool PageNavigator::edgeGestureEnabled(const Route *r) const
{
    return hasEdgeStrip(r) && r->attached && r->attached->canPop();
}

// The same for a page that refuses: its strip is there to tell it so.
bool PageNavigator::hasEdgeStrip(const Route *r) const
{
    return !fade() && !isFirst(r)
            && (r->controller.status() == Status::Completed || pushGrabbable(r));
}

// A finger would begin to swipe this route: whether a page says no, which hears of it
bool PageNavigator::refuseSwipe(const Route *r) const
{
    PageNavigatorAttached *page = refusing(r);
    // queued: what hears of it may open a dialog or take the page away, and the touch is being
    // delivered
    if (page)
        QMetaObject::invokeMethod(page, &PageNavigatorAttached::popRefused, Qt::QueuedConnection);
    return page;
}

// The route whose strip a touch at `pos` (in this item) reaches. From the top: a popped route
// lets the touch through (it ignores pointers); any other route either has the strip or its
// barrier keeps the touch from the routes below.
PageNavigator::Route *PageNavigator::edgeRouteAt(QPointF pos) const
{
    if (pos.x() >= m_edgeWidth || pos.y() < 0 || pos.y() >= height())
        return nullptr;
    for (auto it = m_routes.rbegin(); it != m_routes.rend(); ++it) {
        Route *r = it->get();
        if (r->removed)
            continue;
        if (hasEdgeStrip(r))
            return innerGoesFirst(r) ? nullptr : r;
        if (r->controller.status() != Status::Reverse)
            return nullptr;
    }
    return nullptr;
}

// A touch down. True if the back swipe starts with it: while a user gesture runs the routes
// ignore pointers, so the strip is alone in the arena and wins at once, also over a scroller.
// Else the touch stays with the item under it until the slop decides.
bool PageNavigator::edgePress(QPointF scene, double timestamp, int point, bool mouse)
{
    if (m_edgeTouch.state >= EdgeTouch::Dragging)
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
    if (!linear() || refusing(r))
        return false;
    m_edgeTouch.state = EdgeTouch::Dragging;
    onEdgeStart(r->id, scene.x());
    return true;
}

// A move of the followed touch. True when the edge drag wins with it (the caller takes the
// grab); later moves update the back swipe.
bool PageNavigator::edgeMove(QPointF scene, double timestamp)
{
    if (m_edgeTouch.state == EdgeTouch::None || m_edgeTouch.state == EdgeTouch::Refused)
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
        if (!r || r->gesture || !hasEdgeStrip(r) || innerGoesFirst(r)
            // the page's scroller has the strip in its arena for the touches it gets
            || (r->scroller && r->scroller->follows(m_edgeTouch.point, m_edgeTouch.mouse))) {
            m_edgeTouch.state = EdgeTouch::None;
            return false;
        }
        if (refuseSwipe(r)) {
            m_edgeTouch.state = EdgeTouch::Refused;
            return true;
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
    if (touch.state != EdgeTouch::Dragging && touch.state != EdgeTouch::Refused)
        return;
    setKeepTouchGrab(false);
    setKeepMouseGrab(false);
    if (touch.state == EdgeTouch::Refused)
        return;
    onEdgeEnd(touch.route, touch.tracker, timestamp);
}

// the touch was canceled or the grab taken away
void PageNavigator::edgeCancel()
{
    const EdgeTouch touch = m_edgeTouch;
    m_edgeTouch.state = EdgeTouch::None;
    if (touch.state != EdgeTouch::Dragging && touch.state != EdgeTouch::Refused)
        return;
    setKeepTouchGrab(false);
    setKeepMouseGrab(false);
    if (touch.state == EdgeTouch::Refused)
        return;
    onEdgeCancel(touch.route);
}

// _ModalScope's IgnorePointer over the page `item` is in: while the route is popped, and while
// a back gesture holds the pointers (gestureHoldsPointers()). A page's scroller is told so
// itself (layout()), and has the edge strip in its arena; what it scrolls is left to it.
bool PageNavigator::ignoresPointers(const QQuickItem *item) const
{
    for (const auto &r : m_routes) {
        if (r->removed || (item != r->page && !r->page->isAncestorOf(item)))
            continue;
        if (r->controller.status() != Status::Reverse && !gestureHoldsPointers())
            return false;
        const PlatformScroller *s = r->scroller;
        const QQuickItem *target = s ? s->target() : nullptr;
        return item != s && item != target && !(target && target->isAncestorOf(item));
    }
    return false;
}

// Whether a back gesture keeps every page from the pointers: while a finger (or the system's
// back) drags a page, and while a page that was let go settles back in place. Flutter's
// _ModalScope ignores pointers while userGestureInProgress (widgets/routes.dart:1155-1157,
// 1217-1222), which a back swipe keeps on until its slide ends, a pop included
// (cupertino/route.dart, _CupertinoBackGestureController.dragEnd). Here a swipe that pops lets the
// page below take a finger as soon as the pop is decided, as after a pop by the back button; the
// popped page ignores pointers as its route runs in reverse (deliberate deviation).
bool PageNavigator::gestureHoldsPointers() const
{
    return std::any_of(m_routes.begin(), m_routes.end(), [](const auto &r) {
        return !r->removed
                && (r->gesture
                    || (r->stopGestureOnStatus && r->controller.status() != Status::Reverse));
    });
}

// Called for the pointer events of every item inside the navigator, before the item gets
// them. The events pass on unchanged (false) until the edge drag wins; then the navigator
// takes the exclusive grab, which cancels the touch for the item that had it, and gets the
// rest of the touch in touchEvent() or the mouse handlers.
// A press on a page that ignores pointers is filtered without being accepted: Qt Quick then
// skips the item and goes on to the next one below. A touch that began before stays.
bool PageNavigator::childMouseEventFilter(QQuickItem *item, QEvent *event)
{
    const auto letThrough = [this, item, event] {
        if (!static_cast<QPointerEvent *>(event)->isBeginEvent() || !ignoresPointers(item))
            return false;
        // ignore() leaves the event's points accepted, and Qt Quick sets the event by them after
        // it has asked the next ancestor that filters, a navigator around this one (Qt 6.11.3,
        // QQuickDeliveryAgentPrivate::sendFilteredPointerEventImpl): nobody would get the press.
        event->setAccepted(false);
        return true;
    };
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
        return filterEdgeTouch(static_cast<QTouchEvent *>(event)) || letThrough();
    case QEvent::TouchCancel:
        edgeCancel();
        return false;
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
        return filterEdgeMouse(static_cast<QMouseEvent *>(event)) || letThrough();
    default:
        return false;
    }
}

// The filter takes a touch only for the back swipe, so it competes for the touches that begin
// in the edge strip
bool PageNavigator::mayTakePressAt(QPointF scenePos) const
{
    return edgeRouteAt(mapFromScene(scenePos)) != nullptr;
}

// from the global position, like PlatformScroller: the same as scenePosition() when Qt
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
    if (m_edgeTouch.state < EdgeTouch::Dragging || m_edgeTouch.mouse) {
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
    if (m_edgeTouch.state < EdgeTouch::Dragging || !m_edgeTouch.mouse) {
        event->ignore();
        return;
    }
    edgeMove(edgeScenePosition(event->points().first()), event->timestamp());
}

void PageNavigator::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_edgeTouch.state < EdgeTouch::Dragging || !m_edgeTouch.mouse) {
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
            r->tickerStart = m_testMode ? frameTime : FrameClock::startTime(frameTime, window());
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

// _ModalScopeState's setFirstFocus (routes.dart:1137, 1166, 1691), in Qt Quick's terms: focus
// within a scope is active only where the scope has it, and a scope remembers its item.
void PageNavigator::focusTopPage(bool byGesture)
{
    const Route *top = topPresent();
    if (!top)
        return;
    // after a back swipe the focus stays where releaseFocus() put it
    if (byGesture && hasActiveFocus())
        return;
    m_focusReleased = false;
    const QQuickItem *wish = top->frame;
    while (wish->isFocusScope() && wish->scopedFocusItem())
        wish = wish->scopedFocusItem();
    {
        std::optional<KeyboardFirst> keyboard;
        if (!wish->flags().testFlag(ItemAcceptsInputMethod)) // else it stays for the next field
            keyboard.emplace(this);
        const QScopedValueRollback<bool> own(m_movingFocus, true); // also while a swipe ends
        top->frame->setFocus(true);
    }
    if (byGesture || hasFocus())
        return;
    // Without focus: true at the navigator, a page's item that asks for the focus took it where
    // nothing else had it, when the pages were no scopes.
    const QQuickItem *scope = parentItem();
    while (scope && !scope->isFocusScope() && scope->parentItem())
        scope = scope->parentItem();
    if (!wish->isFocusScope() && scope && !scope->scopedFocusItem())
        setFocus(true);
}

// While a user gesture moves the pages none of them can have the focus (canRequestFocus,
// routes.dart:1220), so the keyboard closes as the gesture begins. Nothing gives the focus back
// when it ends, in Flutter neither: it stays with the navigator until a page comes or goes by
// itself or the user taps a field. The page's scope still knows its item.
void PageNavigator::releaseFocus()
{
    QQuickItem *page = scopedFocusItem();
    if (page && hasActiveFocus()) {
        m_focusReleased = true;
        const KeyboardFirst keyboard(this);
        page->setFocus(false);
    }
}

// A page that is covered, that leaves or that a gesture moves may ask for the focus: a field in
// it does when an answer arrives, and a Qt Quick Controls popup gives it back, as it closes, to
// the field that had it before. The page only notes its item, and the focus goes back to where it
// was.
void PageNavigator::pageTookFocus(QQuickItem *frame)
{
    const Route *top = topPresent();
    if (!top || m_movingFocus)
        return;
    const bool gesture = userGestureInProgress();
    if (top->frame == frame && !gesture) {
        m_focusReleased = false;
        return;
    }
    // Outside the navigator: forceActiveFocus(), which got us here, is on its way up through the
    // scopes and takes the focus from there next.
    QQuickItem *outside = window() ? window()->activeFocusItem() : nullptr;
    if (outside && outside != this && !isAncestorOf(outside)) {
        QMetaObject::invokeMethod(this, [this, outside = QPointer<QQuickItem>(outside)] {
            if (outside && outside->isVisible() && outside->isEnabled() && hasActiveFocus())
                outside->forceActiveFocus();
        }, Qt::QueuedConnection);
    }
    if (gesture || m_focusReleased)
        frame->setFocus(false);
    else
        top->frame->setFocus(true);
}

// isCurrent and arrived of every page. The page that is covered or goes hears of it first, and a
// page that comes without a transition has arrived when it becomes the current one.
void PageNavigator::tellPages()
{
    struct Told {
        QPointer<PageNavigatorAttached> page;
        bool arrived;
    };
    std::vector<Told> others;
    Told current {};
    const Route *top = topPresent();
    for (const auto &r : m_routes) {
        const Told told { r->attached, r->controller.status() == Status::Completed };
        if (r.get() == top)
            current = told;
        else
            others.push_back(told);
    }
    others.push_back(current);
    // what hears of it may push or pop, which tells the pages anew
    const QPointer<PageNavigator> self(this);
    const int telling = ++m_tellings;
    for (const Told &told : others) {
        if (told.page && told.arrived)
            told.page->setArrived();
        if (!self || telling != m_tellings)
            return;
        if (told.page)
            told.page->setIsCurrent(&told == &others.back());
        if (!self || telling != m_tellings)
            return;
    }
}

void PageNavigator::finish()
{
    // the upper page goes first: it may use what a lower one owns
    for (auto it = m_routes.rbegin(); it != m_routes.rend(); ++it) {
        if (!(*it)->removed)
            continue;
        // The page before its frame. A popup of a page closes as the frame lets go of the page, and
        // the rows in it, which have no owner, would look for what they belong to: the ids of a
        // page on its way out with its frame are gone by then.
        const QPointer<QQuickItem> &page = (*it)->leftPage;
        if (page && page->parent() == (*it)->frame)
            page->deleteLater();
        (*it)->frame->deleteLater();
    }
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
    const bool runningDiffers = transition.running != m_transition.running;
    m_transition = transition;
    const int d = depth();
    QQuickItem *current = currentItem();
    const bool gesture = userGestureInProgress();
    const bool depthDiffers = d != m_lastDepth;
    const bool currentDiffers = current != m_lastCurrent;
    const bool gestureDiffers = gesture != m_lastGesture;
    const bool gestureBegins = gesture && !m_lastGesture;
    const bool byGesture = gesture || m_lastGesture;
    m_lastDepth = d;
    m_lastCurrent = current;
    m_lastGesture = gesture;
    if (depthDiffers)
        emit depthChanged();
    if (gestureBegins)
        releaseFocus();
    if (currentDiffers) {
        focusTopPage(byGesture);
        emit currentItemChanged();
    }
    tellPages();
    if (transitionDiffers)
        emit transitionChanged(transition.top, transition.below, transition.routes, transition.running);
    if (gestureDiffers)
        emit userGestureInProgressChanged();
    if (runningDiffers)
        emit runningChanged();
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

// What MaterialPageRoute draws on Android (material/page_transitions_theme.dart:808):
// while a user gesture runs every route shows the predictive back transition on its own
// animation, and nothing of the route above it (predictive_back_...dart:74-92); else
// FadeForwards, the route's own transition and the one for the route above nested. dx and
// dy in lp, inside the scale.
PagePlacement PageNavigator::fadePlacement(const Route *r) const
{
    const double pv = r->controller.value();
    if (linear()) {
        const Route::Preview preview = r->preview.value_or(Route::Preview());
        const QSizeF screen = screenSize();
        if (preview.committed) {
            return predictiveBackCommit(pv, preview.bounce, preview.dx, preview.dy,
                                        screen.height());
        }
        return predictiveBackGesture(pv, preview.yShift, preview.fromRightEdge, screen.width());
    }
    // DualTransitionBuilder: a transition that is turned around midway keeps its builder
    const Status primary = r->primaryLatch.value_or(r->controller.status());
    const Status secondary = r->secondaryLatch.value_or(trainStatus(r->secondary));
    const PagePlacement own = fadeForwardsPrimary(
            pv, primary == Status::Reverse || primary == Status::Completed);
    const PagePlacement next = fadeForwardsSecondary(
            trainValue(r->secondary),
            secondary == Status::Reverse || secondary == Status::Completed);
    PagePlacement p;
    p.dx = own.dx * width() + next.dx * width(); // SlideTransitions: of the page's width
    p.opacity = own.opacity * next.opacity;
    return p;
}

// Flutter's Offstage over a covered route (the overlay's entries below an opaque one,
// widgets/overlay.dart): laid out, but not painted, hit or in the semantics. Hiding the frame
// would take the page out of its own layout too: a Qt Quick Controls Page lays out a header or
// footer only while it isVisible() (Qt 6.11.3, QQuickPagePrivate::relayout), so its content grew
// by the header's height while covered, and a list at its end was past it. RouteFrame.qml blocks
// the drawing and the accessibility; the frame becomes a tab fence, which the tab chain does not
// enter from outside (QQuickItemPrivate::nextTabChildItem), as a popup's item is.
void PageNavigator::setOffstage(Route *r, bool offstage)
{
    if (r->offstage == offstage)
        return;
    r->offstage = offstage;
    QQuickItemPrivate::get(r->frame)->isTabFence = offstage;
    r->frame->setProperty("offstage", offstage);
    if (offstage) {
        // Qt takes the pointer from an item it hides (QQuickItemPrivate::setEffectiveVisibleRecur,
        // QQuickDeliveryAgentPrivate::removeGrabber): what the page holds is canceled, now and,
        // for a press whose handler covered the page, once that press has been delivered
        dropGrabs(r->frame);
        QMetaObject::invokeMethod(
                this,
                [this, frame = QPointer<QQuickItem>(r->frame)] {
                    if (frame && frame->property("offstage").toBool())
                        dropGrabs(frame);
                },
                Qt::QueuedConnection);
    }
    // a navigator in the page is no target of the system's back while it is covered
    if (SystemBack *back = SystemBack::instance())
        back->update();
}

void PageNavigator::dropGrabs(QQuickItem *frame)
{
    QQuickDeliveryAgentPrivate *agent = QQuickItemPrivate::get(frame)->deliveryAgentPrivate();
    if (!agent)
        return;
    QList<QQuickItem *> items{ frame };
    while (!items.isEmpty()) {
        QQuickItem *item = items.takeLast();
        agent->removeGrabber(item, true, true, true);
        items.append(item->childItems());
    }
}

bool PageNavigator::isOffstage(const QQuickItem *item)
{
    for (; item; item = item->parentItem()) {
        const auto *navigator = qobject_cast<const PageNavigator *>(item->parentItem());
        if (!navigator)
            continue;
        for (const auto &r : navigator->m_routes) {
            if (r->frame == item && r->offstage)
                return true;
        }
    }
    return false;
}

// the modal barrier (routes.dart:2281-2313), _ModalScope's IgnorePointer
// (routes.dart:1157-1225) and the overlay's opaque entries
void PageNavigator::layout()
{
    const double w = width();
    const bool lin = linear();
    const bool holdsPointers = gestureHoldsPointers();
    const double barrierOpacity = m_barrierColor.rgba64().alpha() / 65535.0;
    bool covered = false; // below a route whose animation completed: offstage
    for (int i = int(m_routes.size()) - 1; i >= 0; --i) {
        Route *r = m_routes[size_t(i)].get();
        if (r->removed)
            continue;
        const Status ps = r->controller.status();
        double pageX = 0;
        double shadowAlpha = 0;
        double barrierAlpha = 0; // MaterialPageRoute.barrierColor is null (material/page.dart:136)
        double parallax = 0;     // the part of pageX that moves the picture only
        PagePlacement placement;
        bool backdrop = false;
        if (fade()) {
            placement = fadePlacement(r);
            // Flutter scales the translation with the page; an item's scale leaves its
            // position alone
            pageX = placement.scale * placement.dx;
            // the surface color behind a page while the route above it moves
            // (page_transitions_theme.dart:547-552)
            backdrop = !lin && isAnimating(trainStatus(r->secondary));
        } else {
            const Visible v = visible(r);
            // Offset tweens, FractionalTranslation by the page width
            const double primaryX = (1.0 - v.primary) * w;
            const double secondaryX = kParallax * v.secondary * w;
            pageX = primaryX + secondaryX;
            shadowAlpha = kShadowAlpha * v.shadow;
            // the first route's barrier lies under its own opaque page
            barrierAlpha = i == 0 ? 0.0
                                  : barrierOpacity * flutter::transform(Curve::Ease, v.barrier);
            parallax = secondaryX; // transformHitTests: false (cupertino/route.dart:566)
        }
        setOffstage(r, covered);
        r->frame->setProperty("veiled", m_pointerSeen && (lin || r != topPresent()));
        r->frame->setProperty("pageX", pageX);
        r->frame->setProperty("pageParallax", parallax);
        r->frame->setProperty("pageY", placement.scale * placement.dy);
        r->frame->setProperty("pageScale", placement.scale);
        r->frame->setProperty("pageOpacity", placement.opacity);
        r->frame->setProperty("pageRadius", placement.radius);
        r->frame->setProperty("backdrop", backdrop);
        if (i == int(m_routes.size()) - 1)
            FrameLog::navLayout(this, pageX);
        r->frame->setProperty("shadowAlpha", shadowAlpha);
        r->frame->setProperty("barrierAlpha", barrierAlpha);
        r->frame->setProperty("barrierAbsorbs", ps == Status::Forward || ps == Status::Completed);
        if (PlatformScroller *s = r->scroller) {
            s->setContentIgnored(ps == Status::Reverse || holdsPointers);
            // the strip at the navigator's left edge, which is the page's once it has arrived
            s->setEdgeGesture(hasEdgeStrip(r), m_edgeWidth, this);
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

// Sees the first event of a mouse or a trackpad before the pages do. Until then no page is veiled:
// that clips the page, which costs drawing time when it changes, and a phone hardly ever needs it.
bool PageNavigator::eventFilter(QObject *watched, QEvent *event)
{
    // a window of Qt Quick takes every touch, so Qt does not send it mouse events made from one
    if (watched == m_watchedWindow
        && (event->type() == QEvent::MouseMove || event->type() == QEvent::Wheel)) {
        m_pointerSeen = true;
        m_watchedWindow->removeEventFilter(this);
        m_watchedWindow = nullptr;
        layout();
    }
    return QQuickItem::eventFilter(watched, event);
}

// a hidden tab: its touches end as canceled (a back swipe then decides by position), and a
// system back gesture on it too (the page returns)
void PageNavigator::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange && !m_pointerSeen) {
        if (m_watchedWindow)
            m_watchedWindow->removeEventFilter(this);
        m_watchedWindow = value.window;
        if (value.window)
            value.window->installEventFilter(this);
    }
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
        QList<QPointer<PlatformScroller>> scrollers;
        for (const auto &r : m_routes)
            scrollers.append(r->scroller);
        for (const QPointer<PlatformScroller> &s : scrollers)
            if (s)
                s->cancelTouch();
        if (m_edgeTouch.state >= EdgeTouch::Dragging) {
            ungrabTouchPoints();
            ungrabMouse();
            edgeCancel(); // if the ungrab did not report it
        }
        m_edgeTouch.state = EdgeTouch::None;
    }
}

} // namespace NativeExtras
