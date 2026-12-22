// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QAbstractAnimation>
#include <QList>
#include <QPointer>
#include <functional>

class QWindow;

namespace NativeExtras {

struct FrameClockLink; // frameclock_p.h

// One clock for all Flutter-style animations (PlatformScroller's flings, PageNavigator's
// page transitions), like Flutter's SchedulerBinding with its frame time stamp.
//
// It ticks once per frame from Qt Quick's animation driver: that call sits at the right
// place in the render loop (the changes land in the next synced frame) and happens right
// after the render thread synced, so it is tied to the display's vsync. When it runs is not
// when its frame is shown, though: work before it (a list row being built) delays a tick, and
// the frames still come on the display's even grid. So, as Flutter gives its animations the
// display link's target time, the frame time is:
//
// - iOS, with the high refresh rate enabled before the application object (refreshrate.h):
//   the target time of Qt's display link, when the frame being made will be shown, as long as
//   the link fired for this frame (not paused, its vsync at most two refreshes ago) and that
//   time is later than the last frame's.
// - Otherwise (other platforms, the high refresh rate not enabled or enabled late, a frame
//   without the link): the last frame's time plus the wall clock's step since the last tick.
//   Where no link is known that is the wall clock at the tick, as before. After frames on the
//   link, it keeps their time and the steps stay whole; the first frame back on the link may
//   be one short step.
//
// The time is taken once at the start of each tick, so every consumer sees the same
// sub-millisecond frame time; it never goes back. Its origin is the platform's monotonic clock
// (iOS: CACurrentMediaTime). (The animation driver's own time is whole milliseconds,
// truncated from its vsync prediction, too coarse at 8.33 ms a frame.)
//
// Like a Flutter Ticker, a consumer that subscribes during a tick gets its first call in the
// next frame; frameTime() then is the time to use as its start (Ticker.start takes
// currentFrameTimeStamp inside a frame).
class FrameClock : public QAbstractAnimation
{
public:
    using Callback = std::function<void(double frameTimeMs)>;

    static FrameClock *instance();

    // calls `tick` once per frame with the frame time in ms until unsubscribed; one
    // subscription per owner, subscribing again replaces the callback
    void subscribe(QObject *owner, Callback tick);
    void unsubscribe(QObject *owner);
    bool isSubscribed(QObject *owner) const;

    // inside a tick: the current frame's time (ms, any origin); outside: the last frame's
    bool inFrame() const { return m_inFrame; }
    double frameTime() const { return m_frameTime; }

    // The time 0 of an animation that was started outside a tick, for its first tick. The
    // clock ticks after a frame was taken, and what a tick changes is shown by the next one;
    // Flutter's ticks before its frame. The frame just taken showed where the animation
    // starts, so that was time 0. Counted from the tick itself it would be shown twice, and
    // whatever a finger lets go of would stand still for a frame.
    static double startTime(double firstTick, const QWindow *window);

    int duration() const override { return -1; }

protected:
    void updateCurrentTime(int ms) override;

private:
    friend class FrameClockTest; // tests/auto/frameclocktest.cpp; not part of the library

    FrameClock();
    // where the times come from: the platform (frameclock_p.h), or a test
    struct TimeSource
    {
        std::function<double()> now; // the wall clock, ms
        std::function<bool(FrameClockLink *)> link; // Qt's display link; false: none known
    };
    double nextFrameTime();

    TimeSource m_source;
    struct Subscriber {
        QPointer<QObject> owner;
        Callback tick;
        quint64 serial; // subscribers newer than the running tick wait for the next frame
    };
    QList<Subscriber> m_subscribers;
    quint64 m_serial = 0;
    double m_frameTime = 0;
    bool m_inFrame = false;
    bool m_starting = false;
    bool m_haveFrame = false; // m_frameTime is a frame's
    double m_lastTickWall = 0; // the wall clock at the last tick
};

} // namespace NativeExtras
