// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior,
// constants and formulas of Flutter 3.41.7's scroll gestures and gesture arena (drag start, slop,
// overscroll friction, fling), of its Android scroll position (edges, stretch overscroll) and
// of its trackpad scrolling on macOS (pan-zoom drags, the fast deceleration rate).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#include "platformscroller.h"

#include "editmenu_p.h"
#include "flickablevelocity_p.h"
#include "frameclock.h"
#include "framelog.h"
#include "pagescroller.h"
#include "pressrival_p.h"
#include "touchprecision_p.h"

#include <QCoreApplication>
#include <QLineF>
#include <QMatrix4x4>
#include <QOperatingSystemVersion>
#include <QQuickWindow>
#include <QTouchEvent>
#include <QWheelEvent>

#include <algorithm>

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

// pressThrough: a press sent to the window again after the press timeout. It goes past every
// PlatformScroller (none holds it, none copies it) to the content under it.
static bool s_replaying = false;

// pressThrough: an empty item below the target's content that takes a press the content
// did not take, so that it stops in the scrollable instead of going on to what lies below
// it (Flutter's Scrollable hit-tests as opaque). It then holds the grab and does nothing.
class PressCatcher : public QQuickItem
{
public:
    explicit PressCatcher(PlatformScroller *scroller) : m_scroller(scroller)
    {
        setParent(scroller);
        setAcceptTouchEvents(true);
        setAcceptedMouseButtons(Qt::LeftButton);
        setZ(-1);
    }

protected:
    void touchEvent(QTouchEvent *event) override
    {
        bool pressed = false;
        for (const QEventPoint &point : event->points())
            pressed = pressed || point.state() == QEventPoint::Pressed;
        event->setAccepted(!pressed || m_scroller->catchesPress());
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        event->setAccepted(m_scroller->catchesPress() || !PlatformScroller::dragsContent(event));
    }
    void mouseMoveEvent(QMouseEvent *event) override { event->accept(); }
    void mouseReleaseEvent(QMouseEvent *event) override { event->accept(); }

private:
    PlatformScroller *m_scroller;
};

PlatformScroller::PlatformScroller(QQuickItem *parent)
    : QQuickItem(parent), m_editMenu(std::make_unique<EditMenuWhileScrolling>())
{
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    TouchPrecision::instance()->start();
}

PlatformScroller::~PlatformScroller()
{
    stopClock();
    FrameClock::instance()->unsubscribe(&m_stretchClock);
    setFilterWindow(nullptr);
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

void PlatformScroller::setPressThrough(bool on)
{
    if (on == m_pressThrough)
        return;
    const QPointer<PlatformScroller> self(this); // a move may delete this item (setPixels)
    cancelTouch(); // a running touch was taken under the other rules
    if (!self)
        return;
    m_pressThrough = on;
    setFilterWindow(on ? window() : nullptr);
    syncCatcher();
    syncIndicators();
    emit pressThroughChanged();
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

bool PlatformScroller::follows(int pointId, bool mouse) const
{
    return m_touch.state != Touch::None && m_touch.id == (mouse ? m_mouseTouchId : pointId);
}

// Qt Quick hit-tests items outside their parents' bounds unless a parent clips, so the
// strip gets its touches even where the page has not slid in yet
bool PlatformScroller::contains(const QPointF &point) const
{
    return QQuickItem::contains(point) || (m_edgeReference && inEdgeStrip(point) && point.x() < 0);
}

void PlatformScroller::cancelTouch()
{
    m_pressTimer.stop();
    m_heldPress.reset();
    if (m_touch.state == Touch::None)
        return;
    if (!pointerCancel(m_touch.lastTimestamp))
        return;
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
        setPosition(QPointF());
        setZ(1);
        connect(target, &QQuickItem::widthChanged, this, &PlatformScroller::syncSize);
        connect(target, &QQuickItem::heightChanged, this, &PlatformScroller::syncSize);
        syncSize(); // and the catcher, which moves to the new target
        const QMetaObject &me = staticMetaObject;
        const QMetaMethod dims = me.method(me.indexOfSlot("onDimensionsChanged()"));
        // ListView moves its origin while it scrolls (estimated sizes of the rows it has
        // not created): originY is a dimension like the content's height
        for (const QMetaProperty &p : { m_contentHeight, m_originY, m_bottomMargin })
            if (p.hasNotifySignal())
                connect(target, p.notifySignal(), this, dims);
        connect(target, &QQuickItem::heightChanged, this, &PlatformScroller::onDimensionsChanged);
        connect(target, &QQuickItem::visibleChanged, this, &PlatformScroller::onTargetShown);
        m_written = pixels();
        m_dimMin = minExtent();
        m_dimMax = maxExtent();
        m_dimViewport = viewport();
        m_trackTopMargin = m_hasMargins && m_topMargin.hasNotifySignal();
        if (m_trackTopMargin) {
            m_lastTopMargin = m_topMargin.read(target).toDouble();
            m_lastContentY = pixels();
            connect(target, m_topMargin.notifySignal(), this, me.method(me.indexOfSlot("onTopMarginChanged()")));
        }
        if (m_contentY.hasNotifySignal())
            connect(target, m_contentY.notifySignal(), this, me.method(me.indexOfSlot("onContentYChanged()")));
    }
    emit targetChanged();
}

void PlatformScroller::syncSize()
{
    if (m_target)
        setSize(m_target->size());
    syncCatcher();
}

// The top margin (bar insets) is part of the scrolled content in Flutter's terms (padding):
// keep the position relative to the content start, e.g. the top stays the top when the
// native bars report their insets after start.
void PlatformScroller::onContentYChanged()
{
    // a move from Flickable's own clamp to the new margin does not count
    if (m_trackTopMargin && m_topMargin.read(m_target).toDouble() == m_lastTopMargin)
        m_lastContentY = pixels();
    if (m_writing) {
        // the scroller's own write, or Qt moving the content again inside it (a refill
        // that changes contentHeight runs its fixup there): setPixels looks at it after
        if (pixels() != m_written)
            m_movedWhileWriting = true;
        return;
    }
    foreignMove();
}

void PlatformScroller::onTopMarginChanged()
{
    if (!settlePending())
        return;
    const double top = m_topMargin.read(m_target).toDouble();
    const double shift = top - m_lastTopMargin;
    m_lastTopMargin = top;
    if (shift != 0.0 && !setPixels(m_lastContentY - shift))
        return;
    m_lastContentY = pixels();
    onDimensionsChanged();
}

// ScrollPosition.applyContentDimensions (widgets/scroll_position.dart:644-662) with
// applyViewportDimension (613-622): the activity hears of new dimensions only when an extent
// moved by more than Tolerance.defaultTolerance.distance (1e-3) or the viewport changed
void PlatformScroller::onDimensionsChanged()
{
    if (!settlePending()) // with the new dimensions, before the activity hears of them
        return;
    constexpr double tolerance = 1e-3;
    const double lo = minExtent(), hi = maxExtent(), vp = viewport();
    if (std::abs(lo - m_dimMin) <= tolerance && std::abs(hi - m_dimMax) <= tolerance
        && vp == m_dimViewport) {
        return;
    }
    m_dimMin = lo;
    m_dimMax = hi;
    m_dimViewport = vp;
    applyNewDimensions();
}

// ScrollActivity.applyNewDimensions per activity (widgets/scroll_activity.dart):
// - Idle: goBallistic(0), which springs back if out of range (186-188); not in the test
//   mode, whose physics tests place the content out of range while idle;
// - Ballistic: goBallistic(velocity) from where it is (615-617). iOS's friction has no
//   memory, so the fling goes on along the same curve; a spring aims at the new bound. It
//   starts from the position the scroller wrote last, so a rounding of Qt's just before
//   does not shift the curve, at the frame time of its last tick (Ticker.start inside a
//   frame takes that frame's time stamp), so the next frame does not stand still;
// - Drag, Hold: nothing (135), unless the content cannot be dragged any more.
//
// A hidden target is not judged: its dimensions may be those of a layout that only holds while it
// is hidden. A Qt Quick Controls Page lays out its header only while the header isVisible()
// (Qt 6.11.3, QQuickPagePrivate::relayout), so a list in a hidden Page grows by the header's
// height, and a list at its end would spring onto a bound that is gone again when the page is
// shown. The scroller keeps its position (a fling stops where it is) and judges the dimensions
// once the target is shown (onTargetShown()). Deliberate deviation from Flutter, whose Offstage
// keeps the layout; PageNavigator keeps a covered page laid out, too.
void PlatformScroller::applyNewDimensions()
{
    if (!m_testMode && !targetShown()) {
        m_dimensionsPending = true;
        if (m_activity == Activity::Ballistic)
            setActivity(Activity::Idle, false);
        return;
    }
    m_dimensionsPending = false;
    switch (m_activity) {
    case Activity::Idle:
        if (!m_testMode && outOfRange(pixels(), minExtent(), maxExtent()))
            goBallistic(0.0);
        return;
    case Activity::Ballistic: {
        if (!m_sim)
            return;
        double start = m_tickFrame;
        if (qIsNaN(start) && !qIsNaN(m_simStart))
            start = m_simStart + m_simLastT * 1000.0;
        goBallistic(m_sim->dx(m_simLastT), start, m_written);
        return;
    }
    case Activity::Hold:
    case Activity::Drag:
        dropRefusedDrag();
        return;
    }
}

// After the event that shows the target, whose layout may change in it once more (a Page lays
// out its header when the header is shown, which may be after the target)
void PlatformScroller::onTargetShown()
{
    if (!m_dimensionsPending || !targetShown())
        return;
    QMetaObject::invokeMethod(
            this,
            [self = QPointer<PlatformScroller>(this)] {
                if (self && self->m_dimensionsPending && self->targetShown())
                    self->applyNewDimensions();
            },
            Qt::QueuedConnection);
}

// Qt hides an item before its children (QQuickItemPrivate::setEffectiveVisibleRecur), and a
// Page lays out anew as its header's visibility changes, so while that happens the target may
// still say it is visible under an ancestor that is not
bool PlatformScroller::targetShown() const
{
    if (!m_target)
        return false;
    for (const QQuickItem *item = m_target; item; item = item->parentItem()) {
        if (!item->isVisible())
            return false;
    }
    return true;
}

// A change of contentY the scroller did not write. Qt moves the content itself: every write
// of the scroller goes through QQuickFlickable::setContentY, which ends any movement
// (qquickflickable.cpp:857-858), so the Flickable never counts as moving, and a change of its
// dimensions then puts the content back into its bounds at once: setContentHeight runs fixupY
// in the Immediate mode (qquickflickable.cpp:2662-2664), ListView forces that mode for any
// move not made by a mouse (qquicklistview.cpp:1672), and the item view runs the same fixup
// in its layout pass and on a header's geometry change (qquickitemview.cpp:2098-2100,
// 1293-1304). The fixup sets the position through the timeline (adjustContentPos,
// qquickflickable.cpp:448-454): exactly onto the bound for an overscrolled content (502-516),
// and onto a whole pixel for one in range (517-529). In the layout pass it runs before the
// new contentHeight is set (qquickitemview.cpp:2106), so the dimensions read at that moment
// may not have changed yet, and no public API tells it from a move of the application
// (positionViewAtIndex and a contentY write go through setContentY too).
//
// So a foreign change is judged against the extents read at the moment, and only when the
// scroller owns the position (drag, hold, fling):
// - Fixup: it lands exactly on the bound that the written position is past. The written
//   position is put back at once, inside the notification, so no frame shows the bound.
// - Rounding: a written position in range moved by less than 1 lp onto a whole pixel. Put
//   back at once like the fixup: Flutter never rounds the position, and the frame being built
//   would show the rounded one. In a list of rows of different heights the estimated
//   contentHeight changes whenever a row is built, so without the write-back a fling or a
//   drag shows such a frame (off by up to 1 lp, then back) every few frames. A move of Qt's
//   that the write-back causes in turn is written back at most once more (writeBack), so the
//   two cannot loop.
// - Anything else is pending, not judged yet: in the layout pass originY is re-estimated
//   while contentHeight is not set yet, so maxExtent read there is off (by hundreds of lp in
//   a long list of rows of different heights), and Qt's fixup onto its own bottom bound or
//   its rounding look like a move of the application. The pending change is judged by the
//   same rule at the first of: a change of the dimensions (onDimensionsChanged, which the
//   same layout pass reaches right after with the new contentHeight, before anything is
//   drawn), the scroller's next own step (a frame, a drag's move, a new activity), or a
//   queued call (a hold or a drag without moves has no step). Undecided, it is not written
//   over. A later foreign change replaces it: the content is wherever the last change put
//   it, and nothing was written in between, so the last value is the one to judge.
//   Fixup and rounding as above; otherwise it is the application's move (jumpTo).
PlatformScroller::ForeignKind PlatformScroller::judgeForeign(double value, double written) const
{
    const double lo = minExtent(), hi = maxExtent();
    // exactly the bound, up to the rounding of minExtent's sum (originY - topMargin)
    const auto onBound = [value](double bound) {
        return std::abs(value - bound) <= 1e-9 * std::max(1.0, std::abs(bound));
    };
    if ((written < lo && onBound(lo)) || (written > hi && onBound(hi)))
        return ForeignKind::Fixup;
    if (written >= lo && written <= hi && std::abs(value - written) < 1.0
        && value == std::round(value)) {
        return ForeignKind::Rounding;
    }
    return ForeignKind::Other;
}

void PlatformScroller::foreignMove()
{
    const double p = pixels();
    if (m_activity == Activity::Idle) {
        m_pending.reset();
        // A hidden target's bounds may be those of a layout that holds only while it is hidden
        // (applyNewDimensions()): Qt's fixup onto them goes back, also with Clamping, and the
        // bounds are judged when the target is shown
        if (!m_testMode && !targetShown() && judgeForeign(p, m_written) == ForeignKind::Fixup) {
            m_dimensionsPending = true;
            writeBack();
            return;
        }
        m_written = p;
        return;
    }
    switch (judgeForeign(p, m_written)) {
    case ForeignKind::Fixup:
        m_pending.reset();
        undoFixup(p);
        return;
    case ForeignKind::Rounding:
        m_pending.reset();
        undoRounding();
        return;
    case ForeignKind::Other:
        m_pending = Pending { p, m_written };
        if (!m_settleQueued) {
            m_settleQueued = true;
            QMetaObject::invokeMethod(this, [this] {
                m_settleQueued = false;
                settlePending();
            }, Qt::QueuedConnection);
        }
        return;
    }
}

bool PlatformScroller::settlePending()
{
    if (!m_pending)
        return true;
    const Pending pending = *m_pending;
    m_pending.reset();
    // a lift or a new touch settles before it changes the activity; idle owns nothing
    if (m_activity == Activity::Idle)
        return true;
    const QPointer<PlatformScroller> self(this);
    switch (judgeForeign(pending.value, pending.written)) {
    case ForeignKind::Fixup:
        undoFixup(pending.value); // writes contentY
        break;
    case ForeignKind::Rounding:
        undoRounding(); // writes contentY
        break;
    case ForeignKind::Other:
        jumpTo();
        break;
    }
    return !self.isNull();
}

// Qt's fixup of an overscroll: the written position goes back at once. Clamping has no
// overscroll; the bound is where it would stand, and the activity follows from there.
void PlatformScroller::undoFixup(double value)
{
    if (clamping()) {
        m_written = value;
        return;
    }
    ++m_testFixups;
    writeBack();
}

// Qt's rounding of a position in range: the written position goes back at once, with
// Clamping too (it is in range, so the bound plays no part)
void PlatformScroller::undoRounding()
{
    ++m_testRoundings;
    writeBack();
}

// Write-backs inside each other, at most. A write-back carries the motion's direction
// (setPixels), so the building ahead that the list put off after a frame that built a row in
// view runs inside it (QQuickItemViewPrivate::refill, bufferPause, Qt 6.11), changes the
// estimated contentHeight, and Qt rounds the content again: one more write-back undoes that.
constexpr int kMaxWriteBackDepth = 2;

// Writes the written position back over a move of Qt's. A move of Qt's that the write-back
// causes is written back once more, not beyond (kMaxWriteBackDepth), so the two cannot loop.
void PlatformScroller::writeBack()
{
    if (m_writeBackDepth >= kMaxWriteBackDepth) {
        ++m_testNestedWriteBacks; // a write-back past the bound: not written
        return;
    }
    ++m_testWriteBacks;
    if (m_writeBackDepth > 0)
        ++m_testSecondWriteBacks;
    ++m_writeBackDepth;
    if (setPixels(m_written))
        --m_writeBackDepth;
}

// ScrollPositionWithSingleContext.jumpTo (widgets/scroll_position_with_single_context.dart
// :197-207): the activity ends at the application's position (goIdle), then goBallistic(0),
// which springs back if that position is out of range
void PlatformScroller::jumpTo()
{
    m_written = pixels();
    setActivity(Activity::Idle, false);
    goBallistic(0.0);
}

// ---------------------------------------------------------------- scroll position

double PlatformScroller::pixels() const
{
    return m_target ? m_contentY.read(m_target).toDouble() : 0.0;
}

// The write runs the application's bindings and handlers of contentY, which may delete this
// item (an item created for the list in C++, say).
bool PlatformScroller::setPixels(double pixels)
{
    if (!m_target)
        return true;
    m_written = pixels;
    if (pixels == this->pixels())
        return true;
    const QPointer<PlatformScroller> self(this);
    const bool wasWriting = m_writing; // a write-back runs inside another write
    m_writing = true;
    m_movedWhileWriting = false;
    // the list builds its rows ahead on the side the activity moves to: a fling's velocity, a
    // drag's direction (a write-back pulls the content back by a fraction of a pixel and keeps
    // the direction); a hold stands
    if (m_activity == Activity::Ballistic && m_sim) {
        setFlickableVelocity(m_target, Qt::Vertical, m_sim->dx(m_simLastT));
    } else if (m_activity == Activity::Drag) {
        if (m_writeBackDepth == 0)
            m_dragDirection = pixels > this->pixels() ? 1.0 : -1.0;
        setFlickableVelocity(m_target, Qt::Vertical, m_dragDirection * kDirectionOnlyVelocity);
    }
    m_contentY.write(m_target, pixels);
    if (!self)
        return false;
    m_writing = wasWriting;
    if (scrolling())
        m_editMenu->scrolled(m_target);
    if (m_movedWhileWriting && this->pixels() != pixels)
        foreignMove();
    return !self.isNull();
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
    if (!settlePending())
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
            applyNewDimensions();
    }
    emit physicsChanged();
}

void PlatformScroller::setAlwaysScrollable(bool on)
{
    if (on == m_alwaysScrollable)
        return;
    m_alwaysScrollable = on;
    dropRefusedDrag();
    emit alwaysScrollableChanged();
}

// widgets/scroll_physics.dart:218-227 and 959; the position counts from the content's start,
// margins included (Flutter's padding), within the tolerance of applyContentDimensions
bool PlatformScroller::acceptsUserOffset() const
{
    constexpr double tolerance = 1e-3;
    return m_alwaysScrollable || maxExtent() - minExtent() > tolerance
            || std::abs(pixels() - minExtent()) > tolerance;
}

// widgets/scrollable.dart:776-787: the recognizers go, and the hold or the drag is canceled.
// The finger is followed until it lifts, but moves nothing.
void PlatformScroller::dropRefusedDrag()
{
    if ((m_activity != Activity::Drag && m_activity != Activity::Hold) || acceptsUserOffset())
        return;
    if (m_touch.state == Touch::Dragging) {
        m_touch.state = Touch::Done;
        setKeepTouchGrab(false);
        setKeepMouseGrab(false);
    } else if (m_touch.state == Touch::Possible) {
        m_touch.refused = true;
    }
    if (m_pan.state == Pan::Dragging || m_pan.state == Pan::Possible)
        m_pan.state = Pan::Lost;
    goBallistic(0.0);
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
        if (!setPixels(value - overscroll))
            return 0.0;
        m_stretch.scrollUpdated();
    }
    if (std::abs(overscroll) <= kPrecisionErrorTolerance)
        overscroll = 0.0;
    else if (overscroll > 0.0 || m_stretchAtStart) // OverscrollIndicatorNotification.accepted
        m_stretch.overscrolled(overscroll, velocity, drag, viewport());
    syncStretch();
    // last: what hears of it may allow the stretch from the next step on
    addDragDistance(p - value);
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
        m_stretchStart = m_testMode ? frameTime : FrameClock::startTime(frameTime, window());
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
    if (activity == Activity::Idle || activity == Activity::Hold)
        setFlickableVelocity(m_target, Qt::Vertical, 0.0); // the list stands (see setPixels)
    m_activity = activity;
    m_ignorePointer = ignorePointer;
    m_dragMoved = false;
    if (activity != Activity::Ballistic) {
        m_sim.reset();
        stopClock();
    }
    if (activity != Activity::Drag)
        m_drag.reset();
    if (wasDrag != dragging()) {
        if (dragging() && m_dragDistance != 0.0) {
            m_dragDistance = 0.0;
            emit dragDistanceChanged();
        }
        emit draggingChanged();
    }
    if (wasScrolling != scrolling()) {
        emit scrollingChanged();
        syncIndicators();
        if (!scrolling())
            m_editMenu->scrollEnded(m_target);
    }
    // ScrollPosition.beginActivity: leaving a scrolling activity for one that is not sends
    // a ScrollEndNotification; only a drag's carries the finger's velocity
    if (clamping() && wasScrolling && !scrolling()) {
        m_stretch.scrollEnded(wasDrag ? m_dragEndVelocity : 0.0);
        syncStretch();
    }
    m_dragEndVelocity = 0.0;
}

bool PlatformScroller::addDragDistance(double distance)
{
    if (distance == 0.0)
        return true;
    const QPointer<PlatformScroller> self(this);
    m_dragDistance += distance;
    emit dragDistanceChanged();
    return !self.isNull();
}

bool PlatformScroller::scrollTo(double pixels)
{
    const double before = this->pixels();
    return setPixels(pixels) && addDragDistance(before - pixels);
}

void PlatformScroller::setStretchAtStart(bool on)
{
    if (on == m_stretchAtStart)
        return;
    m_stretchAtStart = on;
    emit stretchAtStartChanged();
}

// ScrollPositionWithSingleContext.hold: stop where we are, remember the fling's velocity
bool PlatformScroller::hold()
{
    if (!settlePending())
        return false;
    const double velocity = m_activity == Activity::Ballistic && m_sim ? m_sim->dx(m_simLastT) : 0.0;
    setActivity(Activity::Hold, false);
    m_heldVelocity = velocity;
    return true;
}

// ScrollPosition.shouldIgnorePointer: a fling that began in range keeps the content from the
// pointers until its simulation is done (BallisticScrollActivity, widgets/scroll_activity.dart:
// 660). iOS's friction is done below Tolerance.velocity, 1 / (0.05 * devicePixelRatio): 6.7 lp/s
// at a ratio of 3, about 0.9 s after the list moves less than a pixel per frame at 120 Hz, so a
// tap on a list that looked still did nothing but stop it.
// Deliberate deviation from Flutter: the content takes a press again once the fling is slower
// than Flutter's least fling velocity, kMinFlingVelocity (50 lp/s, gestures/constants.dart:90),
// and slowing down. A finger does not start a fling that slow, and in a reaction time of about
// 250 ms such a list moves 12.5 lp, less than the touch slop (18 lp), and less than half a row,
// so the row under the finger is the one aimed at; the press holds the list there as before.
// "Slowing down" leaves out the turn of a spring past an edge, which is slow for a moment
// only, on its way back. The simulation itself is unchanged.
bool PlatformScroller::contentIgnoresPointer() const
{
    if (!m_ignorePointer)
        return false;
    if (m_activity != Activity::Ballistic || !m_sim)
        return true;
    const double now = std::abs(m_sim->dx(m_simLastT));
    const double next = std::abs(m_sim->dx(m_simLastT + 0.016));
    return !(now < kTapThroughVelocity && next <= now);
}

// the vertical drag recognizer won: ScrollPositionWithSingleContext.drag
bool PlatformScroller::startDrag(double timestamp)
{
    if (!settlePending())
        return false;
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
    return true;
}

bool PlatformScroller::endDrag(double timestamp)
{
    // DragGestureRecognizer._checkEnd, then ScrollDragController.end
    const bool clamp = clamping();
    const VelocityEstimate estimate = clamp ? m_plainTracker.estimate(timestamp)
                                            : m_tracker.estimate(timestamp);
    const double fingerVelocity = verticalFlingVelocity(
            estimate, clamp ? kMinFlingVelocity : kBouncingMinFlingVelocity);
    m_touch.state = Touch::None;
    setKeepTouchGrab(false);
    setKeepMouseGrab(false);
    return finishDrag(fingerVelocity);
}

bool PlatformScroller::finishDrag(double fingerVelocity)
{
    if (!settlePending())
        return false;
    const double velocity = m_drag ? m_drag->endVelocity(-fingerVelocity) : 0.0;
    m_dragEndVelocity = fingerVelocity;
    goBallistic(velocity);
    return true;
}

void PlatformScroller::goBallistic(double velocity, double startFrame, double from)
{
    ++m_simSerial;
    const double p = qIsNaN(from) ? pixels() : from, lo = minExtent(), hi = maxExtent();
    // ScrollPosition.shouldIgnorePointer at this moment becomes the fling's flag
    const bool ignore = !outOfRange(p, lo, hi) && m_ignorePointer;
    std::optional<BallisticSimulation> sim;
    if (clamping())
        sim = createClampingBallisticSimulation(p, lo, hi, velocity, devicePixelRatio());
    else if (const auto bouncing
             = createBallisticSimulation(p, lo, hi, velocity, devicePixelRatio(), rate()))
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
    const QPointer<PlatformScroller> self(this); // a move may delete this item (setPixels)
    if (!settlePending())
        return;
    if (m_activity != Activity::Ballistic || !m_sim) {
        stopClock();
        return;
    }
    // the tests' frames by hand are the reference's, whose first one is time 0
    if (qIsNaN(m_simStart))
        m_simStart = m_testMode ? frameTime : FrameClock::startTime(frameTime, window());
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
        // the move may change the dimensions (rows created) and so rebuild the simulation
        const int serial = m_simSerial;
        const bool done = m_sim->isDone(t);
        m_tickFrame = frameTime;
        const double overscroll = clampedMove(m_sim->x(t), done ? 0.0 : m_sim->dx(t), false);
        if (!self)
            return;
        if (m_frameLog)
            m_frameLog(elapsedUs / 1000.0, pixels());
        if (overscroll != 0.0)
            setActivity(Activity::Idle, false);
        else if (done && serial == m_simSerial)
            goBallistic(0.0, frameTime);
        m_tickFrame = qQNaN();
        return;
    }
    const int serial = m_simSerial;
    const bool done = m_sim->isDone(t);
    m_tickFrame = frameTime; // a rebuild inside the write starts at this frame
    if (!scrollTo(m_sim->x(t)))
        return;
    m_tickFrame = qQNaN();
    if (m_frameLog)
        m_frameLog(elapsedUs / 1000.0, pixels());
    if (done && serial == m_simSerial)
        goBallistic(0.0, frameTime); // started inside this frame: Ticker takes its time stamp
}

// ---------------------------------------------------------------- gesture arena

void PlatformScroller::addSample(QPointF scene, double timestamp)
{
    if (m_touch.samples.size() >= 64)
        m_touch.samples.removeFirst();
    m_touch.samples.append(QVariantMap { { "t", timestamp }, { "x", scene.x() }, { "y", scene.y() } });
}

PlatformScroller::Finger PlatformScroller::finger(const QEventPoint &point) const
{
    if (const auto exact = TouchPrecision::instance()->find(point, window()))
        return { exact->offset, exact->timestamp };
    return { QPointF(), double(point.timestamp()) };
}

bool PlatformScroller::pointerDown(QPointF pos, double timestamp, bool drags, bool contended,
                                   QPointF exact)
{
    if (!m_target || m_touch.state != Touch::None)
        return false; // one finger at a time
    const auto *host = qobject_cast<PressRival *>(m_edgeReference.data());
    const bool inStrip = inEdgeStrip(pos) && (!host || host->edgeStripFree());
    // the route ignores pointers: only the edge strip, which then is alone in the arena
    if (m_contentIgnored && !inStrip)
        return false;
    m_touch = Touch();
    m_touch.state = Touch::Possible;
    m_touch.contender = contended;
    m_touch.down = pos;
    m_touch.lastTimestamp = timestamp;
    const QPointF scene = mapToScene(pos);
    m_touch.lastScene = scene;
    m_touch.downScene = scene - exact;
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
    // hit test: a tappable child joins the arena unless the content ignores pointers. With
    // pressThrough the press goes to the content if something there could take it: its
    // recognizers are in the arena until the first move shows whether anything took it.
    m_touch.refused = !drags || !acceptsUserOffset();
    if (m_pressThrough) {
        m_touch.tap = !contentIgnoresPointer() && m_content
                && (m_touch.refused || pressIsContested(scene));
        const bool list = hasSidewaysList(m_target, scene, false);
        m_touch.sideways = m_touch.tap && !m_touch.refused && (list || dragsSidewaysAt(scene));
        m_touch.sidewaysRow = m_touch.sideways && !list;
    } else if (m_tapEnabled && !contentIgnoresPointer() && m_content) {
        const QPointF c = mapToItem(m_content, pos);
        m_touch.tap = m_content->childAt(c.x(), c.y()) != nullptr;
    }
    m_touch.edge = inStrip;
    m_touch.pages = pagesAround(scene) != nullptr;
    if (m_touch.refused && !m_touch.tap && !m_touch.edge) {
        m_touch.state = Touch::None; // nothing here wants the touch: it goes further down
        return false;
    }
    if (m_touch.refused) // no drag recognizer, so no onDown either
        return true;
    m_tracker.reset();
    m_tracker.addPosition(timestamp, pos.x(), pos.y());
    m_plainTracker.reset();
    m_plainTracker.addPosition(timestamp, pos.x(), pos.y());
    // a touch: iOS's physics again, and a trackpad gesture still running is left
    m_fastRate = false;
    if (m_pan.state == Pan::Dragging || m_pan.state == Pan::Possible)
        m_pan.state = Pan::Lost;
    if (!hold()) // onDown comes before the arena decides
        return false;
    // alone in the arena: accepted at once, nothing to drop
    if (!m_touch.tap && !m_touch.edge && !m_touch.pages && !m_touch.contender)
        return startDrag(timestamp);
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

void PlatformScroller::pointerMove(QPointF pos, double timestamp, bool deferLastMember,
                                   QPointF exact)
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
        if (!settlePending()) // an application's move ends the drag's activity first
            return;
        m_tracker.addPosition(timestamp, pos.x(), pos.y());
        m_plainTracker.addPosition(timestamp, pos.x(), pos.y());
        const double offset = m_drag ? m_drag->update(delta.y(), timestamp) : 0.0;
        if (offset != 0.0) {
            dragMoves();
            FrameLog::note(FrameLog::Drag);
            const double p = pixels();
            if (clamping()) { // applyPhysicsToUserOffset is the identity there
                clampedMove(p - offset, 0.0, true);
            } else {
                scrollTo(p - applyPhysicsToUserOffset(p, minExtent(), maxExtent(), viewport(),
                                                      offset));
            }
        }
        return;
    }
    case Touch::Possible:
        break;
    }
    if (!m_touch.refused) { // else they may be following a trackpad
        m_tracker.addPosition(timestamp, pos.x(), pos.y());
        m_plainTracker.addPosition(timestamp, pos.x(), pos.y());
    }
    // The travel before the arena decides, as the content sees it: on the positions Qt
    // Quick delivers to the content's items, which measure their own thresholds on them; the
    // recognizers here stand for theirs or compete with them, so the slops below are passed
    // on the same event for both (0041). Since TouchPrecision corrects the touch events
    // themselves (0042) those are the exact positions, and `exact`, the offset still to add
    // to a delivered point, is zero: delivered and exact positions are the same. It is kept
    // for a point that reaches this item uncorrected (a test's synthetic event).
    const QPointF travel = scene - exact - m_touch.downScene;
    // the tap (deepest, so first) gives up beyond the slop, measured as a distance
    if (m_touch.tap && QLineF(QPointF(), travel).length() > kTouchSlop)
        m_touch.tap = false;
    // horizontal edge drag: first in the arena, so it wins a tie with the vertical drag;
    // DragStartBehavior.start, the travel so far is dropped
    if (m_touch.edge && std::abs(travel.x()) > kTouchSlop) {
        if (!m_touch.stripOnly && !rejectTouch())
            return;
        startEdgeDrag(scene, timestamp);
        return;
    }
    // outside the page nothing else can take it: the edge drag gives up when the vertical
    // travel passes the slop first, then the touch only runs out
    if (m_touch.stripOnly) {
        if (std::abs(travel.y()) > kTouchSlop)
            m_touch.edge = false;
        return;
    }
    if (m_touch.refused)
        return; // no vertical drag in the arena
    // a list in the content: deeper than the vertical drag, so it wins a tie
    if (m_touch.sideways && !m_touch.sidewaysRow && std::abs(travel.x()) > kTouchSlop) {
        leaveTouch(timestamp);
        return;
    }
    // A row that drags sideways (PlatformScroller.sidewaysDrag) starts its drag on this move,
    // which reaches it after this filter: it leaves the arena, and the vertical drag, the last
    // member, waits for the row's answer. The row gets the touch on the first move by which it
    // keeps its grab (eventFilter: keepsGrab), which need not be this one's next: a row that
    // decides a frame late, or that Qt Quick's touch compression gives every other move only,
    // keeps it later. The wait ends when the vertical travel passes the slop: then the
    // vertical drag takes the touch, so a row that refuses (nothing to reveal that way) does
    // not leave it to nobody, and at the release (eventFilter). With nothing in the content
    // holding the touch to answer, it ends on the next move. The vertical drag wins a tie,
    // below, so a diagonal at 45 degrees goes as without the mark.
    if (m_touch.sidewaysRow && std::abs(travel.x()) > kTouchSlop
        && std::abs(travel.y()) <= kTouchSlop) {
        m_touch.sideways = false;
        m_touch.sidewaysRow = false;
        if (!m_touch.tap && !m_touch.edge && !m_touch.pages && !m_touch.contender
            && !m_touch.lastMemberDeferred) {
            m_touch.lastMemberDeferred = true;
            m_touch.rowAnswer = true; // a press still held goes to the row first (eventFilter)
            return;
        }
    }
    if (m_touch.rowAnswer && deferLastMember && std::abs(travel.y()) <= kTouchSlop)
        return; // the row has not kept its grab yet
    m_touch.rowAnswer = false;
    // vertical drag: only the vertical travel counts; or it is the last one left
    // (DragStartBehavior.start: the travel so far is dropped). A drag handler that watches
    // the touch is still in the arena (hasDragContender), wherever it sits.
    if (std::abs(travel.y()) > kTouchSlop) {
        startDrag(timestamp);
    } else if (!m_touch.tap && !m_touch.edge && !m_touch.sideways && !m_touch.pages
               && !m_touch.contender) {
        // pressThrough: the content's grabber may take the touch itself on this move (a
        // slider keeps its grab only from the move that passes its own threshold), which
        // stands in for its own recognizer that Flutter would have in the arena; once per
        // touch, so the drag wins at the next event at the latest
        if (deferLastMember && !m_touch.lastMemberDeferred)
            m_touch.lastMemberDeferred = true;
        else
            startDrag(timestamp);
    }
}

void PlatformScroller::pointerUp(QPointF pos, double timestamp)
{
    switch (m_touch.state) {
    case Touch::None:
        return;
    case Touch::Done:
        m_touch.state = Touch::None;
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
    if (!rejectTouch())
        return;
    m_touch.state = Touch::None;
    if (tap && m_content && !m_pressThrough) { // with pressThrough the content saw the tap
        const QPointF c = mapToItem(m_content, m_touch.down);
        if (m_testMode)
            ++m_testTaps;
        else
            emit tapped(c.x(), c.y());
    }
}

bool PlatformScroller::pointerCancel(double timestamp)
{
    switch (m_touch.state) {
    case Touch::None:
        break;
    case Touch::Done:
        m_touch.state = Touch::None;
        break;
    case Touch::Dragging:
        return endDrag(timestamp); // a canceled drag ends like a lifted one in Flutter
    case Touch::Edge:
        m_touch.state = Touch::None;
        setKeepTouchGrab(false);
        setKeepMouseGrab(false);
        emit edgeDraggingChanged();
        if (!m_testMode)
            emit edgeDragCanceled();
        break;
    case Touch::Possible:
        if (!rejectTouch())
            return false;
        m_touch.state = Touch::None;
        break;
    }
    return true;
}

// the scroll recognizer leaves the arena: cancel the hold (scrollable.dart _handleDragCancel)
bool PlatformScroller::rejectTouch()
{
    if (!settlePending())
        return false;
    // a touch without a drag recognizer holds nothing: the fingers on a trackpad do
    const bool refused = m_touch.state != Touch::None && m_touch.refused;
    if (m_activity == Activity::Hold && !refused)
        goBallistic(0.0);
    return true;
}

// ---------------------------------------------------------------- Qt events

void PlatformScroller::touchEvent(QTouchEvent *event)
{
    if (m_pressThrough && pressThroughTouch(event))
        return;
    if (event->type() == QEvent::TouchCancel) {
        pointerCancel(m_touch.lastTimestamp);
        event->accept();
        return;
    }
    bool taken = m_touch.state != Touch::None;
    const QPointer<PlatformScroller> self(this); // a move may delete this item (setPixels)
    for (const QEventPoint &point : event->points()) {
        if (!self)
            break;
        // from the global position: the same as position() when Qt delivers, and also
        // right for the test's synthetic events, whose position() Qt cannot set
        const Finger exact = finger(point);
        const QPointF pos = mapFromGlobal(point.globalPosition() + exact.offset);
        if (m_touch.state == Touch::None) {
            if (point.state() == QEventPoint::Pressed
                && pointerDown(pos, exact.timestamp, true, hasDragContender(event, point),
                               exact.offset)) {
                m_touch.id = point.id();
                taken = true;
            }
            continue;
        }
        if (point.id() != m_touch.id)
            continue;
        if (point.state() == QEventPoint::Updated) {
            m_touch.contender = hasDragContender(event, point);
            pointerMove(pos, exact.timestamp, false, exact.offset);
        } else if (point.state() == QEventPoint::Released) {
            pointerUp(pos, exact.timestamp);
        }
    }
    // a touch the content ignores goes on to the items below (barrier, lower page)
    event->setAccepted(taken);
}

void PlatformScroller::touchUngrabEvent()
{
    if (m_touch.filtered) {
        // dropped by this item itself before a replay, or after the touch ended: nothing
        if (!s_replaying && m_touch.state != Touch::None && m_touch.id != m_mouseTouchId)
            cancelFilteredTouch();
        return;
    }
    pointerCancel(m_touch.lastTimestamp);
}

// ScrollBehavior.dragDevices (widgets/scroll_configuration.dart:29-38, 120): touch, stylus, its
// other end, trackpad and what is unknown, but not the mouse. A stylus comes as a mouse event
// with its own device where no item takes its tablet events.
bool PlatformScroller::dragsContent(const QPointerEvent *event)
{
    switch (event->pointerType()) {
    case QPointingDevice::PointerType::Generic: // a mouse, also a trackpad's click
    case QPointingDevice::PointerType::Cursor:  // a puck
        return false;
    default:
        return true;
    }
}

// Without a drag of the content the edge strip is left, and a tap on a row
void PlatformScroller::mousePressEvent(QMouseEvent *event)
{
    const bool drags = dragsContent(event);
    if (m_pressThrough && QQuickItem::contains(event->position())) {
        if (!drags && m_touch.state == Touch::None && !m_contentIgnored
            && !inEdgeStrip(event->position())) {
            // a fling goes on, and its rows get nothing
            event->setAccepted(contentIgnoresPointer());
            return;
        }
        if (m_touch.state != Touch::None
            || !pointerDown(event->position(), event->timestamp(), drags)) {
            // taken by nobody: the content ignores pointers (IgnorePointer over the page),
            // or another touch runs (one at a time)
            event->accept();
            return;
        }
        m_touch.id = m_mouseTouchId;
        m_touch.sideways = m_touch.sideways
                && hasSidewaysList(m_target, mapToScene(event->position()), true);
        // sidewaysDrag has no effect on a pointer that comes as a mouse (a stylus): both
        // flags go, as for a list that a mouse cannot drag
        m_touch.sidewaysRow = false;
        m_touch.device = event->pointingDevice();
        m_touch.filtered = true;
        // no press timeout: the press goes on to the content at once, unless the drag won at
        // once or the content ignores pointers
        event->setAccepted(m_touch.state != Touch::Possible || !m_touch.tap);
        return;
    }
    if (m_touch.state != Touch::None) {
        event->ignore();
        return;
    }
    if (!pointerDown(event->position(), event->timestamp(), drags)) {
        // a list that scrolls keeps the press from what lies below it, dragged or not
        event->setAccepted(!drags && !m_contentIgnored && m_target && acceptsUserOffset());
        return;
    }
    m_touch.id = m_mouseTouchId;
    event->accept();
}

void PlatformScroller::mouseMoveEvent(QMouseEvent *event)
{
    if (m_touch.filtered) // the window filter has seen it
        return;
    if (m_touch.id == m_mouseTouchId)
        pointerMove(event->position(), event->timestamp());
}

void PlatformScroller::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_touch.filtered)
        return;
    if (m_touch.id == m_mouseTouchId)
        pointerUp(event->position(), event->timestamp());
}

void PlatformScroller::mouseUngrabEvent()
{
    if (m_touch.filtered) {
        if (m_touch.state != Touch::None && m_touch.id == m_mouseTouchId)
            cancelFilteredTouch();
        return;
    }
    if (m_touch.id == m_mouseTouchId)
        pointerCancel(m_touch.lastTimestamp);
}

// The phases Qt's macOS backend reports for a trackpad (qnsview_mouse.mm, scrollWheel:):
// ScrollBegin for NSEventPhaseMayBegin or Began (a MayBegin's Began comes as ScrollUpdate),
// ScrollUpdate while the fingers move, ScrollEnd when they lift or the gesture is canceled.
// A gesture with momentum ends differently: if Qt finds the momentum's first event already
// queued at the lift, it drops the lift and reports the momentum's start as ScrollUpdate,
// then ScrollMomentum events, then ScrollEnd; if it does not, ScrollEnd at the lift, then
// ScrollBegin for the momentum's start, ScrollMomentum events and ScrollEnd. Flutter's
// engine turns the same NSEvents into PointerPanZoomStart, -Update and -End and drops the
// momentum (FlutterViewController.mm:604-622), and the framework flings itself.
void PlatformScroller::wheelEvent(QWheelEvent *event)
{
    // Qt's timestamps are whole ms (NSEvent.timestamp * 1000)
    const double timestamp = double(event->timestamp());
    switch (event->phase()) {
    case Qt::ScrollBegin:
        // one pointer at a time, and nothing while the route ignores pointers
        if (m_touch.state != Touch::None || !m_target || m_contentIgnored
            || !acceptsUserOffset()) {
            m_pan = Pan();
            m_pan.state = Pan::Lost;
            event->ignore();
            return;
        }
        // pages that turn sideways have a drag recognizer of their own in the arena
        if (const PageScroller *pages = pagesAround(event->scenePosition())) {
            if (pages->moving()) { // and what is in them ignores pointers
                m_pan = Pan();
                m_pan.state = Pan::Left;
            } else {
                trackpadBegin(timestamp, true);
            }
            event->ignore(); // for them
            return;
        }
        trackpadBegin(timestamp);
        event->accept();
        return;
    case Qt::ScrollUpdate:
        if (m_pan.state == Pan::Possible) {
            event->setAccepted(trackpadCompetes(event->pixelDelta(), timestamp));
            return;
        }
        if (m_pan.state == Pan::Dragging) {
            // pixelDelta is NSEvent.scrollingDeltaY, which already follows the system's
            // scroll direction, as the pan of Flutter's events does (inverted() not needed)
            trackpadUpdate(event->pixelDelta().y(), timestamp);
            event->accept();
            return;
        }
        if (m_pan.state == Pan::Lifted) {
            event->accept();
            return;
        }
        if (m_pan.state == Pan::Lost || m_pan.state == Pan::Left) {
            event->ignore();
            return;
        }
        break; // outside a gesture that began here: as a mouse wheel
    case Qt::ScrollMomentum:
        if (m_pan.state == Pan::Left) {
            event->ignore();
            return;
        }
        if (m_pan.state == Pan::Dragging || m_pan.state == Pan::Possible)
            trackpadMomentum(timestamp);
        event->accept(); // the OS's momentum is dropped: the scroller flings itself
        return;
    case Qt::ScrollEnd:
        if (m_pan.state == Pan::Possible) {
            m_pan = Pan();
            rejectTouch();
            event->ignore();
            return;
        }
        if (m_pan.state == Pan::Dragging && !trackpadEnd(timestamp)) {
            event->accept();
            return;
        }
        event->setAccepted(m_pan.state != Pan::Lost && m_pan.state != Pan::Left);
        m_pan = Pan();
        return;
    case Qt::NoScrollPhase:
        break;
    }
    plainWheel(event);
}

// ScrollPositionWithSingleContext.pointerScroll (scroll_position_with_single_context.dart
// :210-235): within the range, no animation
void PlatformScroller::plainWheel(QWheelEvent *event)
{
    if (m_touch.state != Touch::None || !m_target || m_contentIgnored || !acceptsUserOffset()) {
        event->ignore();
        return;
    }
    const double delta = !event->pixelDelta().isNull() ? event->pixelDelta().y()
                                                       : event->angleDelta().y() / 120.0 * 60.0;
    if (m_pan.state == Pan::Dragging || m_pan.state == Pan::Possible)
        m_pan.state = Pan::Lost;
    if (!settlePending()) {
        event->accept();
        return;
    }
    setActivity(Activity::Idle, false);
    FrameLog::note(FrameLog::Drag);
    setPixels(std::clamp(pixels() - delta, minExtent(), maxExtent()));
    event->accept();
}

// PointerPanZoomStartEvent: the vertical drag recognizer is the only one that takes a
// pan-zoom (a tap's does not, recognizer.dart:226, monodrag.dart:441-448), so it is alone
// in the arena, which closes with the start event (gestures/binding.dart:529-530) and gives
// it the win (arena.dart:254-255): onDown (the hold), then onStart without a slop
// (monodrag.dart:796-815). The tracker takes the pan from the start, which is (0, 0)
// (monodrag.dart:656-667). In pages that turn sideways (competes) the drag waits for the slop.
void PlatformScroller::trackpadBegin(double timestamp, bool competes)
{
    std::optional<Pan::Held> held;
    if (m_activity == Activity::Ballistic && m_sim)
        held = Pan::Held { *m_sim, m_simStart, m_simLastT, m_ignorePointer, m_fastRate };
    m_pan = Pan();
    m_pan.state = competes ? Pan::Possible : Pan::Dragging;
    m_pan.held = std::move(held);
    m_panTracker.reset();
    m_panTracker.addPosition(timestamp, 0.0, 0.0);
    m_plainTracker.reset();
    m_plainTracker.addPosition(timestamp, 0.0, 0.0);
    if (hold() && !competes)
        startPan(timestamp);
}

void PlatformScroller::startPan(double timestamp)
{
    m_pan.state = Pan::Dragging;
    // the physics of macOS from here on (widgets/scroll_configuration.dart:230-232, 249-250)
    m_fastRate = true;
    // ScrollPositionWithSingleContext.drag: the same carried momentum and start threshold
    // as a touch's drag (both rates), but a trackpad's drag does not ignore pointers
    // (scroll_activity.dart:538)
    const bool clamp = clamping();
    const double carried = clamp ? 0.0 : carriedMomentum(m_heldVelocity);
    m_heldVelocity = 0.0;
    setActivity(Activity::Drag, false);
    m_drag.emplace(timestamp, carried, !clamp);
}

// A move before the arena has decided; true when it is this item's. The list lies deeper than
// the pages, so it wins a tie.
bool PlatformScroller::trackpadCompetes(QPointF delta, double timestamp)
{
    m_pan.moved = true;
    m_pan.pendingX += delta.x();
    m_pan.y += delta.y();
    m_panTracker.addPosition(timestamp, 0.0, m_pan.y);
    m_plainTracker.addPosition(timestamp, 0.0, m_pan.y);
    if (std::abs(m_pan.y) > kTouchSlop) {
        if (settlePending())
            startPan(timestamp);
        return true;
    }
    if (std::abs(m_pan.pendingX) > kTouchSlop) {
        m_pan.state = Pan::Left;
        rejectTouch();
    }
    return false;
}

// PointerPanZoomUpdateEvent: panDelta is the update's delta (monodrag.dart:672-676)
void PlatformScroller::trackpadUpdate(double dy, double timestamp)
{
    if (!settlePending())
        return;
    m_pan.moved = true;
    m_pan.y += dy;
    m_panTracker.addPosition(timestamp, 0.0, m_pan.y);
    m_plainTracker.addPosition(timestamp, 0.0, m_pan.y);
    const double offset = m_drag ? m_drag->update(dy, timestamp) : 0.0;
    if (offset == 0.0)
        return;
    dragMoves();
    FrameLog::note(FrameLog::Drag);
    const double p = pixels();
    if (clamping()) {
        clampedMove(p - offset, 0.0, true);
    } else {
        scrollTo(p - applyPhysicsToUserOffset(p, minExtent(), maxExtent(), viewport(), offset,
                                              rate()));
    }
}

// PointerPanZoomEndEvent: DragGestureRecognizer._checkEnd (monodrag.dart:875-900) with the
// physics' fling limits (widgets/scrollable.dart:799-801), then ScrollDragController.end
bool PlatformScroller::trackpadEnd(double timestamp)
{
    m_pan = Pan();
    if (m_activity != Activity::Drag)
        return true; // a touch or a wheel took over
    const bool clamp = clamping();
    const VelocityEstimate estimate = clamp ? m_plainTracker.estimate(timestamp)
                                            : m_panTracker.estimate(timestamp);
    const double maxVelocity = !clamp && rate() == DecelerationRate::Fast ? kMaxFlingVelocityFast
                                                                          : kMaxFlingVelocity;
    return finishDrag(verticalFlingVelocity(
            estimate, clamp ? kMinFlingVelocity : kBouncingMinFlingVelocity, maxVelocity));
}

void PlatformScroller::trackpadMomentum(double timestamp)
{
    if (!m_pan.moved && m_pan.held) {
        // the ScrollBegin was the start of the momentum of the gesture before, which has
        // flung already: its fling goes on with its own time base, as if it was not held
        Pan::Held held = std::move(*m_pan.held);
        m_pan = Pan();
        m_pan.state = Pan::Lifted;
        m_fastRate = held.fast;
        setActivity(Activity::Ballistic, held.ignorePointer);
        m_sim = std::move(held.sim);
        m_simStart = held.start;
        m_simLastT = held.lastT;
        m_heldVelocity = 0.0;
        if (!m_testMode)
            startClock();
        return;
    }
    if (m_pan.state == Pan::Possible) {
        m_pan.state = Pan::Lifted;
        rejectTouch();
        return;
    }
    if (trackpadEnd(timestamp))
        m_pan.state = Pan::Lifted;
}

// ---------------------------------------------------------------- pressThrough
//
// The scroller stays the hit target over the content, so Qt Quick decides whether a press
// reaches it at all (a popup or a page above it takes the press first). A touch press it
// gets is held: accepted, so the content does not see it, and sent to the window again
// past every scroller when the press timeout ends or the finger lifts. A mouse press goes
// on to the content at once. The touch's moves come through the window filter (an event
// filter on the application, see WindowPointerFilter), which feeds the arena and takes the
// touch from the content's grabber when the drag wins.

// The window's pointer events reach the scrollers in the pressThrough mode through one event
// filter on the application, not through filters on the window: Qt runs a window's filters
// last installed first, and a filter installed after a scroller's that delivers the touch
// itself and consumes it would hide the touch from the scroller (no press held, no moves
// followed). Qt Quick Controls' overlay does that while a popup is open; it puts its filter
// on the window when the window's first popup is made (QQuickOverlay::eventFilter). The
// application's filters run before every filter on an object. It returns at the type check
// for every other event of the application.
class WindowPointerFilter : public QObject
{
public:
    static void add(PlatformScroller *scroller)
    {
        WindowPointerFilter *filter = instance();
        if (!filter)
            return;
        if (filter->m_scrollers.isEmpty()) {
            QCoreApplication::instance()->installEventFilter(filter);
            // the exact positions go into the touch before this filter sees it
            TouchPrecision::instance()->start();
        }
        filter->m_scrollers.append(scroller);
    }

    static void remove(PlatformScroller *scroller)
    {
        WindowPointerFilter *filter = s_instance;
        if (!filter || !filter->m_scrollers.removeOne(scroller))
            return;
        if (filter->m_scrollers.isEmpty())
            QCoreApplication::instance()->removeEventFilter(filter);
    }

    // for the tests (PlatformScroller's friends): how often the filter ran, and the
    // scrollers it serves
    static inline quint64 s_calls = 0;
    static qsizetype scrollerCount() { return s_instance ? s_instance->m_scrollers.size() : 0; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        ++s_calls;
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
        case QEvent::MouseButtonPress:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            break;
        default:
            return false;
        }
        if (!watched->isWindowType())
            return false;
        // a copy: a scroller may go away while one of them replays its press
        const QList<QPointer<PlatformScroller>> scrollers = m_scrollers;
        for (const QPointer<PlatformScroller> &scroller : scrollers) {
            if (scroller && scroller->m_filterWindow == watched)
                scroller->eventFilter(watched, event);
        }
        return false;
    }

private:
    explicit WindowPointerFilter(QObject *parent) : QObject(parent) { }

    static WindowPointerFilter *instance()
    {
        if (!s_instance && QCoreApplication::instance())
            s_instance = new WindowPointerFilter(QCoreApplication::instance());
        return s_instance;
    }

    static inline QPointer<WindowPointerFilter> s_instance;
    QList<QPointer<PlatformScroller>> m_scrollers;
};

quint64 PlatformScroller::pointerFilterCalls()
{
    return WindowPointerFilter::s_calls;
}

qsizetype PlatformScroller::pointerFilterScrollers()
{
    return WindowPointerFilter::scrollerCount();
}

void PlatformScroller::setFilterWindow(QQuickWindow *window)
{
    if (window == m_filterWindow)
        return;
    m_pressTimer.stop();
    m_heldPress.reset();
    m_pendingPress.reset();
    if (m_filterWindow)
        WindowPointerFilter::remove(this);
    m_filterWindow = window;
    if (window)
        WindowPointerFilter::add(this);
}

void PlatformScroller::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange && m_pressThrough) {
        const QPointer<PlatformScroller> self(this); // a move may delete this item (setPixels)
        cancelTouch();
        if (self)
            setFilterWindow(value.window);
    }
    // Qt Quick takes the pointer from hidden items, but the window filter would go on with it
    if (change == ItemVisibleHasChanged && !value.boolValue && m_touch.filtered)
        cancelTouch();
}

void PlatformScroller::syncCatcher()
{
    if (!m_pressThrough || !m_target) {
        if (m_catcher)
            m_catcher->setVisible(false);
        return;
    }
    if (!m_catcher)
        m_catcher = new PressCatcher(this);
    m_catcher->setParentItem(m_target); // below the content item, which has z 0
    m_catcher->setVisible(true);
    m_catcher->setSize(m_target->size());
}

bool PlatformScroller::catchesPress() const
{
    return m_pressThrough && m_touch.filtered && m_touch.state == Touch::Possible;
}

namespace {

// A pointer handler that can take a press. Its QObject parent is the item whose events it
// gets, also when it was attached from outside (QQuickPointerHandler::setParentItem).
bool isPressHandler(const QObject *object)
{
    return object->inherits("QQuickPointerHandler") && !object->inherits("QQuickHoverHandler")
            && !object->inherits("QQuickWheelHandler") && object->property("enabled").toBool();
}

// Whether the item itself could take a press at pos. What it accepts is all the public API
// tells; where that is not the whole answer, the item counts as taking it. So does an item
// with any pointer handler at all, also one that takes no press: Qt makes it accept every
// mouse button (QQuickItemPrivate::addPointerHandler), as if it were a MouseArea.
bool takesPress(const QQuickItem *item, QPointF pos)
{
    const Qt::MouseButtons buttons = item->acceptedMouseButtons();
    if (!item->acceptTouchEvents() && !buttons)
        return false;
    if (item->inherits("QQuickMouseArea"))
        return item->property("enabled").toBool(); // its own, not the item's
    // a Text accepts the left button for its links only (QQuickText::mousePressEvent)
    if (item->inherits("QQuickText") && !item->acceptTouchEvents() && buttons == Qt::LeftButton) {
        QString link;
        const bool asked = QMetaObject::invokeMethod(const_cast<QQuickItem *>(item), "linkAt",
                                                     Q_RETURN_ARG(QString, link),
                                                     Q_ARG(qreal, pos.x()), Q_ARG(qreal, pos.y()));
        return !asked || !link.isEmpty();
    }
    return true;
}

// Whether a press at scenePos would reach a pointer handler of the item, or the item itself
// unless it is in `passive`, or anything inside it. The same conditions as Qt Quick's choice of the
// targets of a press (QQuickDeliveryAgentPrivate::eventTargets and pointerTargets, Qt 6.11.3),
// but for the ones that need private API, which leave an item in here that Qt would skip.
bool hasPressTarget(const QQuickItem *item, QPointF scenePos, const QList<const QQuickItem *> &skip,
                    const QList<const QQuickItem *> &passive)
{
    if (!item->isVisible() || !item->isEnabled() || skip.contains(item))
        return false;
    const QPointF pos = item->mapFromScene(scenePos);
    const bool inside = item->contains(pos);
    if (inside && !passive.contains(item) && takesPress(item, pos))
        return true;
    const QObjectList &objects = item->children();
    for (const QObject *object : objects) {
        if (!isPressHandler(object))
            continue;
        const qreal margin = object->property("margin").toReal();
        if (inside || (margin > 0 && QRectF(QPointF(0, 0), item->size())
                                             .adjusted(-margin, -margin, margin, margin)
                                             .contains(pos))) {
            return true;
        }
    }
    if (item->clip() && !inside)
        return false;
    const QList<QQuickItem *> children = item->childItems();
    return std::any_of(children.begin(), children.end(), [&](const QQuickItem *child) {
        return hasPressTarget(child, scenePos, skip, passive);
    });
}

// Whether the item can scroll sideways by a finger. By name: QQuickFlickable has no public header.
bool scrollsSideways(const QQuickItem *item)
{
    constexpr int verticalFlick = 2; // Flickable.VerticalFlick
    return item->inherits("QQuickFlickable") && item->property("interactive").toBool()
            && item->property("flickableDirection").toInt() != verticalFlick
            && item->property("contentWidth").toReal() + item->property("leftMargin").toReal()
                            + item->property("rightMargin").toReal()
                    > item->width();
}

bool scrollsSidewaysAt(const QQuickItem *item, QPointF scenePos, bool mouse)
{
    if (!item->isVisible() || !item->isEnabled())
        return false;
    const bool inside = item->contains(item->mapFromScene(scenePos));
    if (inside && scrollsSideways(item)
        && (!mouse || item->acceptedMouseButtons().testFlag(Qt::LeftButton))) {
        return true;
    }
    if (item->clip() && !inside)
        return false;
    const QList<QQuickItem *> children = item->childItems();
    return std::any_of(children.begin(), children.end(), [&](const QQuickItem *child) {
        return scrollsSidewaysAt(child, scenePos, mouse);
    });
}

bool isTextInput(const QObject *object)
{
    return object->inherits("QQuickTextInput") || object->inherits("QQuickTextEdit");
}

// A text input of Qt Quick (TextInput, TextEdit, and what derives from them: TextField and
// TextArea of Qt Quick Controls), visible and enabled, under scenePos in item's subtree. Its
// own long press and selection gestures start at the press, as a UITextView's recognizers see
// the touch at once although its scroll view delays touchesBegan.
bool hasTextInputAt(const QQuickItem *item, QPointF scenePos)
{
    const QList<QQuickItem *> children = item->childItems();
    return std::any_of(children.begin(), children.end(), [&](const QQuickItem *child) {
        if (!child->isVisible() || !child->isEnabled())
            return false;
        const bool inside = child->contains(child->mapFromScene(scenePos));
        if (inside && isTextInput(child))
            return true;
        if (child->clip() && !inside)
            return false;
        return hasTextInputAt(child, scenePos);
    });
}

} // namespace

bool PlatformScroller::pressIsContested(QPointF scenePos) const
{
    // The Flickable accepts presses itself, but is not interactive, and its content item accepts
    // the mouse as soon as it has a handler, also one given to the Flickable, which lands there;
    // it does nothing with a press. Of both only the handlers and what is in them count.
    if (hasPressTarget(m_target, scenePos, { this, m_catcher }, { m_target, m_content }))
        return true;
    for (const QQuickItem *item = m_target->parentItem(); item; item = item->parentItem()) {
        if (item->filtersChildMouseEvents()) {
            const auto *rival = qobject_cast<const PressRival *>(item);
            if (!rival || rival->mayTakePressAt(scenePos))
                return true;
        }
        const QObjectList &objects = item->children();
        if (std::any_of(objects.begin(), objects.end(), isPressHandler))
            return true;
    }
    return false;
}

// Qt delivers a press to the items under it from the top, each one's handlers first, so a
// handler above this item (in the window's overlay) has its passive grab when the press
// arrives here. A DragHandler keeps it until it takes the touch or the touch ends. Qt stops
// at the target that accepts the press, so a handler on an ancestor of this item (a bottom
// sheet's, a page's) never gets one: it counts as a rival of the press only, as before
// (pressIsContested), and a list in a sheet scrolls as it did.
bool PlatformScroller::hasDragContender(const QPointerEvent *event, const QEventPoint &point) const
{
    const QList<QPointer<QObject>> grabbers = event->passiveGrabbers(point);
    return std::any_of(grabbers.begin(), grabbers.end(), [this](const QPointer<QObject> &g) {
        return g && g != this && g != m_catcher && g->inherits("QQuickDragHandler")
                && g->property("enabled").toBool();
    });
}

const PageScroller *PlatformScroller::pagesAround(QPointF scenePos) const
{
    for (const QQuickItem *item = m_target->parentItem(); item; item = item->parentItem()) {
        const auto *pages = qobject_cast<const PageScroller *>(item);
        if (pages && pages->mayTakePressAt(scenePos))
            return pages;
    }
    return nullptr;
}

bool PlatformScroller::hasSidewaysList(const QQuickItem *target, QPointF scenePos, bool mouse)
{
    const QList<QQuickItem *> children = target->childItems();
    return std::any_of(children.begin(), children.end(), [&](const QQuickItem *child) {
        return scrollsSidewaysAt(child, scenePos, mouse);
    });
}

namespace {

// a marked item (attached) that is visible, enabled, inside `target` and under scenePos
bool marksPressAt(const QList<PlatformScrollerAttached *> &marked, const QQuickItem *target,
                  QPointF scenePos)
{
    return std::any_of(marked.begin(), marked.end(), [&](const PlatformScrollerAttached *a) {
        const QQuickItem *item = a->item();
        // visible and enabled are the effective values (an ancestor hidden or disabled)
        return item && item->isVisible() && item->isEnabled() && target->isAncestorOf(item)
                && item->contains(item->mapFromScene(scenePos));
    });
}

} // namespace

bool PlatformScroller::dragsSidewaysAt(QPointF scenePos) const
{
    return marksPressAt(PlatformScrollerAttached::markedSideways(), m_target, scenePos);
}

bool PlatformScroller::pressesAtOnce(QPointF scenePos) const
{
    if (marksPressAt(PlatformScrollerAttached::marked(), m_target, scenePos))
        return true;
    // text inputs need no mark
    return hasTextInputAt(m_target, scenePos);
}

// Called by WindowPointerFilter for every pointer event the window gets, before the window's
// own filters: it allocates nothing but the copy of a touch press inside this item, and
// returns early for anything this scroller does not follow. It never consumes an event.
// Its points are read with position(), never scenePosition(): QEventPoint documents the
// scene position as "relative to QQuickWindow if handled in QQuickItem::event()", and before
// that a touch point's scene position is the global one (QGuiApplication: "make the *scene*
// position the same as the *global* position"; QQuickDeliveryAgent::translateTouchEvent()
// rewrites it at delivery), while position() is relative to the receiver, the window.
bool PlatformScroller::eventFilter(QObject *watched, QEvent *event)
{
    bool mouse = false;
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        break;
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
        mouse = true;
        break;
    default:
        return false;
    }
    if (watched != m_filterWindow || s_replaying)
        return false;
    // the copy of the last press: still here, so this item was not hit by it
    m_pendingPress.reset();
    auto *pe = static_cast<QPointerEvent *>(event);
    // A replayed touch event (TouchPrecision::isReplay): a press that an item in the content
    // held back and sends again (a style's row, with the original point and timestamp), or
    // the release that goes with it. The finger was followed when it came; the copy goes to
    // the content as it is, with no arena of its own and no hold (pressThroughTouch), and its
    // release ends nothing here. Read here and not in touchEvent(), for the event that the
    // correction's filter classified. A touch that a host forwards (QQuickWidget) is no
    // replay and is followed; a cancel never is one.
    if (!mouse && TouchPrecision::instance()->isReplay(static_cast<QTouchEvent *>(event))) {
        m_replayedPress = event->type() == QEvent::TouchBegin;
        return false;
    }
    m_replayedPress = false;
    // a mouse event made from a touch: the touch itself is followed
    if (mouse && pe->pointingDevice()->type() == QInputDevice::DeviceType::TouchScreen)
        return false;
    if (!m_touch.filtered || m_touch.state == Touch::None) {
        // a lone finger's press inside this item is copied before Qt Quick delivers it, so
        // pressThroughTouch() can hold it if the press reaches this item
        if (event->type() == QEvent::TouchBegin && pe->pointCount() == 1 && isVisible()
            && QQuickItem::contains(mapFromScene(pe->point(0).position()))) {
            m_pendingPress.reset(pe->clone());
        }
        return false;
    }
    if (mouse != (m_touch.id == m_mouseTouchId) || pe->pointingDevice() != m_touch.device)
        return false;
    if (mouse) {
        const auto *me = static_cast<QMouseEvent *>(event);
        // a move with the button up is no part of the press that is followed
        if (event->type() == QEvent::MouseMove && !me->buttons().testFlag(Qt::LeftButton))
            return false;
        // a second press: the release of the first went elsewhere and will not come
        if (event->type() == QEvent::MouseButtonPress && me->button() == Qt::LeftButton) {
            cancelFilteredTouch();
            return false;
        }
    }
    if (event->type() == QEvent::TouchCancel) {
        cancelFilteredTouch();
        return false;
    }
    const QEventPoint *point = nullptr;
    for (const QEventPoint &p : pe->points()) {
        if (mouse || p.id() == m_touch.id) {
            point = &p;
            break;
        }
    }
    // another finger: the held press goes first, so its events keep their order
    if (m_heldPress && pe->pointCount() > 1 && !replayPress())
        return false;
    if (!point)
        return false;
    const Finger exact = mouse ? Finger { QPointF(), double(point->timestamp()) } : finger(*point);
    const double timestamp = exact.timestamp;
    const QPointF pos = mapFromScene(point->position() + exact.offset);
    switch (point->state()) {
    case QEventPoint::Updated: {
        if (m_touch.state != Touch::Possible) {
            pointerMove(pos, timestamp); // nothing for a touch left to the content (Done)
            return false;
        }
        // an item in the content holds the touch: the drag's win as the last member left
        // waits for that item's answer to this move
        bool deferLastMember = false;
        if (!m_heldPress) {
            QObject *grabber = pe->exclusiveGrabber(*point);
            if (grabber && grabber != this && grabber != m_catcher) {
                if (keepsGrab(grabber)) {
                    leaveTouch(timestamp);
                    return false;
                }
                deferLastMember = true;
            } else if (m_touch.tap && pe->passiveGrabbers(*point).isEmpty()) {
                m_touch.tap = false; // the content took nothing: the drag is alone
            }
        }
        m_touch.contender = hasDragContender(pe, *point);
        const QPointer<PlatformScroller> self(this); // a move may delete this item (setPixels)
        pointerMove(pos, timestamp, deferLastMember, exact.offset);
        if (!self)
            return false;
        if (m_touch.state == Touch::Dragging || m_touch.state == Touch::Edge)
            stealTouch(pe, *point);
        else if ((m_touch.state == Touch::Done || m_touch.rowAnswer) && m_heldPress)
            replayPress(); // left to a list or a row in the content, which gets this move next
        return false;
    }
    case QEventPoint::Released: {
        // a press still held reaches the content first, then this release follows it
        if (m_heldPress && !replayPress())
            return false;
        if (m_touch.state == Touch::Done) {
            m_touch.state = Touch::None;
            return false;
        }
        // the drag's win waited for the grabber's answer to the last move: a grabber that
        // kept its grab gets its release, any other loses the touch as it would have on
        // that move (no click), and the drag ends at once. The same for a row marked
        // sidewaysDrag that is still a member (neither axis past the slop) after the tap gave
        // up on the travel's length: without the mark the vertical drag would be the last
        // member there, waiting for the grabber's answer (no click for a diagonal nudge).
        const bool rowStillIn = m_touch.sidewaysRow && !m_touch.tap && !m_touch.edge
                && !m_touch.pages && !m_touch.contender;
        if (m_touch.state == Touch::Possible && (m_touch.lastMemberDeferred || rowStillIn)
            && !keepsGrab(pe->exclusiveGrabber(*point))) {
            if (!startDrag(timestamp))
                return false;
            stealTouch(pe, *point);
        }
        pointerUp(pos, timestamp);
        return false;
    }
    default:
        return false;
    }
}

bool PlatformScroller::pressThroughTouch(QTouchEvent *event)
{
    if (s_replaying) { // a replayed press goes on to the content
        event->ignore();
        return true;
    }
    if (m_replayedPress && event->type() == QEvent::TouchBegin) {
        // a press another item replays (eventFilter): on to the content, nothing held, no
        // arena; the touch it belongs to was followed, or left alone, when it came
        m_replayedPress = false;
        event->ignore();
        return true;
    }
    if (m_touch.filtered && m_touch.state != Touch::None) {
        // the window filter follows this touch; this item is its grabber. Another finger that
        // lands is for the content, unless the first one scrolls or swipes back.
        event->setAccepted(m_touch.state == Touch::Dragging || m_touch.state == Touch::Edge);
        return true;
    }
    // Qt gives a cancel the points that are down, one that has not moved yet as Pressed
    if (event->type() == QEvent::TouchCancel)
        return false;
    const QEventPoint *press = nullptr;
    for (const QEventPoint &p : event->points()) {
        if (p.state() == QEventPoint::Pressed)
            press = &p;
    }
    if (!press)
        return false;
    const Finger exact = finger(*press);
    const QPointF pos = mapFromScene(press->scenePosition() + exact.offset);
    if (!QQuickItem::contains(pos))
        return false; // the edge strip outside this item: as without pressThrough
    std::unique_ptr<QPointerEvent> copy = std::move(m_pendingPress);
    if (!pointerDown(pos, exact.timestamp, true, hasDragContender(event, *press),
                     exact.offset)) {
        // the content ignores pointers: the press stops here, the rows and what lies below
        // the list do not get it (Flutter's IgnorePointer over the page); nothing is held
        event->accept();
        return true;
    }
    m_touch.id = press->id();
    m_touch.device = event->pointingDevice();
    m_touch.filtered = true;
    if (m_touch.state != Touch::Possible || !m_touch.tap) {
        // the drag won at touch down, or the content ignores pointers (a fling runs): the
        // content never sees this touch
        event->accept();
        return true;
    }
    if (copy && event->type() == QEvent::TouchBegin && copy->point(0).id() == press->id()
        && !m_touch.refused && !pressesAtOnce(press->scenePosition())) {
        // held until the press timeout or the lift; accepted, so the content does not get
        // it now, and this item holds the grab
        m_heldPress = std::move(copy);
        // Qt's default, the coarse timer, may be 5 % off, also too early
        m_pressTimer.start(int(std::max<qreal>(0, m_pressTimeout)), Qt::PreciseTimer, this);
        event->accept();
        return true;
    }
    // a finger that joins others, a press on a marked item (pressAtOnce), or on content that
    // cannot be dragged: no timeout,
    // the content gets it now and the window filter follows it
    event->ignore();
    return true;
}

void PlatformScroller::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == m_pressTimer.timerId())
        replayPress();
    else
        QQuickItem::timerEvent(event);
}

// Flutter's tap recognizer sends its tap down when the deadline passes or when the arena
// is swept at the up (recognizer.dart:690-691, tap.dart:343-353, arena.dart:157-178)
bool PlatformScroller::replayPress()
{
    m_pressTimer.stop();
    const std::unique_ptr<QPointerEvent> press = std::move(m_heldPress);
    QQuickWindow *window = m_filterWindow;
    if (!press || !window)
        return true;
    const QPointer<PlatformScroller> self(this);
    s_replaying = true;
    // this item's grab from holding the press goes first, so the content can take it
    const QEventPoint &point = press->point(0);
    if (press->exclusiveGrabber(point) == this)
        press->setExclusiveGrabber(point, nullptr);
    // Pointer handlers under the finger have had the press already and watch the touch. The window
    // takes their grabs when a press comes, and by that moves the point of this very event to the
    // place in the handler's item (QQuickWindow::event and QQuickDeliveryAgentPrivate::
    // onGrabChanged, Qt 6.11.3): the press would go elsewhere. So they go here, with another event.
    QTouchEvent release(QEvent::TouchBegin, press->pointingDevice(), press->modifiers(),
                        { QEventPoint(point.id(), point.state(), point.position(),
                                      point.globalPosition()) });
    release.clearPassiveGrabbers(release.point(0));
    if (!self) { // a handler's grabChanged may run anything
        s_replaying = false;
        return false;
    }
    {
        const TouchPrecision::Replaying replaying; // a replay for TouchPrecision too
        QCoreApplication::sendEvent(window, press.get());
    }
    s_replaying = false;
    return !self.isNull();
}

bool PlatformScroller::replaying()
{
    return s_replaying;
}

void PlatformScroller::stealTouch(QPointerEvent *event, const QEventPoint &point)
{
    // a held press is dropped: the content never saw the touch, and this item holds it
    m_pressTimer.stop();
    m_heldPress.reset();
    // the content's grabber gets its ungrab (a Button: canceled, no click)
    if (event->exclusiveGrabber(point) != this)
        event->setExclusiveGrabber(point, this);
}

bool PlatformScroller::keepsGrab(const QObject *grabber) const
{
    if (!grabber || grabber == this || grabber == m_catcher)
        return false;
    const auto *item = qobject_cast<const QQuickItem *>(grabber);
    if (!item)
        return true;
    // A text input under a finger keeps it only with keepTouchGrab (a long press that selects,
    // texttaps_p.h), as a finger's vertical drag on a UITextView scrolls its scroll view. Its
    // keepMouseGrab is for a mouse's selection drag, but it is set under a finger, too: a
    // TextEdit is made with it set when it selects by mouse (Qt 6.11.3, qquicktextedit.cpp,
    // QQuickTextEditPrivate::init and setSelectByMouse), and on Qt Quick Controls' TextArea,
    // whose press handler holds the press back (qquickpresshandler.cpp), it stays set through a
    // finger's whole drag (pressthroughtest.cpp, textFieldVerticalDragScrolls)
    if (m_touch.id != m_mouseTouchId && isTextInput(item))
        return item->keepTouchGrab();
    return item->keepTouchGrab() || item->keepMouseGrab();
}

void PlatformScroller::leaveTouch(double timestamp)
{
    if (pointerCancel(timestamp))
        m_touch.state = Touch::Done; // until the finger lifts: one finger at a time
}

void PlatformScroller::cancelFilteredTouch()
{
    m_pressTimer.stop();
    m_heldPress.reset();
    if (pointerCancel(m_touch.lastTimestamp))
        m_touch.state = Touch::None;
}

// Qt Quick Controls show a Flickable's scroll indicator and scroll bar while it moves; the
// target does not move by itself here, so the scroller sets them active while it drags or
// flings (a spring back included). Their style fades them. They update `active` only when
// the Flickable's moving changes (a scroll bar also on its own press and hover), so the
// value set here stays.
void PlatformScroller::syncIndicators()
{
    // a drag that won at the touch down may never move: a tap shows no indicator
    const bool active = m_pressThrough && m_target
            && (m_activity == Activity::Ballistic
                || (m_activity == Activity::Drag && m_dragMoved));
    if (active == m_indicatorsActive)
        return;
    m_indicatorsActive = active;
    if (!m_target)
        return;
    for (QQuickItem *child : m_target->childItems()) {
        if ((child->inherits("QQuickScrollIndicator") || child->inherits("QQuickScrollBar"))
            && child->property("orientation").toInt() == Qt::Vertical) {
            child->setProperty("active", active);
        }
    }
}

void PlatformScroller::dragMoves()
{
    if (m_dragMoved)
        return;
    m_dragMoved = true;
    syncIndicators();
}

// ---------------------------------------------------------------- pressAtOnce

PlatformScrollerAttached *PlatformScroller::qmlAttachedProperties(QObject *object)
{
    return new PlatformScrollerAttached(object);
}

PlatformScrollerAttached::PlatformScrollerAttached(QObject *parent)
    : QObject(parent), m_item(qobject_cast<QQuickItem *>(parent))
{
}

PlatformScrollerAttached::~PlatformScrollerAttached()
{
    marked().removeOne(this);
    markedSideways().removeOne(this);
}

QList<PlatformScrollerAttached *> &PlatformScrollerAttached::marked()
{
    static QList<PlatformScrollerAttached *> list;
    return list;
}

QList<PlatformScrollerAttached *> &PlatformScrollerAttached::markedSideways()
{
    static QList<PlatformScrollerAttached *> list;
    return list;
}

void PlatformScrollerAttached::mark(QList<PlatformScrollerAttached *> &list, bool on,
                                    const char *property)
{
    if (!m_item) {
        if (on)
            qWarning("PlatformScroller.%s: only an Item can be marked", property);
    } else if (on) {
        list.append(this);
    } else {
        list.removeOne(this);
    }
}

void PlatformScrollerAttached::setPressAtOnce(bool on)
{
    if (on == m_pressAtOnce)
        return;
    m_pressAtOnce = on;
    mark(marked(), on, "pressAtOnce");
    emit pressAtOnceChanged();
}

void PlatformScrollerAttached::setSidewaysDrag(bool on)
{
    if (on == m_sidewaysDrag)
        return;
    m_sidewaysDrag = on;
    mark(markedSideways(), on, "sidewaysDrag");
    emit sidewaysDragChanged();
}

} // namespace NativeExtras
