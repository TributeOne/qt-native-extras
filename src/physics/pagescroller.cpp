// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter), see pagescroller.h.
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#include "pagescroller.h"

#include "flickablevelocity_p.h"
#include "frameclock.h"
#include "framelog.h"
#include "platformscroller.h"
#include "touchprecision_p.h"

#include <QMouseEvent>
#include <QOperatingSystemVersion>
#include <QQuickWindow>
#include <QTouchEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace NativeExtras {

using namespace flutter;

namespace {

// Curves.ease: Cubic(0.25, 0.1, 0.25, 1.0) with Flutter's bisection (animation/curves.dart)
double ease(double t)
{
    const auto evaluate = [](double a, double b, double m) {
        return 3 * a * (1 - m) * (1 - m) * m + 3 * b * (1 - m) * m * m + m * m * m;
    };
    double start = 0.0, end = 1.0;
    while (true) {
        const double mid = (start + end) / 2;
        const double x = evaluate(0.25, 0.25, mid);
        if (std::abs(t - x) < 0.001)
            return evaluate(0.1, 1.0, mid);
        (x < t ? start : end) = mid;
    }
}

// an input handler keeps its grab, an item when it says so (as Flickable sees it)
bool keepsGrab(const QObject *grabber)
{
    const auto *item = qobject_cast<const QQuickItem *>(grabber);
    return grabber && (!item || item->keepTouchGrab() || item->keepMouseGrab());
}

} // namespace

PageScroller::PageScroller(QQuickItem *parent) : QQuickItem(parent)
{
    setFiltersChildMouseEvents(true);
    // for a press on a page with nothing that takes it
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    TouchPrecision::instance()->start();
}

PageScroller::~PageScroller()
{
    FrameClock::instance()->unsubscribe(this);
}

void PageScroller::setTarget(QQuickItem *target)
{
    if (target == m_target)
        return;
    if (m_target)
        disconnect(m_target, nullptr, this, nullptr);
    m_touch.state = m_touch.state == Touch::None ? Touch::None : Touch::Left;
    setActivity(Activity::Idle);
    m_target = target;
    if (target) {
        if (!target->inherits("QQuickFlickable"))
            qWarning("PageScroller: the target has to be a Flickable");
        target->setProperty("interactive", false); // the gestures are this item's
        connect(target, SIGNAL(contentXChanged()), this, SLOT(readPage()));
        connect(target, &QQuickItem::widthChanged, this, &PageScroller::keepPage);
    }
    readPage();
    emit targetChanged();
}

// ---------------------------------------------------------------- position

double PageScroller::pixels() const
{
    return m_target ? m_target->property("contentX").toDouble() : 0.0;
}

double PageScroller::minExtent() const
{
    return m_target ? m_target->property("originX").toDouble() : 0.0;
}

double PageScroller::maxExtent() const
{
    if (!m_target)
        return 0.0;
    const double width = m_target->property("contentWidth").toDouble();
    return minExtent() + std::max(0.0, width - pageWidth());
}

double PageScroller::pageWidth() const
{
    return m_target ? m_target->width() : 0.0;
}

double PageScroller::devicePixelRatio() const
{
    if (m_testDpr > 0)
        return m_testDpr;
    return window() ? window()->effectiveDevicePixelRatio() : 1.0;
}

// TabBarView asks for ClampingScrollPhysics everywhere, but the start of a drag and the speed
// of its end follow the platform's physics below it
bool PageScroller::clamping() const
{
    return m_testClamping.value_or(QOperatingSystemVersion::currentType()
                                   == QOperatingSystemVersion::Android);
}

void PageScroller::readPage()
{
    if (!qIsNaN(m_keptPage) || pageWidth() <= 0)
        return;
    const double page = (pixels() - minExtent()) / pageWidth();
    if (page == m_page)
        return;
    m_page = page;
    emit pageChanged();
}

// _PagePosition.applyViewportDimension: another width keeps the page. The target lays out its
// content for it when it is polished, and may move it before.
void PageScroller::keepPage()
{
    if (!qIsNaN(m_keptPage))
        return;
    m_keptPage = m_page;
    if (m_activity == Activity::Ballistic || m_activity == Activity::Driven) {
        m_keptPage = std::round(m_drive.to);
        setActivity(Activity::Idle);
    }
    polish();
}

void PageScroller::updatePolish()
{
    if (qIsNaN(m_keptPage) || !m_target)
        return;
    const double page = m_keptPage;
    m_keptPage = qQNaN();
    write(minExtent() + page * pageWidth());
    readPage();
}

void PageScroller::write(double pixels)
{
    if (!m_target)
        return;
    // the list builds its pages ahead on the side they move to: the spring's velocity, the
    // direction of a drag or a tap's move (PlatformScroller::setPixels)
    if (m_activity == Activity::Ballistic && m_spring)
        setFlickableVelocity(m_target, Qt::Horizontal, m_spring->dx(m_lastT));
    else if (moving() && pixels != this->pixels())
        setFlickableVelocity(m_target, Qt::Horizontal,
                             pixels > this->pixels() ? kDirectionOnlyVelocity : -kDirectionOnlyVelocity);
    m_target->setProperty("contentX", pixels);
}

double PageScroller::moveTo(double to)
{
    const double rest = clampingBoundaryConditions(pixels(), minExtent(), maxExtent(), to);
    write(to - rest);
    return rest;
}

void PageScroller::setActivity(Activity activity)
{
    const bool wasDragging = dragging(), wasMoving = moving();
    if (activity == Activity::Idle && wasMoving)
        setFlickableVelocity(m_target, Qt::Horizontal, 0.0); // the pages at rest (see write)
    m_activity = activity;
    if (activity != Activity::Drag)
        m_drag.reset();
    if (activity == Activity::Idle || activity == Activity::Drag)
        FrameClock::instance()->unsubscribe(this);
    if (wasDragging != dragging())
        emit draggingChanged();
    if (wasMoving != moving())
        emit movingChanged(); // last, as it may delete this item
}

// ---------------------------------------------------------------- gesture arena

bool PageScroller::competesAt(QPointF scenePos, bool mouse) const
{
    if (!m_target || maxExtent() <= minExtent()
        || !m_target->contains(m_target->mapFromScene(scenePos))
        || PlatformScroller::hasSidewaysList(m_target, scenePos, mouse)) {
        return false;
    }
    // what lies around the pages and wins a tie with them: the back swipe
    for (const QQuickItem *item = parentItem(); item; item = item->parentItem()) {
        const auto *rival = qobject_cast<const PressRival *>(item);
        if (rival && !qobject_cast<const PageScroller *>(item) && rival->mayTakePressAt(scenePos))
            return false;
    }
    return true;
}

// Flutter's pages ignore pointers until their spring or animateToPage is done
// (BallisticScrollActivity and DrivenScrollActivity.shouldIgnorePointer,
// widgets/scroll_activity.dart:660, 791). At a device pixel ratio of 3 a swipe's spring is done
// about 800 ms after the lift, while the last 120 ms of it move the pages less than 1 lp; a tap
// there only held the pages, which then set out again. Here the page they go to takes a finger
// as soon as the way is decided, as the page below a back swipe's decided pop does
// (PageNavigator). What lies on the page they leave still does not.
bool PageScroller::onDecidedPage(QPointF scenePos) const
{
    const double width = pageWidth();
    if (!m_target || width <= 0
        || (m_activity != Activity::Ballistic && m_activity != Activity::Driven)) {
        return false;
    }
    // the position of the finger in the pages, from the first one
    const double at = pixels() - minExtent() + m_target->mapFromScene(scenePos).x();
    return std::floor(at / width) == std::round(m_drive.to);
}

bool PageScroller::mayTakePressAt(QPointF scenePos) const
{
    return competesAt(scenePos, false);
}

bool PageScroller::press(QPointF scenePos, double timestamp, int id, bool mouse)
{
    // One at a time. A press that a PlatformScroller held back and sends again is an old one: the
    // pages may have started to move since it came.
    if (m_touch.state == Touch::Dragging || PlatformScroller::replaying())
        return false;
    m_touch = Touch();
    m_touch.state = competesAt(scenePos, mouse) ? Touch::Possible : Touch::Left;
    m_touch.id = id;
    m_touch.mouse = mouse;
    m_touch.lastScene = scenePos;
    m_touch.lastTimestamp = timestamp;
    if (m_touch.state == Touch::Left)
        return false;
    m_pan = Pan(); // a trackpad's gesture still running is left
    m_fastRate = false;
    m_tracker.reset();
    m_tracker.addPosition(timestamp, scenePos.y(), scenePos.x());
    m_plainTracker.reset();
    m_plainTracker.addPosition(timestamp, scenePos.y(), scenePos.x());
    // What is in moving pages ignores pointers (ScrollActivity.shouldIgnorePointer), so the
    // drag is alone in the arena. Not on the page they go to once that is decided (deliberate
    // deviation, onDecidedPage()): there the finger competes as on resting pages.
    if (!moving() || onDecidedPage(scenePos))
        return false;
    return takeTouch(timestamp);
}

bool PageScroller::move(QPointF scenePos, double timestamp, const QObject *grabber)
{
    if (m_touch.state != Touch::Possible && m_touch.state != Touch::Dragging)
        return false;
    const QPointF delta = scenePos - m_touch.lastScene;
    m_touch.lastScene = scenePos;
    m_touch.lastTimestamp = timestamp;
    m_tracker.addPosition(timestamp, scenePos.y(), scenePos.x());
    m_plainTracker.addPosition(timestamp, scenePos.y(), scenePos.x());
    if (m_touch.state == Touch::Dragging) {
        update(delta.x(), timestamp);
        return false;
    }
    if (keepsGrab(grabber)) {
        m_touch.state = Touch::Left;
        return false;
    }
    m_touch.pendingX += delta.x();
    m_touch.pendingY += delta.y();
    // a list without pressThrough gets the move after this item; the others have the grab
    const auto *list = qobject_cast<const PlatformScroller *>(grabber);
    if (std::abs(m_touch.pendingY) > kTouchSlop && list && list->acceptsUserOffset()) {
        m_touch.state = Touch::Left;
        return false;
    }
    if (std::abs(m_touch.pendingX) <= kTouchSlop)
        return false;
    return takeTouch(timestamp); // DragStartBehavior.start: the travel so far is dropped
}

void PageScroller::release(double timestamp)
{
    const Touch::State state = m_touch.state;
    m_touch.state = Touch::None;
    if (state != Touch::Dragging)
        return;
    setKeepTouchGrab(false);
    setKeepMouseGrab(false);
    endDrag(timestamp);
}

// a canceled drag ends like a lifted one
void PageScroller::cancel()
{
    release(m_touch.lastTimestamp);
}

bool PageScroller::takeTouch(double timestamp)
{
    m_touch.state = Touch::Dragging;
    setKeepTouchGrab(true);
    setKeepMouseGrab(true);
    startDrag(timestamp);
    return true;
}

void PageScroller::startDrag(double timestamp)
{
    const double velocity = m_activity == Activity::Ballistic && m_spring ? m_spring->dx(m_lastT)
                                                                          : 0.0;
    const bool clamp = clamping();
    m_drag.emplace(timestamp, clamp ? 0.0 : carriedMomentum(velocity), !clamp);
    setActivity(Activity::Drag);
}

void PageScroller::update(double dx, double timestamp)
{
    const double offset = m_drag ? m_drag->update(dx, timestamp) : 0.0;
    if (offset == 0.0)
        return;
    FrameLog::note(FrameLog::Drag);
    moveTo(pixels() - offset);
}

void PageScroller::endDrag(double timestamp)
{
    const bool clamp = clamping();
    const VelocityEstimate estimate = clamp ? m_plainTracker.estimate(timestamp)
                                            : m_tracker.estimate(timestamp);
    const double finger = verticalFlingVelocity(
            estimate, clamp ? kMinFlingVelocity : kBouncingMinFlingVelocity);
    goBallistic(m_drag ? m_drag->endVelocity(-finger) : 0.0);
}

// ---------------------------------------------------------------- Qt events

// from the global position, like PlatformScroller: the same as scenePosition() when Qt
// delivers, and also right for events a test sends to the window itself
QPointF PageScroller::scenePosition(const QEventPoint &point, double *timestamp) const
{
    QPointF position = mapToScene(mapFromGlobal(point.globalPosition()));
    *timestamp = double(point.timestamp());
    if (const auto exact = TouchPrecision::instance()->find(point, window())) {
        position += exact->offset;
        *timestamp = exact->timestamp;
    }
    return position;
}

// true when the drag wins with this event
bool PageScroller::filterPoint(QPointerEvent *event, const QEventPoint &point, bool mouse)
{
    double timestamp = 0;
    const QPointF position = scenePosition(point, &timestamp);
    bool won = false;
    if (mouse && !PlatformScroller::dragsContent(event)) {
        // only what is in moving pages does not get the press, but on the decided page
        if (point.state() != QEventPoint::Pressed || !moving() || onDecidedPage(position)
            || !competesAt(position, true))
            return false;
        event->setExclusiveGrabber(point, this);
        event->accept();
        return true;
    }
    if (point.state() == QEventPoint::Pressed) {
        won = press(position, timestamp, point.id(), mouse);
    } else if (m_touch.state == Touch::None || m_touch.mouse != mouse
               || m_touch.id != point.id()) {
        return false;
    } else if (point.state() == QEventPoint::Updated) {
        won = move(position, timestamp, event->exclusiveGrabber(point));
    } else if (point.state() == QEventPoint::Released) {
        release(timestamp);
    }
    if (won) {
        event->setExclusiveGrabber(point, this); // what had the touch loses it
        event->accept();
    }
    return won;
}

// Called for the pointer events of every item in the pages before the item gets them
bool PageScroller::childMouseEventFilter(QQuickItem *item, QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd: {
        auto *touch = static_cast<QTouchEvent *>(event);
        for (const QEventPoint &point : touch->points()) {
            if (filterPoint(touch, point, false))
                return true;
        }
        return false;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        // made from a touch, which came through here itself
        if (mouse->pointingDevice()->type() == QInputDevice::DeviceType::TouchScreen)
            return false;
        if (event->type() != QEvent::MouseMove && mouse->button() != Qt::LeftButton)
            return false;
        return filterPoint(mouse, mouse->points().first(), true);
    }
    default:
        return QQuickItem::childMouseEventFilter(item, event);
    }
}

// the rest of a touch the drag won, or a touch that nothing in the pages took
void PageScroller::touchEvent(QTouchEvent *event)
{
    if (event->type() == QEvent::TouchCancel) {
        cancel();
        return;
    }
    bool followed = false;
    const QList<QEventPoint> points = event->points();
    for (const QEventPoint &point : points) {
        filterPoint(event, point, false);
        followed = followed
                || (m_touch.id == point.id() && !m_touch.mouse && m_touch.state != Touch::Left);
    }
    event->setAccepted(followed);
}

void PageScroller::touchUngrabEvent()
{
    if (!m_touch.mouse && m_touch.state == Touch::Dragging)
        cancel();
}

void PageScroller::mousePressEvent(QMouseEvent *event)
{
    const QEventPoint &point = event->points().first();
    filterPoint(event, point, true);
    if (PlatformScroller::dragsContent(event)) {
        event->setAccepted(m_touch.mouse && (m_touch.state == Touch::Possible
                                             || m_touch.state == Touch::Dragging));
        return;
    }
    // the pages keep it from what lies below them, dragged or not
    double timestamp = 0;
    event->setAccepted(competesAt(scenePosition(point, &timestamp), true));
}

void PageScroller::mouseMoveEvent(QMouseEvent *event)
{
    filterPoint(event, event->points().first(), true);
}

void PageScroller::mouseReleaseEvent(QMouseEvent *event)
{
    filterPoint(event, event->points().first(), true);
}

void PageScroller::mouseUngrabEvent()
{
    if (m_touch.mouse && m_touch.state == Touch::Dragging)
        cancel();
}

// PlatformScroller lets the events of a gesture through until the list in the page has won it
void PageScroller::wheelEvent(QWheelEvent *event)
{
    const double timestamp = double(event->timestamp());
    switch (event->phase()) {
    case Qt::ScrollBegin:
        trackpadBegin(event);
        break;
    case Qt::ScrollUpdate:
        trackpadUpdate(event->pixelDelta(), timestamp);
        break;
    case Qt::ScrollMomentum: // dropped: the pages move on by themselves
        if (m_pan.state == Pan::Dragging && !m_pan.moved && m_pan.held)
            goOn();
        else if (m_pan.state == Pan::Dragging)
            trackpadEnd(timestamp);
        break;
    case Qt::ScrollEnd: {
        const bool taken = m_pan.state == Pan::Dragging || m_pan.state == Pan::Lifted;
        if (m_pan.state == Pan::Dragging)
            trackpadEnd(timestamp);
        m_pan = Pan();
        event->setAccepted(taken);
        return;
    }
    case Qt::NoScrollPhase: // a mouse wheel
        event->ignore();
        return;
    }
    event->setAccepted(m_pan.state == Pan::Dragging || m_pan.state == Pan::Lifted);
}

void PageScroller::trackpadBegin(const QWheelEvent *event)
{
    m_pan = Pan();
    if (m_touch.state == Touch::Dragging || !competesAt(event->scenePosition(), false))
        return;
    const double timestamp = double(event->timestamp());
    m_pan.state = Pan::Possible;
    m_panTracker.reset();
    m_panTracker.addPosition(timestamp, 0.0, 0.0);
    m_plainTracker.reset();
    m_plainTracker.addPosition(timestamp, 0.0, 0.0);
    if (!moving())
        return;
    if (m_activity == Activity::Ballistic) {
        m_pan.held = m_spring;
        m_pan.heldStart = m_startFrame;
    }
    m_pan.state = Pan::Dragging;
    m_fastRate = true;
    startDrag(timestamp);
}

void PageScroller::trackpadUpdate(QPointF delta, double timestamp)
{
    if (m_pan.state != Pan::Possible && m_pan.state != Pan::Dragging)
        return;
    m_pan.moved = true;
    m_pan.x += delta.x();
    m_panTracker.addPosition(timestamp, 0.0, m_pan.x);
    m_plainTracker.addPosition(timestamp, 0.0, m_pan.x);
    if (m_pan.state == Pan::Dragging) {
        update(delta.x(), timestamp);
        return;
    }
    if (std::abs(m_pan.x) <= kTouchSlop)
        return;
    m_pan.state = Pan::Dragging;
    m_fastRate = true;
    startDrag(timestamp);
}

// the begin was the start of the momentum, not a finger: what it held goes on
void PageScroller::goOn()
{
    const double startFrame = m_pan.heldStart;
    m_spring = m_pan.held;
    m_pan = Pan();
    m_pan.state = Pan::Lifted;
    start(Activity::Ballistic);
    m_startFrame = startFrame;
}

void PageScroller::trackpadEnd(double timestamp)
{
    m_pan = Pan();
    m_pan.state = Pan::Lifted;
    const bool clamp = clamping();
    const double finger = verticalFlingVelocity(
            clamp ? m_plainTracker.estimate(timestamp) : m_panTracker.estimate(timestamp),
            clamp ? kMinFlingVelocity : kBouncingMinFlingVelocity,
            clamp ? kMaxFlingVelocity : kMaxFlingVelocityFast);
    goBallistic(m_drag ? m_drag->endVelocity(-finger) : 0.0);
}

// ---------------------------------------------------------------- moving on

// PageScrollPhysics.createBallisticSimulation (page_view.dart:600-622)
void PageScroller::goBallistic(double velocity)
{
    const double p = pixels(), lo = minExtent(), hi = maxExtent(), width = pageWidth();
    const Tolerance tolerance = toleranceFor(devicePixelRatio());
    double target = p;
    if (width > 0 && !(velocity <= 0.0 && p <= lo) && !(velocity >= 0.0 && p >= hi)) {
        double page = (p - lo) / width;
        if (velocity < -tolerance.velocity)
            page -= 0.5;
        else if (velocity > tolerance.velocity)
            page += 0.5;
        target = lo + std::round(page) * width;
    }
    if (target == p) {
        const QPointer<PageScroller> self(this);
        setActivity(Activity::Idle);
        if (self)
            emit settled(qRound(m_page));
        return;
    }
    m_spring.emplace(m_fastRate ? kFastSpring : kDefaultSpring, p, target, velocity);
    m_spring->tolerance = tolerance;
    m_drive.to = (target - lo) / width;
    start(Activity::Ballistic);
}

void PageScroller::goTo(int page, int duration)
{
    if (!m_target || pageWidth() <= 0)
        return;
    if (m_touch.state != Touch::None) {
        m_touch.state = Touch::Left;
        setKeepTouchGrab(false);
        setKeepMouseGrab(false);
    }
    m_pan = Pan();
    m_drive = { m_page, double(page), double(duration) };
    if (duration > 0 && m_page != page) {
        start(Activity::Driven);
        return;
    }
    const QPointer<PageScroller> self(this);
    setActivity(Activity::Idle);
    if (!self)
        return;
    write(minExtent() + page * pageWidth());
    emit settled(page);
}

void PageScroller::start(Activity activity)
{
    // started inside a frame (another clock consumer): the Ticker takes that frame's time
    FrameClock *clock = FrameClock::instance();
    m_startFrame = !m_testMode && clock->inFrame() ? clock->frameTime() : qQNaN();
    m_lastT = 0;
    ++m_serial;
    if (!m_testMode)
        clock->subscribe(this, [this](double t) { frameTick(t); });
    setActivity(activity); // last: what hears of it may start something else, or delete this item
}

void PageScroller::frameTick(double frameTime)
{
    if (m_activity != Activity::Ballistic && m_activity != Activity::Driven)
        return;
    if (qIsNaN(m_startFrame))
        m_startFrame = m_testMode ? frameTime : FrameClock::startTime(frameTime, window());
    // Flutter's elapsed time is a Duration: whole microseconds
    m_lastT = std::round((frameTime - m_startFrame) * 1000.0) / 1e6;
    FrameLog::note(FrameLog::Settle);
    const int serial = m_serial;
    bool done;
    double to;
    if (m_activity == Activity::Ballistic) {
        done = m_spring->isDone(m_lastT);
        to = m_spring->x(m_lastT);
    } else {
        const double t = std::clamp(m_lastT * 1000.0 / m_drive.duration, 0.0, 1.0);
        done = t >= 1.0;
        const double eased = done ? 1.0 : t > 0.0 ? ease(t) : 0.0;
        const double page = m_drive.from + (m_drive.to - m_drive.from) * eased;
        to = minExtent() + page * pageWidth();
    }
    const double rest = moveTo(to);
    // whoever heard of the move may have started something else
    if (m_serial == serial && moving() && (done || rest != 0.0)) {
        const QPointer<PageScroller> self(this);
        setActivity(Activity::Idle);
        if (self)
            emit settled(qRound(m_page));
    }
}

} // namespace NativeExtras
