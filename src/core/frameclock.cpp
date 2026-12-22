// SPDX-License-Identifier: BSD-3-Clause
#include "frameclock.h"

#include "frameclock_p.h"
#include "refreshrate.h"

#include <QWindow>

namespace NativeExtras {

FrameClock::FrameClock()
    : m_source{ frameClockNowMs, frameClockLink }
{
}

FrameClock *FrameClock::instance()
{
    static FrameClock *clock = new FrameClock; // lives as long as the app
    return clock;
}

void FrameClock::subscribe(QObject *owner, Callback tick)
{
    for (Subscriber &s : m_subscribers) {
        if (s.owner == owner) {
            s.tick = std::move(tick);
            return;
        }
    }
    m_subscribers.append({ owner, std::move(tick), ++m_serial });
    if (state() != Running) {
        // start() reports time 0 right away, outside a frame; that call is not a tick
        m_starting = true;
        start();
        m_starting = false;
    }
}

void FrameClock::unsubscribe(QObject *owner)
{
    for (qsizetype i = 0; i < m_subscribers.size(); ++i) {
        if (m_subscribers[i].owner == owner) {
            m_subscribers.removeAt(i);
            break;
        }
    }
    // inside a tick the loop stops the clock when it is done
    if (m_subscribers.isEmpty() && !m_inFrame)
        stop();
}

bool FrameClock::isSubscribed(QObject *owner) const
{
    for (const Subscriber &s : m_subscribers)
        if (s.owner == owner)
            return true;
    return false;
}

double FrameClock::startTime(double firstTick, const QWindow *window)
{
    return firstTick - frameInterval(window ? window->screen() : nullptr);
}

void FrameClock::updateCurrentTime(int)
{
    if (m_starting || m_inFrame)
        return;
    m_frameTime = nextFrameTime();
    m_inFrame = true;
    const quint64 last = m_serial;
    // callbacks may subscribe and unsubscribe; walk a copy, skip the ones gone meanwhile
    const QList<Subscriber> subscribers = m_subscribers;
    for (const Subscriber &s : subscribers) {
        if (s.serial > last || !s.owner)
            continue;
        bool still = false;
        for (const Subscriber &c : std::as_const(m_subscribers))
            still |= c.serial == s.serial;
        if (still)
            s.tick(m_frameTime);
    }
    m_inFrame = false;
    m_subscribers.removeIf([](const Subscriber &s) { return !s.owner; });
    if (m_subscribers.isEmpty())
        stop();
}

// The time at which the frame this tick makes will be shown, as Flutter's engine hands its
// framework the display link's target time (vsync_waiter_ios.mm, animator.cc): Qt's display
// link's, while it is known and fired for this frame. Otherwise the last frame's time plus the
// wall clock's step since the last tick, so a frame without the link (or every frame, where
// none is known) moves as far as the wall clock and the time never goes back.
double FrameClock::nextFrameTime()
{
    const double now = m_source.now();
    const double wallStep = m_haveFrame ? now - m_lastTickWall : 0.0;
    m_lastTickWall = now;
    FrameClockLink link;
    // the link is used only while it runs on the main thread's run loop, as Qt's does, has
    // fired for this frame (not paused, its vsync at most two refreshes ago) and shows a frame
    // after the last one; a wrong guess falls back to the wall clock, never to a wrong time
    if (m_source.link(&link) && link.onMainRunLoop && link.timestamp > 0 && !link.paused
        && now - link.timestamp <= 2 * link.duration
        && (!m_haveFrame || link.target > m_frameTime)) {
        m_haveFrame = true;
        return link.target;
    }
    if (!m_haveFrame) {
        m_haveFrame = true;
        return now;
    }
    return m_frameTime + wallStep;
}

} // namespace NativeExtras
