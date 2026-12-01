// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior,
// constants and formulas of Flutter 3.41.7's scroll gestures and gesture arena (drag start, slop,
// overscroll friction, fling) and of its Android scroll position (edges, stretch overscroll).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#include "platformscroller.h"

#include "frameclock.h"
#include "framelog.h"

#include <QLineF>
#include <QMatrix4x4>
#include <QOperatingSystemVersion>
#include <QQuickWindow>
#include <QTouchEvent>
#include <QWheelEvent>

namespace NativeExtras {

using namespace flutter;

// The stretch of the Clamping behavior as Flutter's StretchEffect draws it without shader
// filters (stretch_effect.dart:94-110): a scale along the scroll axis around an edge of the
// viewport. It is a transform of the target's content item, so `origin` is that edge in
// the content item's coordinates.
class StretchTransform : public QQuickTransform
{
public:
    using QQuickTransform::QQuickTransform;

    void set(double scale, double origin)
    {
        if (scale == m_scale && (scale == 1.0 || origin == m_origin))
            return;
        m_scale = scale;
        m_origin = origin;
        update();
    }

    void applyTo(QMatrix4x4 *matrix) const override
    {
        if (m_scale == 1.0)
            return;
        // the offset in double: the origin is a position in a long list, and a float product
        // of it would move the content by visible fractions of a pixel
        matrix->translate(0, float(m_origin * (1.0 - m_scale)));
        matrix->scale(1, float(m_scale));
    }

private:
    double m_scale = 1.0;
    double m_origin = 0.0;
};

PlatformScroller::PlatformScroller(QQuickItem *parent) : QQuickItem(parent)
{
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
}

PlatformScroller::~PlatformScroller()
{
    stopClock();
    FrameClock::instance()->unsubscribe(&m_stretchClock);
}

void PlatformScroller::startClock()
{
    if (!FrameClock::instance()->isSubscribed(this))
        FrameClock::instance()->subscribe(this, [this](double t) { frameTick(t); });
}

void PlatformScroller::stopClock()
{
    FrameClock::instance()->unsubscribe(this);
}

void PlatformScroller::setContentIgnored(bool ignored)
{
    if (ignored == m_contentIgnored)
        return;
    m_contentIgnored = ignored;
    emit contentIgnoredChanged();
}

void PlatformScroller::setHitShift(qreal shift)
{
    if (shift == m_hitShift)
        return;
    m_hitShift = shift;
    if (m_target)
        setX(shift);
    emit hitShiftChanged();
}

void PlatformScroller::setEdgeGesture(bool enabled, qreal width, QQuickItem *reference)
{
    if (enabled == m_edgeEnabled && width == m_edgeWidth && reference == m_edgeReference)
        return;
    m_edgeEnabled = enabled;
    m_edgeWidth = width;
    m_edgeReference = reference;
    // Qt Quick skips a subtree for a touch outside an item whose event handling children
    // all lie within its bounds (QQuickItemPrivate::effectivelyClipsEventHandlingChildren).
    // An empty child that accepts touches (and ignores them) and reaches far to the left
    // keeps the ancestors open for the strip; contains() decides.
    if (enabled && reference && !m_edgeCatcher) {
        m_edgeCatcher = new QQuickItem(this);
        m_edgeCatcher->setPosition(QPointF(-1e5, 0));
        m_edgeCatcher->setSize(QSizeF(1e5, 1));
        m_edgeCatcher->setAcceptTouchEvents(true);
    }
    if (m_edgeCatcher)
        m_edgeCatcher->setVisible(enabled && reference);
    emit edgeGestureChanged();
}

// pos in this item's coordinates; the strip spans the reference's height
bool PlatformScroller::inEdgeStrip(QPointF pos) const
{
    if (!m_edgeEnabled)
        return false;
    if (!m_edgeReference)
        return pos.x() < m_edgeWidth;
    const QPointF p = mapToItem(m_edgeReference, pos);
    return p.x() < m_edgeWidth && p.y() >= 0 && p.y() < m_edgeReference->height();
}

// Qt Quick hit-tests items outside their parents' bounds unless a parent clips, so the
// strip gets its touches even where the page has not slid in yet
bool PlatformScroller::contains(const QPointF &point) const
{
    return QQuickItem::contains(point) || (m_edgeReference && inEdgeStrip(point) && point.x() < 0);
}

void PlatformScroller::cancelTouch()
{
    if (m_touch.state == Touch::None)
        return;
    pointerCancel(m_touch.lastTimestamp);
    m_touch.state = Touch::None;
    setKeepTouchGrab(false);
    setKeepMouseGrab(false);
    ungrabTouchPoints();
    ungrabMouse();
}

void PlatformScroller::setTarget(QQuickItem *target)
{
    if (target == m_target)
        return;
    if (m_target) {
        disconnect(m_target, nullptr, this, nullptr);
        if (m_content)
            disconnect(m_content, nullptr, this, nullptr);
    }
    resetStretch(); // its transform belongs to the old target's content
    m_target = target;
    m_content = nullptr;
    if (target) {
        const QMetaObject *mo = target->metaObject();
        const auto prop = [mo](const char *name) { return mo->property(mo->indexOfProperty(name)); };
        m_contentY = prop("contentY");
        m_originY = prop("originY");
        m_contentHeight = prop("contentHeight");
        m_topMargin = prop("topMargin");
        m_bottomMargin = prop("bottomMargin");
        m_hasMargins = m_topMargin.isValid() && m_bottomMargin.isValid();
        if (!m_contentY.isValid() || !m_originY.isValid() || !m_contentHeight.isValid())
            qWarning("PlatformScroller: target is not a Flickable");
        m_content = target->property("contentItem").value<QQuickItem *>();
        target->setProperty("interactive", false);
        // a layer over the content, not inside it
        setParentItem(target);
        setPosition(QPointF(m_hitShift, 0));
        setZ(1);
        connect(target, &QQuickItem::widthChanged, this, &PlatformScroller::syncSize);
        connect(target, &QQuickItem::heightChanged, this, &PlatformScroller::syncSize);
        syncSize();
        const QMetaObject &me = staticMetaObject;
        const QMetaMethod dims = me.method(me.indexOfSlot("onDimensionsChanged()"));
        for (const QMetaProperty &p : { m_contentHeight, m_bottomMargin })
            if (p.hasNotifySignal())
                connect(target, p.notifySignal(), this, dims);
        connect(target, &QQuickItem::heightChanged, this, &PlatformScroller::onDimensionsChanged);
        if (m_hasMargins && m_topMargin.hasNotifySignal() && m_contentY.hasNotifySignal()) {
            m_lastTopMargin = m_topMargin.read(target).toDouble();
            m_lastContentY = pixels();
            connect(target, m_contentY.notifySignal(), this, me.method(me.indexOfSlot("onContentYChanged()")));
            connect(target, m_topMargin.notifySignal(), this, me.method(me.indexOfSlot("onTopMarginChanged()")));
        }
    }
    emit targetChanged();
}

void PlatformScroller::syncSize()
{
    if (m_target)
        setSize(m_target->size());
}

// The top margin (bar insets) is part of the scrolled content in Flutter's terms (padding):
// keep the position relative to the content start, e.g. the top stays the top when the
// native bars report their insets after start.
void PlatformScroller::onContentYChanged()
{
    // a move from Flickable's own clamp to the new margin does not count
    if (m_topMargin.read(m_target).toDouble() == m_lastTopMargin)
        m_lastContentY = pixels();
}

void PlatformScroller::onTopMarginChanged()
{
    const double top = m_topMargin.read(m_target).toDouble();
    const double shift = top - m_lastTopMargin;
    m_lastTopMargin = top;
    if (shift != 0.0)
        setPixels(m_lastContentY - shift);
    m_lastContentY = pixels();
    onDimensionsChanged();
}

// IdleScrollActivity.applyNewDimensions: goBallistic(0), which springs back if out of range
void PlatformScroller::onDimensionsChanged()
{
    if (m_activity == Activity::Idle && !m_testMode && outOfRange(pixels(), minExtent(), maxExtent()))
        goBallistic(0.0);
}

// ---------------------------------------------------------------- scroll position

double PlatformScroller::pixels() const
{
    return m_target ? m_contentY.read(m_target).toDouble() : 0.0;
}

void PlatformScroller::setPixels(double pixels)
{
    if (m_target && pixels != this->pixels())
        m_contentY.write(m_target, pixels);
}

// contentY at the top and at the bottom of the content, margins included
double PlatformScroller::minExtent() const
{
    if (!m_target)
        return 0.0;
    return m_originY.read(m_target).toDouble() - (m_hasMargins ? m_topMargin.read(m_target).toDouble() : 0.0);
}

double PlatformScroller::maxExtent() const
{
    if (!m_target)
        return 0.0;
    const double end = m_originY.read(m_target).toDouble() + m_contentHeight.read(m_target).toDouble()
        + (m_hasMargins ? m_bottomMargin.read(m_target).toDouble() : 0.0) - viewport();
    return std::max(minExtent(), end); // short content: max = min, it still bounces
}

double PlatformScroller::viewport() const
{
    return m_target ? m_target->height() : 0.0;
}

double PlatformScroller::devicePixelRatio() const
{
    if (m_testMode && m_testDpr > 0)
        return m_testDpr;
    return window() ? window()->effectiveDevicePixelRatio() : 1.0;
}

// ---------------------------------------------------------------- physics

bool PlatformScroller::clamping() const
{
    if (m_physics != Platform)
        return m_physics == Clamping;
    return QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Android;
}

void PlatformScroller::setPhysics(Physics physics)
{
    if (physics == m_physics)
        return;
    const bool wasClamping = clamping();
    m_physics = physics;
    if (wasClamping != clamping()) {
        if (wasClamping)
            resetStretch();
        // like a ScrollPosition whose physics change (ScrollActivity.resetActivity): a fling
        // goes on with its velocity under the new rules, and a position they do not allow
        // is brought back
        if (m_activity == Activity::Ballistic && m_sim)
            goBallistic(m_sim->dx(m_simLastT));
        else
            onDimensionsChanged();
    }
    emit physicsChanged();
}

// ScrollPosition.setPixels (scroll_position.dart:366-400) with the notifications the
// StretchingOverscrollIndicator listens to, in Flutter's order: the update, then the
// overscroll
double PlatformScroller::clampedMove(double value, double velocity, bool drag)
{
    const double p = pixels();
    if (value == p)
        return 0.0;
    double overscroll = clampingBoundaryConditions(p, minExtent(), maxExtent(), value);
    if (value - overscroll != p) {
        setPixels(value - overscroll);
        m_stretch.scrollUpdated();
    }
    if (std::abs(overscroll) > kPrecisionErrorTolerance)
        m_stretch.overscrolled(overscroll, velocity, drag, viewport());
    else
        overscroll = 0.0;
    syncStretch();
    return overscroll;
}

void PlatformScroller::syncStretch()
{
    if (m_stretch.animationSerial() != m_stretchSerial) {
        m_stretchSerial = m_stretch.animationSerial();
        // a Ticker started inside a frame takes that frame's time stamp, else the next one's
        m_stretchStart = m_tickFrame;
        if (qIsNaN(m_stretchStart) && !m_testMode && FrameClock::instance()->inFrame())
            m_stretchStart = FrameClock::instance()->frameTime();
    }
    FrameClock *clock = FrameClock::instance();
    if (!m_stretch.animating())
        clock->unsubscribe(&m_stretchClock);
    else if (!m_testMode && !clock->isSubscribed(&m_stretchClock))
        clock->subscribe(&m_stretchClock, [this](double t) { stretchTick(t); });
    applyStretch();
}

void PlatformScroller::stretchTick(double frameTime)
{
    if (!m_stretch.animating()) {
        FrameClock::instance()->unsubscribe(&m_stretchClock);
        return;
    }
    if (qIsNaN(m_stretchStart))
        m_stretchStart = frameTime;
    // Flutter's elapsed time is a Duration: whole microseconds
    const double elapsedUs = std::round((frameTime - m_stretchStart) * 1000.0);
    FrameLog::note(FrameLog::Fling);
    m_stretch.tick(elapsedUs / 1e6);
    syncStretch();
    if (m_stretchLog)
        m_stretchLog(elapsedUs / 1000.0, m_stretch.overscroll());
}

void PlatformScroller::applyStretch()
{
    const StretchScale stretch = stretchScale(m_stretch.overscroll());
    if (!m_content || (!m_stretchTransform && stretch.scale == 1.0))
        return;
    if (!m_stretchTransform) {
        m_stretchTransform = new StretchTransform(this);
        m_stretchTransform->appendToItem(m_content);
        // the viewport's edge moves through the content while the stretch recedes
        connect(m_content, &QQuickItem::yChanged, this, &PlatformScroller::applyStretch,
                Qt::UniqueConnection);
    }
    const double top = -m_content->y();
    m_stretchTransform->set(stretch.scale, stretch.fromLeadingEdge ? top : top + viewport());
}

// no stretch and no transform on the content
void PlatformScroller::resetStretch()
{
    m_stretch = StretchController();
    m_stretchSerial = 0;
    m_stretchStart = qQNaN();
    m_dragEndVelocity = 0.0;
    FrameClock::instance()->unsubscribe(&m_stretchClock);
    delete m_stretchTransform;
    m_stretchTransform = nullptr;
}

// ---------------------------------------------------------------- activities

void PlatformScroller::setActivity(Activity activity, bool ignorePointer)
{
    const bool wasScrolling = scrolling();
    const bool wasDrag = m_activity == Activity::Drag;
    m_activity = activity;
    m_ignorePointer = ignorePointer;
    if (activity != Activity::Ballistic) {
        m_sim.reset();
        stopClock();
    }
    if (activity != Activity::Drag)
        m_drag.reset();
    if (wasScrolling != scrolling())
        emit scrollingChanged();
    // ScrollPosition.beginActivity: leaving a scrolling activity for one that is not sends
    // a ScrollEndNotification; only a drag's carries the finger's velocity
    if (clamping() && wasScrolling && !scrolling()) {
        m_stretch.scrollEnded(wasDrag ? m_dragEndVelocity : 0.0);
        syncStretch();
    }
    m_dragEndVelocity = 0.0;
}

// ScrollPositionWithSingleContext.hold: stop where we are, remember the fling's velocity
void PlatformScroller::hold()
{
    const double velocity = m_activity == Activity::Ballistic && m_sim ? m_sim->dx(m_simLastT) : 0.0;
    setActivity(Activity::Hold, false);
    m_heldVelocity = velocity;
}

// the vertical drag recognizer won: ScrollPositionWithSingleContext.drag
void PlatformScroller::startDrag(double timestamp)
{
    // ClampingScrollPhysics carries no momentum and has no start threshold
    const bool clamp = clamping();
    const double carried = clamp ? 0.0 : carriedMomentum(m_heldVelocity);
    m_heldVelocity = 0.0;
    m_touch.state = Touch::Dragging;
    m_touch.tap = m_touch.edge = false;
    setActivity(Activity::Drag, true); // touch drags ignore pointers (scroll_activity.dart:538)
    m_drag.emplace(timestamp, carried, !clamp);
    setKeepTouchGrab(true);
    setKeepMouseGrab(true);
}

void PlatformScroller::endDrag(double timestamp)
{
    // DragGestureRecognizer._checkEnd, then ScrollDragController.end
    const bool clamp = clamping();
    const VelocityEstimate estimate = clamp ? m_plainTracker.estimate(timestamp)
                                            : m_tracker.estimate(timestamp);
    const double fingerVelocity = verticalFlingVelocity(
            estimate, clamp ? kMinFlingVelocity : kBouncingMinFlingVelocity);
    const double velocity = m_drag ? m_drag->endVelocity(-fingerVelocity) : 0.0;
    m_dragEndVelocity = fingerVelocity;
    m_touch.state = Touch::None;
    setKeepTouchGrab(false);
    setKeepMouseGrab(false);
    goBallistic(velocity);
}

void PlatformScroller::goBallistic(double velocity, double startFrame)
{
    const double p = pixels(), lo = minExtent(), hi = maxExtent();
    // ScrollPosition.shouldIgnorePointer at this moment becomes the fling's flag
    const bool ignore = !outOfRange(p, lo, hi) && m_ignorePointer;
    std::optional<BallisticSimulation> sim;
    if (clamping())
        sim = createClampingBallisticSimulation(p, lo, hi, velocity, devicePixelRatio());
    else if (const auto bouncing
             = createBallisticSimulation(p, lo, hi, velocity, devicePixelRatio()))
        sim = *bouncing;
    if (!sim) {
        setActivity(Activity::Idle, false);
        return;
    }
    setActivity(Activity::Ballistic, ignore);
    m_sim = std::move(sim);
    // started inside a frame (another clock consumer): the Ticker takes that frame's time
    if (qIsNaN(startFrame) && !m_testMode && FrameClock::instance()->inFrame())
        startFrame = FrameClock::instance()->frameTime();
    m_simStart = startFrame;
    m_simLastT = 0.0;
    if (!m_testMode)
        startClock();
}

// BallisticScrollActivity driven by AnimationController._tick: t is the time since the
// first frame; when done, goBallistic(0) starts a spring if still out of range
void PlatformScroller::frameTick(double frameTime)
{
    if (m_activity != Activity::Ballistic || !m_sim) {
        stopClock();
        return;
    }
    if (qIsNaN(m_simStart))
        m_simStart = frameTime;
    // Flutter's elapsed time is a Duration: whole microseconds
    const double elapsedUs = std::round((frameTime - m_simStart) * 1000.0);
    const double t = elapsedUs / 1e6;
    m_simLastT = t;
    FrameLog::note(FrameLog::Fling);
    if (clamping()) {
        // BallisticScrollActivity._tick under ClampingScrollPhysics: an edge takes the rest
        // of the move and ends the fling (applyMoveTo), and the stretch absorbs the
        // velocity, which AnimationController reports as 0 in the frame the simulation is
        // done (animation_controller.dart:401-408)
        const bool done = m_sim->isDone(t);
        m_tickFrame = frameTime;
        const double overscroll = clampedMove(m_sim->x(t), done ? 0.0 : m_sim->dx(t), false);
        if (m_frameLog)
            m_frameLog(elapsedUs / 1000.0, pixels());
        if (overscroll != 0.0)
            setActivity(Activity::Idle, false);
        else if (done)
            goBallistic(0.0, frameTime);
        m_tickFrame = qQNaN();
        return;
    }
    setPixels(m_sim->x(t));
    if (m_frameLog)
        m_frameLog(elapsedUs / 1000.0, pixels());
    if (m_sim->isDone(t))
        goBallistic(0.0, frameTime); // started inside this frame: Ticker takes its time stamp
}

// ---------------------------------------------------------------- gesture arena

void PlatformScroller::addSample(QPointF scene, double timestamp)
{
    if (m_touch.samples.size() >= 64)
        m_touch.samples.removeFirst();
    m_touch.samples.append(QVariantMap { { "t", timestamp }, { "x", scene.x() }, { "y", scene.y() } });
}

bool PlatformScroller::pointerDown(QPointF pos, double timestamp)
{
    if (!m_target || m_touch.state != Touch::None)
        return false; // one finger at a time
    const bool inStrip = inEdgeStrip(pos);
    // the route ignores pointers: only the edge strip, which then is alone in the arena
    if (m_contentIgnored && !inStrip)
        return false;
    m_touch = Touch();
    m_touch.state = Touch::Possible;
    m_touch.down = pos;
    m_touch.lastTimestamp = timestamp;
    const QPointF scene = mapToScene(pos);
    m_touch.downScene = m_touch.lastScene = scene;
    addSample(scene, timestamp);
    if (inStrip && !QQuickItem::contains(pos)) {
        // the strip outside the page (a page still sliding in): the scrollable and its
        // rows are not under the finger, so no hold and no tap; the edge drag waits for
        // the slop, so a tap at the edge does not stop the push
        m_touch.stripOnly = true;
        m_touch.edge = true;
        return true;
    }
    if (m_contentIgnored) {
        // accepted at touch down, nothing to drop; the scrollable never saw the touch, so a
        // running fling goes on
        startEdgeDrag(scene, timestamp);
        return true;
    }
    // hit test: a tappable child joins the arena unless the content ignores pointers
    if (m_tapEnabled && !m_ignorePointer && m_content) {
        const QPointF c = mapToItem(m_content, pos);
        m_touch.tap = m_content->childAt(c.x(), c.y()) != nullptr;
    }
    m_touch.edge = inStrip;
    m_tracker.reset();
    m_tracker.addPosition(timestamp, pos.x(), pos.y());
    m_plainTracker.reset();
    m_plainTracker.addPosition(timestamp, pos.x(), pos.y());
    hold(); // onDown comes before the arena decides
    // alone in the arena: accepted at once, nothing to drop
    if (!m_touch.tap && !m_touch.edge)
        startDrag(timestamp);
    return true;
}

void PlatformScroller::startEdgeDrag(QPointF scene, double timestamp)
{
    m_touch.tap = false;
    m_touch.state = Touch::Edge;
    setKeepTouchGrab(true);
    setKeepMouseGrab(true);
    emit edgeDraggingChanged();
    if (m_testMode)
        ++m_testEdgeStarts; // the physics test drives the arena only, no navigator
    else
        emit edgeDragStarted(scene.x(), scene.y(), timestamp);
}

void PlatformScroller::pointerMove(QPointF pos, double timestamp)
{
    if (m_touch.state == Touch::None || m_touch.state == Touch::Done)
        return;
    m_touch.lastTimestamp = timestamp;
    // window coordinates: the page itself moves during a back swipe or a push (Flutter's
    // recognizers measure in global coordinates too)
    const QPointF scene = mapToScene(pos);
    const QPointF delta = scene - m_touch.lastScene;
    m_touch.lastScene = scene;
    addSample(scene, timestamp);
    switch (m_touch.state) {
    case Touch::None:
    case Touch::Done:
        return;
    case Touch::Edge:
        if (!m_testMode)
            emit edgeDragUpdated(scene.x(), scene.y(), timestamp);
        return;
    case Touch::Dragging: {
        m_tracker.addPosition(timestamp, pos.x(), pos.y());
        m_plainTracker.addPosition(timestamp, pos.x(), pos.y());
        const double offset = m_drag ? m_drag->update(delta.y(), timestamp) : 0.0;
        if (offset != 0.0) {
            FrameLog::note(FrameLog::Drag);
            const double p = pixels();
            if (clamping()) { // applyPhysicsToUserOffset is the identity there
                clampedMove(p - offset, 0.0, true);
            } else {
                setPixels(p - applyPhysicsToUserOffset(p, minExtent(), maxExtent(), viewport(),
                                                       offset));
            }
        }
        return;
    }
    case Touch::Possible:
        break;
    }
    m_tracker.addPosition(timestamp, pos.x(), pos.y());
    m_plainTracker.addPosition(timestamp, pos.x(), pos.y());
    m_touch.pendingX += delta.x();
    m_touch.pendingY += delta.y();
    // the tap (deepest, so first) gives up beyond the slop, measured as a distance
    if (m_touch.tap && QLineF(m_touch.downScene, scene).length() > kTouchSlop)
        m_touch.tap = false;
    // horizontal edge drag: first in the arena, so it wins a tie with the vertical drag;
    // DragStartBehavior.start, the travel so far is dropped
    if (m_touch.edge && std::abs(m_touch.pendingX) > kTouchSlop) {
        if (!m_touch.stripOnly)
            rejectTouch();
        startEdgeDrag(scene, timestamp);
        return;
    }
    // outside the page nothing else can take it: the edge drag gives up when the vertical
    // travel passes the slop first, then the touch only runs out
    if (m_touch.stripOnly) {
        if (std::abs(m_touch.pendingY) > kTouchSlop)
            m_touch.edge = false;
        return;
    }
    // vertical drag: only the vertical travel counts; or it is the last one left
    if (std::abs(m_touch.pendingY) > kTouchSlop || (!m_touch.tap && !m_touch.edge))
        startDrag(timestamp); // DragStartBehavior.start: the travel so far is dropped
}

void PlatformScroller::pointerUp(QPointF pos, double timestamp)
{
    switch (m_touch.state) {
    case Touch::None:
    case Touch::Done:
        return;
    case Touch::Dragging:
        endDrag(timestamp); // the up position is not a sample (monodrag.dart:654-667)
        return;
    case Touch::Edge: {
        const QPointF scene = mapToScene(pos);
        m_touch.state = Touch::None;
        setKeepTouchGrab(false);
        setKeepMouseGrab(false);
        emit edgeDraggingChanged();
        if (!m_testMode)
            emit edgeDragEnded(scene.x(), scene.y(), timestamp);
        return;
    }
    case Touch::Possible:
        break;
    }
    // the scroll drag gives up (hold canceled); a tap still in the arena wins
    const bool tap = m_touch.tap;
    rejectTouch();
    m_touch.state = Touch::None;
    if (tap && m_content) {
        const QPointF c = mapToItem(m_content, m_touch.down);
        if (m_testMode)
            ++m_testTaps;
        else
            emit tapped(c.x(), c.y());
    }
}

void PlatformScroller::pointerCancel(double timestamp)
{
    switch (m_touch.state) {
    case Touch::None:
    case Touch::Done:
        return;
    case Touch::Dragging:
        endDrag(timestamp); // a canceled drag ends like a lifted one in Flutter
        return;
    case Touch::Edge:
        m_touch.state = Touch::None;
        setKeepTouchGrab(false);
        setKeepMouseGrab(false);
        emit edgeDraggingChanged();
        if (!m_testMode)
            emit edgeDragCanceled();
        return;
    case Touch::Possible:
        rejectTouch();
        m_touch.state = Touch::None;
        return;
    }
}

// the scroll recognizer leaves the arena: cancel the hold (scrollable.dart _handleDragCancel)
void PlatformScroller::rejectTouch()
{
    if (m_activity == Activity::Hold)
        goBallistic(0.0);
}

// ---------------------------------------------------------------- Qt events

void PlatformScroller::touchEvent(QTouchEvent *event)
{
    if (event->type() == QEvent::TouchCancel) {
        pointerCancel(m_touch.lastTimestamp);
        event->accept();
        return;
    }
    bool taken = m_touch.state != Touch::None;
    for (const QEventPoint &point : event->points()) {
        // from the global position: the same as position() when Qt delivers, and also
        // right for the test's synthetic events, whose position() Qt cannot set
        const QPointF pos = mapFromGlobal(point.globalPosition());
        if (m_touch.state == Touch::None) {
            if (point.state() == QEventPoint::Pressed && pointerDown(pos, point.timestamp())) {
                m_touch.id = point.id();
                taken = true;
            }
            continue;
        }
        if (point.id() != m_touch.id)
            continue;
        if (point.state() == QEventPoint::Updated)
            pointerMove(pos, point.timestamp());
        else if (point.state() == QEventPoint::Released)
            pointerUp(pos, point.timestamp());
    }
    // a touch the content ignores goes on to the items below (barrier, lower page)
    event->setAccepted(taken);
}

void PlatformScroller::touchUngrabEvent()
{
    pointerCancel(m_touch.lastTimestamp);
}

// the mouse drags like a finger (handy on macOS); trackpads send wheel events
void PlatformScroller::mousePressEvent(QMouseEvent *event)
{
    if (m_touch.state != Touch::None || !pointerDown(event->position(), event->timestamp())) {
        event->ignore();
        return;
    }
    m_touch.id = m_mouseTouchId;
    event->accept();
}

void PlatformScroller::mouseMoveEvent(QMouseEvent *event)
{
    if (m_touch.id == m_mouseTouchId)
        pointerMove(event->position(), event->timestamp());
}

void PlatformScroller::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_touch.id == m_mouseTouchId)
        pointerUp(event->position(), event->timestamp());
}

void PlatformScroller::mouseUngrabEvent()
{
    if (m_touch.id == m_mouseTouchId)
        pointerCancel(m_touch.lastTimestamp);
}

// wheel and trackpad: plain scrolling inside the range, no Flutter physics
void PlatformScroller::wheelEvent(QWheelEvent *event)
{
    if (m_touch.state != Touch::None || !m_target || m_contentIgnored) {
        event->ignore();
        return;
    }
    const double delta = !event->pixelDelta().isNull() ? event->pixelDelta().y()
                                                       : event->angleDelta().y() / 120.0 * 60.0;
    setActivity(Activity::Idle, false);
    FrameLog::note(FrameLog::Drag);
    setPixels(std::clamp(pixels() - delta, minExtent(), maxExtent()));
    event->accept();
}

} // namespace NativeExtras
