// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior of
// Flutter 3.47.9's PageView as a TabBarView uses it (PageScrollPhysics over
// ClampingScrollPhysics, its horizontal drag in the gesture arena, animateToPage).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#pragma once

#include "flutterphysics.h"
#include "pressrival_p.h"

#include <QPointer>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace NativeExtras {

// Turns pages that lie side by side with a finger, a stylus or a trackpad, like Flutter's
// TabBarView; the mouse does not drag them. The pages are those of a horizontal Flickable or
// ListView, each as wide as it:
//
//     PageScroller {
//         target: pages
//         ListView {
//             id: pages
//             anchors.fill: parent
//             orientation: ListView.Horizontal
//             interactive: false
//             model: 3
//             delegate: Item { width: ListView.view.width; height: ListView.view.height }
//         }
//     }
//
// The target lies inside this item, which sees the touches of everything in the pages
// (childMouseEventFilter) and takes the one that goes sideways for 18 lp:
// - A vertical list in a page (PlatformScroller, Flickable) gets the touch that goes up or down
//   for 18 lp first. A diagonal move that passes both at once is the list's, which lies deeper.
// - A Flickable in a page that scrolls sideways keeps the touches that begin on it, also at its
//   end, and so does an item that keeps its grab (a Slider).
// - In the edge strip of a PageNavigator the back swipe goes first.
// When the finger lifts, the pages go on to a whole page: the nearest one, or the next one in
// the direction of a quick finger. At the first and the last page they stop, on every platform.
// A finger on moving pages holds them, but for one on the page they go to once that is decided
// (the finger has lifted, or goTo()): that finger is a touch as on resting pages. Its taps reach
// the page at once while the pages go on, and 18 lp sideways it takes the pages again. Deliberate
// deviation from Flutter, whose pages ignore pointers until they rest, the spring's tail too.
class PageScroller : public QQuickItem, public PressRival
{
    Q_OBJECT
    Q_INTERFACES(NativeExtras::PressRival)
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *target READ target WRITE setTarget NOTIFY targetChanged FINAL)
    // where the pages are: 1.5 is halfway between the second and the third page
    Q_PROPERTY(qreal page READ page NOTIFY pageChanged FINAL)
    // whether a finger, a stylus or a trackpad drags the pages now
    Q_PROPERTY(bool dragging READ dragging NOTIFY draggingChanged FINAL)
    // the same, or they move on by themselves
    Q_PROPERTY(bool moving READ moving NOTIFY movingChanged FINAL)

public:
    explicit PageScroller(QQuickItem *parent = nullptr);
    ~PageScroller() override;

    QQuickItem *target() const { return m_target; }
    void setTarget(QQuickItem *target);
    qreal page() const { return m_page; }
    bool dragging() const { return m_activity == Activity::Drag; }
    bool moving() const { return m_activity != Activity::Idle; }

    // PageController.animateToPage with Curves.ease; duration in ms, 0: at once
    Q_INVOKABLE void goTo(int page, int duration);

    bool mayTakePressAt(QPointF scenePos) const override;

signals:
    void targetChanged();
    void pageChanged();
    void draggingChanged();
    void movingChanged();
    // the pages have come to rest at this one after a drag or goTo
    void settled(int page);

protected:
    bool childMouseEventFilter(QQuickItem *item, QEvent *event) override;
    void touchEvent(QTouchEvent *event) override;
    void touchUngrabEvent() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent *event) override;
    void updatePolish() override;

private:
    friend class PageScrollerTest; // tests/auto/pagescrollertest.cpp; not part of the library
    enum class Activity { Idle, Drag, Ballistic, Driven };

    double pixels() const;
    double minExtent() const;
    double maxExtent() const;
    double pageWidth() const;
    double devicePixelRatio() const;
    bool clamping() const;
    Q_SLOT void readPage();
    void keepPage();
    void write(double pixels);
    // ScrollPosition.setPixels under ClampingScrollPhysics: the rest the edges do not let through
    double moveTo(double pixels);
    void setActivity(Activity activity);

    // whether the pages are in the arena of a press there (see the class comment)
    bool competesAt(QPointF scenePos, bool mouse) const;
    // whether the pages are on their way to a page decided already, and `scenePos` lies on it
    bool onDecidedPage(QPointF scenePos) const;
    // each returns true when the drag wins with the event (the caller takes the grab)
    bool press(QPointF scenePos, double timestamp, int id, bool mouse);
    bool move(QPointF scenePos, double timestamp, const QObject *grabber);
    void release(double timestamp);
    void cancel();
    bool takeTouch(double timestamp);
    void startDrag(double timestamp);
    void update(double dx, double timestamp);
    void endDrag(double timestamp);
    void trackpadBegin(const QWheelEvent *event);
    void trackpadUpdate(QPointF delta, double timestamp);
    void trackpadEnd(double timestamp);
    void goOn();
    bool filterPoint(QPointerEvent *event, const QEventPoint &point, bool mouse);
    QPointF scenePosition(const QEventPoint &point, double *timestamp) const;

    void goBallistic(double velocity);
    void start(Activity activity);
    void frameTick(double frameTime);

    QPointer<QQuickItem> m_target;
    double m_page = 0;
    double m_keptPage = qQNaN(); // a new size: the page to stay at once the target has laid out
    Activity m_activity = Activity::Idle;
    std::optional<flutter::ScrollSpringSimulation> m_spring; // Ballistic
    struct Drive {
        double from = 0, to = 0, duration = 0; // ms
    } m_drive;
    double m_startFrame = qQNaN(); // the frame time of t = 0, NaN: the next frame's
    double m_lastT = 0;            // s
    int m_serial = 0;              // counts start(): a move may start another from a handler
    std::optional<flutter::ScrollDragController> m_drag;
    flutter::IOSVelocityTracker m_tracker;   // they and the functions that read them know the
    flutter::VelocityTracker m_plainTracker; // vertical axis: x and y change places

    struct Touch {
        // Left: something else has the touch, until it ends
        enum State { None, Possible, Dragging, Left } state = None;
        int id = -1;
        bool mouse = false;
        double lastTimestamp = 0;
        QPointF lastScene;
        double pendingX = 0, pendingY = 0; // movement before the arena decided
    } m_touch;

    // a trackpad's gesture (wheel events with phases, see PlatformScroller::wheelEvent)
    struct Pan {
        enum State { None, Possible, Dragging, Lifted } state = None;
        bool moved = false;
        double x = 0; // travel since the begin
        // the move to a page that ScrollBegin held, to go on with if the begin was the
        // momentum's of the gesture before
        std::optional<flutter::ScrollSpringSimulation> held;
        double heldStart = 0;
    } m_pan;
    flutter::MacOSVelocityTracker m_panTracker;
    bool m_fastRate = false; // macOS's physics: from a trackpad's drag until a touch takes over

    // hooks for the test
    bool m_testMode = false; // frames by hand
    double m_testDpr = 0;
    std::optional<bool> m_testClamping;
};

} // namespace NativeExtras
