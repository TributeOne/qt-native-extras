// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior,
// constants and formulas of Flutter 3.41.7's scroll gestures and gesture arena (drag start, slop,
// overscroll friction, fling), of its Android scroll position (edges, stretch overscroll) and
// of its trackpad scrolling on macOS (pan-zoom drags, the fast deceleration rate).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#pragma once

#include "flutterphysics.h"

#include <functional>
#include <memory>
#include <QBasicTimer>
#include <QMetaProperty>
#include <QPointer>
#include <QQuickItem>
#include <QWheelEvent>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

class EditMenuWhileScrolling;
class PageScroller;
class PlatformScrollerAttached;
class PressCatcher;
class StretchTransform;
class WindowPointerFilter;

// Scrolls a Flickable/ListView like a Flutter Scrollable, with one of two behaviors
// (`physics`, see flutterphysics.h):
//
// - Bouncing, Flutter's on iOS: BouncingScrollPhysics. The content follows the finger past
//   its edges with friction and springs back.
// - Clamping, Flutter's on Android: ClampingScrollPhysics with its own fling and velocity
//   tracker, no start threshold and no carried momentum. The content stops at its edges;
//   a drag or a fling that runs into one stretches it instead, by the amount of Flutter's
//   StretchingOverscrollIndicator. The stretch is drawn as Flutter draws it without shader
//   filters: a scale of the target's content item along the scroll axis, around the edge
//   of the viewport the content is pulled from. With Impeller, which is what Flutter
//   uses on Android, a shader spreads the same stretch unevenly over the viewport; that is
//   not ported. The stretched content reaches up to 3.2 % of the viewport beyond the
//   target's far edge, so a target that does not fill the window should clip.
//
// It sits as a transparent layer over `target` (reparented there),
// takes every touch, mouse and wheel event over it and sets the target's contentY; the
// target itself runs with interactive: false. A finger, a stylus, a trackpad and the wheel
// scroll. The mouse does not drag the content, as in Flutter (ScrollBehavior.dragDevices); what
// is in the list keeps it, and the edge strip takes it.
//
// With `pressThrough` the content's own items (buttons, delegates with handlers) get the
// presses and give their own feedback; the scroller takes a touch only when its drag wins,
// as Flickable steals from its children:
// - A press where nothing would take it goes to the drag at once, as in Flutter, whose drag
//   recognizer is then alone in the arena: the drag wins at the touch down, the first move
//   counts in full, and the content never sees the touch. "Nothing" follows Qt Quick's own
//   choice of who is offered a press: no visible and enabled item of the list under the
//   finger accepts touch or mouse buttons or has an enabled pointer handler (one attached
//   from outside is the item's all the same). A Text counts only on a link. An item that
//   accepts presses and then ignores them counts, and so does one with any handler, a
//   HoverHandler too: Qt makes such an item accept the mouse. The list itself and its content
//   item count only with a handler that can take a press.
//   No rival may surround the list either: an ancestor with a child event filter (a
//   SwipeView, a MouseArea, the overlay of a Drawer or a Popup) or a pointer handler other
//   than HoverHandler and WheelHandler. Qt Quick 3D scenes in the list are not looked into.
//   In the edge strip the edge drag still competes, and a PageScroller around the list always
//   does, in every mode and for a trackpad, too: then the finger has to go 18 lp up or down.
//   In every other case the press is held:
// - A finger's press that reaches the layer (nothing above it in the window took it) is
//   held for Flutter's kPressTimeout (100 ms): accepted by the layer, then sent to the
//   window again, past every PlatformScroller, when the timeout ends or the finger lifts
//   first (the lift follows it). If the drag wins first, the content never sees the touch.
//   Moves while the press is held go to the layer only. A finger that lands while others
//   are down is not held, and one that lands while a press is held sends that press first.
// - A mouse press goes on to the content at once, and the content keeps it, but for the edge
//   drag. A press of a stylus that comes as a mouse press goes on at once, too; if the drag
//   wins, the content loses it.
// - A filter on the window's events follows the touch from there (an event filter on the
//   application, so that it runs before every filter on the window, such as the one of
//   Qt Quick Controls' overlay while a popup is open): it feeds the moves to the
//   arena and, when the vertical or the edge drag wins, makes this item the exclusive
//   grabber, so the content's grabber gets its ungrab (a Button: canceled, no click). It
//   leaves a touch whose grabber keeps its grab (keepTouchGrab, keepMouseGrab) or is an
//   input handler, as Flickable does. If nothing in the content took the press, the drag
//   is alone and wins at the first move. When an item in the content holds the touch and
//   the drag would win only because the tap gave up (the travel passed the slop, but not
//   vertically), the move still reaches that item first and the drag decides at the
//   touch's next event, before Qt Quick delivers it: an item that keeps its grab by then
//   keeps the touch; any other loses it then, one event later than the slop (at a release,
//   too: canceled, no click). Vertical travel past the slop wins at once.
// - An empty item below the content takes a press the content did not take, so it stops
//   in the scrollable (Flutter hit-tests a Scrollable as opaque).
// - A press while a fling runs in range reaches nothing and holds the fling, until the fling is
//   slower than 50 lp/s and slowing down: then the press reaches the content and holds the list
//   where it is (deliberate deviation from Flutter, contentIgnoresPointer()).
// - While it drags or flings, the target's vertical ScrollIndicator and ScrollBar are
//   active, so their style shows them (a drag from its first movement on). A ScrollBar
//   works out `active` again itself when it is hovered or pressed or no longer is (Qt 6.11),
//   so then it may hide while the list still scrolls.
// - The content's long press counts from the replayed press, with Qt's press-and-hold
//   interval (QStyleHints), not Flutter's kLongPressTimeout: that is the control's. A text
//   input is the exception, below.
//
// - While contentIgnored, a press over the content stops at the layer: nothing is held or
//   replayed, and neither the content nor what lies below the list gets it.
// - A finger's press inside an item marked with the attached property
//   PlatformScroller.pressAtOnce is not held: it goes on to the content at once, as a mouse
//   press does, and the window filter follows the touch as above. This is for a drag handle
//   in a row (Flutter's ReorderableDragStartListener), which needs the press before the
//   finger moves:
//
//       MouseArea {
//           preventStealing: true          // keeps its grab: the list never scrolls from here
//           PlatformScroller.pressAtOnce: true
//       }
//
//   A press on a text input (TextInput, TextEdit and what derives from them, TextField and
//   TextArea of Qt Quick Controls) goes on at once without a mark, so its long press (the
//   loupe, a word's selection) comes at its threshold from the touch, as over a UITextView,
//   whose recognizers see the touch at once. A vertical drag that starts there still scrolls
//   the list, as from a marked item that keeps no grab: under a finger a text input keeps the
//   touch only with keepTouchGrab, as it does while a long press holds it.
//
//   A control with its own horizontal gesture in a row (a Slider, an item swiped
//   sideways) needs the mark too: without it the press is held, and the vertical drag
//   wins once the tap gives up, before the control has seen the touch. A marked Slider
//   keeps its grab from the move that passes its own drag threshold (QQuickSlider), which
//   reaches it before the drag decides, as above. If one move passes the vertical slop
//   while also passing the control's threshold (a diagonal swipe), the list wins here;
//   Flutter's control would win with its deeper horizontal recognizer.
//
//   An item that starts a sideways drag of its own (a row swiped sideways to reveal actions)
//   is marked with the attached property PlatformScroller.sidewaysDrag as well:
//
//       Item {                               // the row, which drags itself sideways
//           PlatformScroller.pressAtOnce: true
//           PlatformScroller.sidewaysDrag: true
//       }
//
//   A press inside it makes it a sideways member of the arena, like the horizontal drag
//   recognizer it would have in Flutter. Without the mark the tap gives up on the travel's
//   length, so a slow swipe that drifts by a point as it reaches 18 lp sideways leaves the
//   vertical drag as the last member, and it wins a move before the row passes its slop.
//   With it the row leaves the arena on the move whose sideways travel passes 18 lp, the one
//   on which it starts its drag; the vertical drag, then the last member, waits for its
//   answer. The row's contract: it takes the press, so that it is the touch's exclusive
//   grabber, and sets keepTouchGrab (or keepMouseGrab) on a later move, once its own
//   threshold is passed; it gets the touch on the first move that finds the grab kept. The
//   wait goes on over as many moves as it takes (a row that decides a frame late, or that
//   Qt Quick's touch compression gives every other move), until the vertical travel passes
//   18 lp: then the vertical drag takes the touch and the row is canceled, so a row that
//   refuses (a side it has nothing to reveal on) leaves no touch to nobody; at a release
//   before that the row is canceled without a click. The vertical drag wins a tie (a move
//   that passes 18 lp both ways, a diagonal at 45 degrees), as without the mark. The item
//   counts as for pressAtOnce. With the mark alone the press is held as usual, and goes to
//   the row first once its travel passes the slop, where the row is alone with the
//   vertical drag (not inside a PageScroller, in the edge strip or beside a drag contender:
//   there it waits for the press timeout). A release before either axis passed 18 lp, after
//   the tap gave up on the travel's length, goes to the drag as without the mark (no click).
//   A press that the row holds back itself and sends to the window again (a replay,
//   TouchPrecision::isReplay) goes to the content with no arena and no hold; touches that a
//   host forwards (QQuickWidget) are followed as any. No effect on a mouse or a stylus that
//   comes as a mouse event. See docs/decisions/0043.
//
//   A Flickable in the content that can scroll sideways (a horizontal ListView, the bar of
//   tabs that do not fit) needs no mark: it competes like the horizontal recognizer it has in
//   Flutter. Once the finger has travelled 18 lp sideways, the press goes to the content and the
//   touch is left to it, also if the same move passed 18 lp vertically; the vertical drag wins
//   on its own axis only. The Flickable counts while it is visible, enabled and interactive and
//   wider inside than outside, for the mouse only if it accepts the left button.
//
//   The item counts while it is visible and enabled and lies inside the target; whether
//   another item above it under the finger takes the press is not checked. An item that
//   does not keep its grab loses the touch when the vertical drag wins, as a mouse press
//   does. No effect without pressThrough, and none on the mouse.
//
// tapEnabled and tapped() do not apply in this mode; the edge strip, cancelTouch()
// and the wheel behave as without it.
//
// On iOS the menu the system shows at a text field in the list (Paste, Select) goes while the
// list scrolls and comes back at the field's new place, as in Flutter. Once the app has a
// scroller, the menu also leaves out, at every field, what does nothing there: Select and
// Select All without text, Copy and Cut for a password; and a tap outside the field that closes
// the menu also reaches what lies there (editmenu_p.h). Two quick taps of a finger in a field
// select a word and three the line or the paragraph, as in Flutter (texttaps_p.h); then the
// system's menu opens there, unless the field asks for none (Qt::ImhNoEditMenu). A finger held in
// a field without the focus gives it the focus and puts the caret at the finger, as in UIKit; only
// a read-only field gets the word. A field that draws its own selection controls
// (Qt::ImhNoTextHandles) is left alone at a long press.
//
// Gestures follow Flutter's arena for a Scrollable: the vertical drag recognizer competes
// with a tap recognizer when the touch lands on a content child (`tapEnabled`) and, when
// `edgeGestureEnabled`, with a horizontal drag in the left `edgeGestureWidth` strip. Alone
// it wins at touch down; otherwise the 18 lp touch slop decides (DragStartBehavior.start:
// the slop distance is dropped). A touch down always stops a running fling (hold); while a
// fling that started in range runs, the content ignores taps like Flutter's IgnorePointer, but
// not once it is slower than 50 lp/s and slowing down (deliberate deviation).
// When the edge drag and the vertical drag both pass the slop with the same move, the edge
// drag wins: its recognizer joined the arena first (the back gesture strip lies on top of
// the page) and so handles the move first.
//
// Wheel events: a trackpad scroll whose events carry phases (Qt's ScrollBegin, ScrollUpdate,
// ScrollEnd, which only macOS reports) is a drag like a finger's, as Flutter on macOS takes
// its PointerPanZoom events. ScrollBegin is the touch down: it stops a fling (hold), and the
// drag wins at once (nothing else takes a pan-zoom). ScrollUpdate moves the content by its
// pixelDelta with the overscroll friction; ScrollEnd is the lift: a fling or the spring
// back. The OS's momentum (ScrollMomentum) is dropped; the scroller flings itself. Under
// Bouncing the trackpad's drag and everything that follows from it until the next touch
// use the fast deceleration rate and the tracker of macOS (flutterphysics.h); the touch
// keeps iOS's. A trackpad drag does not ignore pointers, and neither does its fling. Qt
// reports the end of a gesture that has momentum in one of two ways, and both are taken:
// - its last ScrollUpdate is the momentum's start and the first ScrollMomentum follows:
//   that ScrollMomentum is the lift;
// - ScrollEnd, then a ScrollBegin for the momentum's start, then ScrollMomentum: such a
//   ScrollBegin that is followed by ScrollMomentum without a ScrollUpdate in between was
//   not a finger, and the fling it stopped goes on as if it had not been held.
// A wheel event without a phase (a mouse wheel) or a ScrollUpdate outside a gesture that
// began with ScrollBegin (the other platforms) moves the content within the edges, without
// physics, as Flutter's pointerScroll does. See docs/flutter-reference.md, section 18.
//
// The target's dimensions (originY, contentHeight, the margins, the height) are followed
// as Flutter's ScrollPosition.applyContentDimensions follows its extents: when an extent
// moves by more than 1e-3 or the viewport changes, a fling or a spring is rebuilt from where
// it is with its velocity (a fling goes on along the same curve, a spring aims at the new
// bound), an idle content out of range springs back, a drag or a hold goes on. A ListView
// with rows of different heights moves its originY and contentHeight all through a fling.
//
// Qt also moves the content itself. Every write of the scroller goes through
// QQuickFlickable::setContentY, which ends any movement of the Flickable, so a change of its
// dimensions puts an overscrolled content back onto its bound at once (Flickable's fixup in
// the Immediate mode: on a new contentHeight, in an item view's layout pass, on a header's
// geometry change), and rounds one in range to a whole pixel (Qt 6.11.3:
// qquickflickable.cpp:857-858, 2662-2664, 502-529; qquicklistview.cpp:1672;
// qquickitemview.cpp:1293-1304, 2098-2100). Left alone, a frame would show
// the content at the bound and the next one the overscroll again. So a change of contentY
// that the scroller did not write is judged while the scroller drags, holds or flings:
// - it lands exactly on the bound that the scroller's own position is past (the top for an
//   overscroll at the top, the bottom at the bottom): Qt's fixup. The scroller writes its
//   position back at once, inside the change's notification, so no frame shows the bound;
//   a write-back causes at most one more. (Clamping, which has no overscroll, keeps the bound.)
// - it rounds a position in range by less than 1 lp onto a whole pixel: Qt's rounding. The
//   scroller writes its position back at once as well (Flutter never rounds the position),
//   also under Clamping; an idle content keeps Qt's rounding.
// - anything else is not judged yet. In the item view's layout pass originY is
//   re-estimated before the new contentHeight is set, so the bottom bound read there is
//   off, and Qt's fixup onto its own bottom bound or its rounding would look like something
//   else. Such a change is pending and judged by the same rule, against the dimensions of
//   that moment, at the first of: a change of the dimensions (the same layout pass sets the
//   new contentHeight right after, before anything is drawn), the scroller's next own step
//   (a frame, a drag's move, a new touch or activity), or a queued call (a hold or a drag
//   without moves has no step). Nothing the scroller writes overtakes it, and a later
//   foreign change replaces it (the content is where the last one put it).
// - what is still neither is the application's move (positionViewAtIndex(), a contentY
//   write or binding), and it wins as Flutter's ScrollPosition.jumpTo: the activity ends at
//   that position, which springs back if it is out of range.
// The fixup in the layout pass runs before the item view sets its new contentHeight, so the
// dimensions do not tell it from the application's move, and no public API does. That
// leaves one gap: while the content is overscrolled, a move of the application onto that
// same bound (positionViewAtBeginning() during an overscroll at the top) keeps the
// scroller's spring, which ends at the same place about 0.3 to 0.5 s later instead of
// jumping there; during a finger's drag past the bound such a move waits for the lift. See
// docs/flutter-reference.md, section 7.2.
//
// Flings run on the shared FrameClock (frameclock.h).
class PlatformScroller : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    QML_ATTACHED(NativeExtras::PlatformScrollerAttached)
    Q_PROPERTY(QQuickItem *target READ target WRITE setTarget NOTIFY targetChanged)
    // Platform: Clamping on Android, Bouncing everywhere else. A fling that runs while this
    // changes goes on with its velocity under the new rules.
    Q_PROPERTY(Physics physics READ physics WRITE setPhysics NOTIFY physicsChanged FINAL)
    // Whether a finger or a trackpad can drag content that fits into the viewport; it then
    // bounces (Bouncing) or stretches (Clamping). False is Flutter's ScrollPhysics without
    // AlwaysScrollableScrollPhysics: while the content fits, its margins included, and rests
    // at its start, a drag and a wheel are refused and go to what lies around the target, and
    // with pressThrough a press reaches the content at once (nothing competes with it). A
    // touch is judged when it begins: content that grows during it scrolls from the next one
    // on. A drag ends when the content shrinks to fit and rests at its start at that moment.
    Q_PROPERTY(bool alwaysScrollable READ alwaysScrollable WRITE setAlwaysScrollable
                       NOTIFY alwaysScrollableChanged FINAL)
    // content children are tappable: a touch on one competes with a tap; see tapped()
    Q_PROPERTY(bool tapEnabled MEMBER m_tapEnabled NOTIFY tapEnabledChanged)
    // presses reach the content's own items; the scroller takes a touch only when its drag
    // wins (see the class comment). tapEnabled and tapped() do not apply then.
    Q_PROPERTY(bool pressThrough READ pressThrough WRITE setPressThrough
                       NOTIFY pressThroughChanged FINAL)
    // how long a touch's press is held from the content in pressThrough mode before it reaches
    // it (ms): Flutter's press timeout, 100, by default. An app may hold presses longer, as
    // UIScrollView holds a touch until its own timer fires (delaysContentTouches). Taken at
    // touch down; 0 or less passes the press at the next event loop turn.
    Q_PROPERTY(qreal pressTimeout MEMBER m_pressTimeout NOTIFY pressTimeoutChanged FINAL)
    // a horizontal drag from the left edge competes with scrolling (back swipe); checked at
    // touch down like the enabledCallback of Flutter's back gesture detector. The strip lies
    // at the left edge of `edgeReference` (setEdgeGesture; else of this item) and takes
    // touches there even outside this item: while a page is still pushed in it is the
    // screen's edge (deliberate deviation from Flutter, see PageNavigator). A touch in
    // the strip but outside this item has only the edge drag in its arena, which still
    // waits for the slop (a tap there does nothing).
    Q_PROPERTY(bool edgeGestureEnabled MEMBER m_edgeEnabled NOTIFY edgeGestureChanged)
    Q_PROPERTY(qreal edgeGestureWidth MEMBER m_edgeWidth NOTIFY edgeGestureChanged)
    Q_PROPERTY(bool edgeDragging READ edgeDragging NOTIFY edgeDraggingChanged)
    // the page's route ignores pointers (ModalRoute's IgnorePointer while it is popped or a
    // back gesture runs): new touches pass through to what lies below, except one in the
    // edge strip while edgeGestureEnabled, which the edge drag then wins at once (the strip
    // lies outside the IgnorePointer and is alone in the arena). Running touches go on.
    // With pressThrough such a touch stops at the layer instead: neither the content's
    // items nor what lies below the list get it.
    Q_PROPERTY(bool contentIgnored READ contentIgnored WRITE setContentIgnored NOTIFY contentIgnoredChanged)
    Q_PROPERTY(bool scrolling READ scrolling NOTIFY scrollingChanged)
    // whether a finger or a trackpad drags the content now; unlike `scrolling` false while the
    // content runs on after the lift
    Q_PROPERTY(bool dragging READ dragging NOTIFY draggingChanged FINAL)
    // How far the content has gone down since the drag began, with what a drag asked for beyond
    // the edge and did not get: what Flutter's RefreshIndicator adds up (_dragOffset). It is 0 when
    // `dragging` turns true, before the content moves, goes on after the lift until `scrolling`
    // turns false, and stays until the next drag. With Bouncing the friction beyond the edge
    // makes it shorter than the finger's way, as in Flutter.
    Q_PROPERTY(qreal dragDistance READ dragDistance NOTIFY dragDistanceChanged FINAL)
    // Whether the content stretches (Clamping) when it is pulled beyond its start. A pull to
    // refresh sets false until it is armed, as Flutter's; the stretch then begins at zero.
    Q_PROPERTY(bool stretchAtStart READ stretchAtStart WRITE setStretchAtStart
               NOTIFY stretchAtStartChanged FINAL)

public:
    enum Physics { Platform, Bouncing, Clamping };
    Q_ENUM(Physics)

    explicit PlatformScroller(QQuickItem *parent = nullptr);
    ~PlatformScroller() override;

    QQuickItem *target() const { return m_target; }
    void setTarget(QQuickItem *target);
    Physics physics() const { return m_physics; }
    void setPhysics(Physics physics);
    bool alwaysScrollable() const { return m_alwaysScrollable; }
    void setAlwaysScrollable(bool on);
    bool edgeDragging() const { return m_touch.state == Touch::Edge; }
    bool scrolling() const { return m_activity == Activity::Drag || m_activity == Activity::Ballistic; }
    bool dragging() const { return m_activity == Activity::Drag; }
    qreal dragDistance() const { return m_dragDistance; }
    bool stretchAtStart() const { return m_stretchAtStart; }
    void setStretchAtStart(bool on);
    bool contentIgnored() const { return m_contentIgnored; }
    void setContentIgnored(bool ignored);
    bool pressThrough() const { return m_pressThrough; }
    void setPressThrough(bool on);
    // reference: the item whose left edge the strip lies at (nullptr: this item)
    void setEdgeGesture(bool enabled, qreal width, QQuickItem *reference = nullptr);
    // whether the touch, or the mouse, is the one this scroller deals with
    bool follows(int pointId, bool mouse) const;
    // also true in the edge strip while it is enabled (see edgeGestureEnabled)
    bool contains(const QPointF &point) const override;
    // ends the current touch as canceled (e.g. the page's tab is hidden) and drops the grab
    void cancelTouch();

    // samples since touch down as [{t, x, y}] (window coordinates, down and moves, not the
    // up; the last 64), for the back swipe's velocity tracker
    Q_INVOKABLE QVariantList edgeSamples() const { return m_touch.samples; }

    static PlatformScrollerAttached *qmlAttachedProperties(QObject *object);

signals:
    void targetChanged();
    void physicsChanged();
    void alwaysScrollableChanged();
    void tapEnabledChanged();
    void pressThroughChanged();
    void pressTimeoutChanged();
    void edgeGestureChanged();
    void edgeDraggingChanged();
    void contentIgnoredChanged();
    void scrollingChanged();
    void draggingChanged();
    void dragDistanceChanged();
    void stretchAtStartChanged();
    // a tap that won: x, y in the target's content coordinates (ListView.itemAt)
    void tapped(qreal x, qreal y);
    // horizontal edge drag won the arena; x, y in window (scene) coordinates, since the
    // page moves during a back swipe; timestamp in ms. Later moves come as
    // edgeDragUpdated, the end as edgeDragEnded (finger up) or edgeDragCanceled.
    void edgeDragStarted(qreal x, qreal y, qreal timestamp);
    void edgeDragUpdated(qreal x, qreal y, qreal timestamp);
    void edgeDragEnded(qreal x, qreal y, qreal timestamp);
    void edgeDragCanceled();

protected:
    void touchEvent(QTouchEvent *event) override;
    void touchUngrabEvent() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void timerEvent(QTimerEvent *event) override;

private slots:
    void onContentYChanged();
    void onTopMarginChanged();
    void onDimensionsChanged();
    // the target is shown again: what changed while it was hidden is judged now
    void onTargetShown();

private:
    // tests/auto (physicstest.cpp, routetest.cpp, pressthroughtest.cpp, trackpadtest.cpp,
    // topedgetest.cpp, scrollerlifetimetest.cpp, shortcontenttest.cpp,
    // exacttouchtest.cpp, swiperowtest.cpp); not part of the library
    friend class PhysicsTest;
    friend class RouteTest;
    friend class PressThroughTest;
    friend class TrackpadTest;
    friend class TopEdgeTest;
    friend class ScrollerLifetimeTest;
    friend class ShortContentTest;
    friend class ExactTouchTest;
    friend class FlingStartTest;
    friend class SwipeRowTest;
    friend class EditMenuTest;
    friend class PullTest;
    friend class PressCatcher;
    friend class HeldPresses; // NativeExtras.Navigation
    friend class PageScroller;
    friend class WindowPointerFilter;
    enum class Activity { Idle, Hold, Drag, Ballistic };

    // the touch sequence after unpacking the Qt event; positions in this item's
    // coordinates, timestamps in ms (the test mode calls these directly). pointerDown
    // returns false if the touch is not taken (contentIgnored), so it may go further down.
    // drags: whether the device may drag the content (dragsContent). contended: a drag
    // handler watches the touch (hasDragContender). exact: what pos holds beyond the
    // position Qt delivered (Finger::offset); the arena's slops are judged without it, on
    // the positions the content sees, while the drag follows pos
    bool pointerDown(QPointF pos, double timestamp, bool drags = true, bool contended = false,
                     QPointF exact = {});
    // deferLastMember (pressThrough): the vertical drag does not win on this move only
    // because the tap gave up; the decision falls at the touch's next event, see eventFilter
    void pointerMove(QPointF pos, double timestamp, bool deferLastMember = false,
                     QPointF exact = {});
    void pointerUp(QPointF pos, double timestamp);
    bool pointerCancel(double timestamp); // false: this item is gone (see setPixels)
    // the trackpad's drag after unpacking the wheel event's phase (the test mode calls these
    // directly); dy is the finger's travel, positive downwards, timestamps in ms
    void trackpadBegin(double timestamp, bool competes = false);
    void startPan(double timestamp);
    bool trackpadCompetes(QPointF delta, double timestamp);
    void trackpadUpdate(double dy, double timestamp);
    bool trackpadEnd(double timestamp); // false: this item is gone (see setPixels)
    // ScrollMomentum: the finger was lifted (or the begin was the momentum's own)
    void trackpadMomentum(double timestamp);
    // a wheel without a phase: moves within the edges, no physics (pointerScroll)
    void plainWheel(QWheelEvent *event);
    // one animation frame; frameTime in ms on any fixed origin (sub-ms from FrameClock)
    void frameTick(double frameTime);

    // scroll position (ScrollPosition): contentY of the target and its range
    double pixels() const;
    // False if a handler of the move deleted this item: nothing of it may be touched then.
    // The move is the target's contentY, so its handlers do not know that they run inside
    // the scroller. Everything below that can move the content and returns a bool says the
    // same. (Handlers of the scroller's own signals follow Qt's rule: deleteLater.)
    bool setPixels(double pixels);
    double minExtent() const;
    double maxExtent() const;
    double viewport() const;
    double devicePixelRatio() const;
    // ScrollPhysics.shouldAcceptUserOffset: the content can be dragged (see alwaysScrollable)
    bool acceptsUserOffset() const;
    // ScrollableState.setCanDrag(false): ends a drag or a hold the content no longer accepts
    void dropRefusedDrag();

    void setActivity(Activity activity, bool ignorePointer);
    // false: this item is gone (see setPixels)
    bool addDragDistance(double distance);
    // a step of a drag or of what follows it, as setPixels
    bool scrollTo(double pixels);
    bool hold();
    bool startDrag(double timestamp);
    bool endDrag(double timestamp);
    // ScrollDragController.end with the recognizer's fling velocity (finger direction)
    bool finishDrag(double fingerVelocity);
    // the deceleration rate of the physics the position has now (Bouncing only)
    flutter::DecelerationRate rate() const
    {
        return m_fastRate ? flutter::DecelerationRate::Fast : flutter::DecelerationRate::Normal;
    }
    // ScrollPositionWithSingleContext.goBallistic; startFrame: frame time the simulation
    // starts at when started from inside a frame, NaN for the next frame; from: the
    // position it starts at, NaN for contentY
    void goBallistic(double velocity, double startFrame = qQNaN(), double from = qQNaN());
    // ScrollActivity.applyNewDimensions of the current activity
    void applyNewDimensions();
    // the target and all around it are visible
    bool targetShown() const;
    // whether the content ignores a new press now: ScrollPosition.shouldIgnorePointer, but not
    // once a fling is slower than kTapThroughVelocity and slowing down (deliberate deviation)
    bool contentIgnoresPointer() const;
    static constexpr double kTapThroughVelocity = flutter::kMinFlingVelocity; // lp/s
    // a change of contentY the scroller did not write (see the class comment and
    // platformscroller.cpp): judged at once, or pending until settlePending
    enum class ForeignKind { Fixup, Rounding, Other };
    ForeignKind judgeForeign(double value, double written) const;
    void foreignMove();
    bool settlePending();
    void undoFixup(double value);
    void undoRounding();
    void writeBack(); // m_written over a move of Qt's; at most two inside each other
    // ScrollPositionWithSingleContext.jumpTo for a move of the application to contentY
    void jumpTo();
    bool rejectTouch();
    void startEdgeDrag(QPointF scene, double timestamp);
    void addSample(QPointF scene, double timestamp);
    // what Qt's event lost of the finger's position and time (TouchPrecision): the offset to
    // add in window coordinates, and the time in ms; nothing to add for a mouse
    struct Finger {
        QPointF offset;
        double timestamp;
    };
    Finger finger(const QEventPoint &point) const;
    void syncSize();
    bool inEdgeStrip(QPointF pos) const;

    // pressThrough
    void setFilterWindow(QQuickWindow *window);
    // for the tests: calls of the application's event filter so far, and the scrollers it
    // serves (WindowPointerFilter)
    static quint64 pointerFilterCalls();
    static qsizetype pointerFilterScrollers();
    void syncCatcher();
    // a touch event reaching this item; false: handled as without pressThrough
    bool pressThroughTouch(QTouchEvent *event);
    // sends the held press to the window, past this item; false if this item is gone
    bool replayPress();
    static bool replaying(); // a held press is on its way again
    // whether what sends the event may drag content: everything but a mouse
    static bool dragsContent(const QPointerEvent *event);
    void stealTouch(QPointerEvent *event, const QEventPoint &point);
    // a grabber in the content that keeps the touch from the scroller, as with Flickable: an
    // input handler, or an item with keepTouchGrab or keepMouseGrab; false for none, this
    // item and its catcher
    bool keepsGrab(const QObject *grabber) const;
    // the content's grabber keeps the touch: the scroller leaves it until it ends
    void leaveTouch(double timestamp);
    void cancelFilteredTouch();
    // the catcher takes a press that went past this item to the content and was not taken
    bool catchesPress() const;
    // a touch press at scenePos lies in a marked item (PlatformScroller.pressAtOnce) that
    // counts for this scroller, or in a text input in the target (TextInput, TextEdit and what
    // derives from them)
    bool pressesAtOnce(QPointF scenePos) const;
    // a touch press at scenePos lies in a marked item (PlatformScroller.sidewaysDrag) that
    // counts for this scroller
    bool dragsSidewaysAt(QPointF scenePos) const;
    // whether anything could take a press at scenePos besides the drag: an item or a pointer
    // handler in the target, or a rival around it (see the class comment)
    bool pressIsContested(QPointF scenePos) const;
    // whether a drag handler anywhere in the scene, also outside the target (a selection
    // handle in the window's overlay), watches `point` with a passive grab: it may still take
    // the drag, as a pan recognizer in Flutter's arena
    bool hasDragContender(const QPointerEvent *event, const QEventPoint &point) const;
    // whether the press lies on a list in the content of `target` that scrolls sideways
    static bool hasSidewaysList(const QQuickItem *target, QPointF scenePos, bool mouse);
    // the pages around the target that may take a touch or a trackpad gesture that begins there
    const PageScroller *pagesAround(QPointF scenePos) const;
    void syncIndicators();
    // the running drag moves the content: the indicators show from here on
    void dragMoves();

    // Clamping (Flutter's Android behavior)
    bool clamping() const;
    // ScrollPosition.setPixels under ClampingScrollPhysics: moves as far as the edges allow,
    // tells the stretch what happened and returns the overscroll (0 if none). velocity: the
    // fling's, 0 for a drag. Moving may delete this item (see setPixels): a caller that goes
    // on afterwards has to check.
    double clampedMove(double pixels, double velocity, bool drag);
    // after anything that may have changed the stretch or started its animation
    void syncStretch();
    void applyStretch();
    void resetStretch();
    // one frame of the stretch's animation; frameTime as for frameTick
    void stretchTick(double frameTime);

    QPointer<QQuickItem> m_target;
    QPointer<QQuickWindow> m_filterWindow;        // the window whose pointer events are followed
    PressCatcher *m_catcher = nullptr;
    std::unique_ptr<QPointerEvent> m_pendingPress; // copy of a touch press before delivery
    bool m_replayedPress = false; // the touch press on its way is one sent again (eventFilter)
    std::unique_ptr<QPointerEvent> m_heldPress;    // the press held for the press timeout
    QBasicTimer m_pressTimer;
    bool m_indicatorsActive = false;
    bool m_dragMoved = false; // the running drag has moved the content
    QPointer<QQuickItem> m_content; // goes with the target, which this item may outlive
    QMetaProperty m_contentY, m_originY, m_contentHeight, m_topMargin, m_bottomMargin;
    bool m_hasMargins = false;
    bool m_trackTopMargin = false; // the top margin's notify signal is followed
    double m_lastTopMargin = 0;
    double m_lastContentY = 0; // before a top margin change (Flickable clamps contentY first)
    bool m_tapEnabled = false;
    bool m_pressThrough = false;
    qreal m_pressTimeout = flutter::kPressTimeoutMs;
    bool m_edgeEnabled = false;
    qreal m_edgeWidth = 20;
    QPointer<QQuickItem> m_edgeReference;
    QQuickItem *m_edgeCatcher = nullptr;
    bool m_contentIgnored = false;

    Physics m_physics = Platform;
    bool m_alwaysScrollable = true;
    std::unique_ptr<EditMenuWhileScrolling> m_editMenu; // the menu of a text field in the list
    flutter::StretchController m_stretch;
    int m_stretchSerial = 0;             // the animation m_stretchStart belongs to
    double m_stretchStart = qQNaN();     // frame time of its t = 0, NaN: the next frame
    QObject m_stretchClock;              // the animation's subscription to the FrameClock
    StretchTransform *m_stretchTransform = nullptr;
    double m_dragEndVelocity = 0;        // finger velocity of the DragEndDetails
    double m_tickFrame = qQNaN();        // inside frameTick: its frame time

    Activity m_activity = Activity::Idle;
    double m_dragDistance = 0;
    bool m_stretchAtStart = true;
    // the position the scroller wrote last: ScrollPosition.pixels as the scroller knows it.
    // contentY differs from it after a move that is not the scroller's until that move is
    // written back (Qt's fixup or rounding) or judged (judgeForeign in platformscroller.cpp).
    double m_written = 0;
    bool m_writing = false;           // inside the scroller's own write of contentY
    bool m_movedWhileWriting = false; // Qt moved the content again inside that write
    int m_writeBackDepth = 0;         // write-backs of Qt's fixup or rounding running (writeBack)
    // a foreign change not judged yet: the value it set and the position written then
    struct Pending {
        double value;
        double written;
    };
    std::optional<Pending> m_pending;
    bool m_settleQueued = false;      // the queued settlePending call is on its way
    // the dimensions the position last applied (ScrollPosition.applyContentDimensions)
    double m_dimMin = 0, m_dimMax = 0, m_dimViewport = 0;
    bool m_dimensionsPending = false; // new dimensions of a hidden target, judged when shown
    int m_simSerial = 0;              // counts goBallistic calls: a rebuild inside a frame
    bool m_ignorePointer = false;        // ScrollActivity.shouldIgnorePointer
    std::optional<flutter::BallisticSimulation> m_sim;
    double m_simStart = qQNaN();         // frame time of t = 0
    double m_simLastT = 0;               // last ticked simulation time (s)
    double m_heldVelocity = 0;           // _heldPreviousVelocity
    double m_dragDirection = 1.0;        // of the drag's last move: 1 down the content, -1 up
    std::optional<flutter::ScrollDragController> m_drag;
    flutter::IOSVelocityTracker m_tracker;
    flutter::VelocityTracker m_plainTracker; // the one Clamping reads; both get every sample
    // the position's physics use the fast deceleration rate: from a trackpad drag's start
    // until a touch takes over
    bool m_fastRate = false;

    // a trackpad gesture (wheel events with phases)
    struct Pan {
        // Dragging: began with ScrollBegin, the drag runs. Lifted: the drag has ended on
        // the first ScrollMomentum, the rest of the momentum is dropped. Lost: a touch or a
        // plain wheel took over, the rest of the gesture is dropped.
        // Possible: in pages that turn sideways, before the arena has decided. Left: theirs.
        enum State { None, Possible, Dragging, Lifted, Lost, Left } state = None;
        bool moved = false;   // a ScrollUpdate came since ScrollBegin
        double pendingX = 0;  // before the arena has decided
        double y = 0;         // Flutter's PointerPanZoomUpdateEvent.pan: travel since the begin
        // the fling ScrollBegin held, to go on with if the begin was the momentum's
        struct Held {
            flutter::BallisticSimulation sim;
            double start;
            double lastT;
            bool ignorePointer;
            bool fast;
        };
        std::optional<Held> held;
    } m_pan;
    flutter::MacOSVelocityTracker m_panTracker; // the trackpad's under Bouncing

    struct Touch {
        enum State { None, Possible, Dragging, Edge, Done } state = None;
        int id = -1;
        QPointF down;                      // this item's coordinates (the tapped row)
        QPointF downScene, lastScene;      // window coordinates: the page may move (a push);
                                           // downScene as Qt delivered it (the arena's slops)
        double lastTimestamp = 0;
        bool tap = false, edge = false;    // competing recognizers still in the arena
        bool sideways = false;             // the same: a list in the content, see there
        bool sidewaysRow = false;          // the sideways member is a marked row only
                                           // (PlatformScroller.sidewaysDrag)
        bool rowAnswer = false;            // its travel passed the slop: the drag waits for it
                                           // to keep its grab, until the vertical slop
        bool pages = false;                // the same: a PageScroller around the target
        bool refused = false;              // the content cannot be dragged: no vertical drag
        bool stripOnly = false;            // in the edge strip outside this item: edge drag only
        bool filtered = false;             // pressThrough: followed through the window filter
        bool lastMemberDeferred = false; // pressThrough: the drag's win waited one event
        bool contender = false; // a drag handler watches the touch (hasDragContender)
        const QPointingDevice *device = nullptr;
        QVariantList samples;
    } m_touch;
    int m_mouseTouchId = -2;

    void startClock();
    void stopClock();
    // hooks for the tests (set through the friend classes only)
    bool m_testMode = false;
    double m_testDpr = 0; // test mode: instead of the screen's
    std::function<void(double, double)> m_frameLog; // live-fling: (t ms, pixels) per frame
    std::function<void(double, double)> m_stretchLog; // (t ms, stretch) per frame of its animation
    int m_testTaps = 0;
    // Qt's fixups and roundings recognised, the write-backs that undid them, those of them
    // inside another write-back, and the write-backs past the bound (not written)
    int m_testFixups = 0;
    int m_testRoundings = 0;
    int m_testWriteBacks = 0;
    int m_testSecondWriteBacks = 0;
    int m_testNestedWriteBacks = 0;
    int m_testEdgeStarts = 0;
};

// PlatformScroller.pressAtOnce and PlatformScroller.sidewaysDrag of any item: see the class
// comment of PlatformScroller.
//
// The marked items are kept in one list for all scrollers, not with the scroller of each:
// an item does not know its scroller (one may be created, retargeted or moved later, and
// an item may be reparented), while a scroller can check at a press whether its target is
// an ancestor of a marked item. That check runs only on a finger's press that reaches a
// scroller in the pressThrough mode, over the few items that are marked (the drag handles
// of the rows a list has created). An item leaves the list when its mark turns false or it
// is destroyed (the attached object is its child), so the list holds no
// dangling pointer when a ListView destroys a row.
class PlatformScrollerAttached : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    // a finger's press inside this item is not held for the press timeout in the
    // pressThrough mode of a scroller whose target contains the item (a drag handle, or a
    // control with its own horizontal gesture such as a Slider). The
    // scroller only checks that the press lies inside a marked item that is visible,
    // enabled and inside its target; which item then takes the press is up to Qt Quick's
    // delivery. So the marker may be any Item, also one that takes no input, such as a
    // plain child or sibling filling the handle. Stacking is not checked.
    Q_PROPERTY(bool pressAtOnce READ pressAtOnce WRITE setPressAtOnce NOTIFY pressAtOnceChanged
                       FINAL)
    // this item starts a sideways drag of its own (a row swiped sideways): a finger's press
    // inside it makes it a sideways member of the arena of a scroller in the pressThrough
    // mode whose target contains it, as a list in the content that scrolls sideways is. The
    // scroller checks the item as for pressAtOnce: visible, enabled, inside its target, the
    // press inside it. See the class comment of PlatformScroller and docs/decisions/0043.
    Q_PROPERTY(bool sidewaysDrag READ sidewaysDrag WRITE setSidewaysDrag
                       NOTIFY sidewaysDragChanged FINAL)

public:
    explicit PlatformScrollerAttached(QObject *parent = nullptr);
    ~PlatformScrollerAttached() override;

    QQuickItem *item() const { return m_item; }
    bool pressAtOnce() const { return m_pressAtOnce; }
    void setPressAtOnce(bool on);
    bool sidewaysDrag() const { return m_sidewaysDrag; }
    void setSidewaysDrag(bool on);

signals:
    void pressAtOnceChanged();
    void sidewaysDragChanged();

private:
    friend class PlatformScroller;
    friend class PressThroughTest;

    // the attached objects whose pressAtOnce is true and whose attachee is an item
    static QList<PlatformScrollerAttached *> &marked();
    // the same for sidewaysDrag
    static QList<PlatformScrollerAttached *> &markedSideways();
    // adds to or removes from a list of marked ones; only an item can be marked
    void mark(QList<PlatformScrollerAttached *> &list, bool on, const char *property);

    QPointer<QQuickItem> m_item;
    bool m_pressAtOnce = false;
    bool m_sidewaysDrag = false;
};

} // namespace NativeExtras
