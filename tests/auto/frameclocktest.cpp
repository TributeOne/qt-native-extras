// SPDX-License-Identifier: BSD-3-Clause
// FrameClock's frame time: Qt's display link's target time while the link fired for the frame,
// otherwise the last frame's time plus the wall clock's step. The ticks come from here with a
// time source of the test's own (a fake wall clock and a fake link), so nothing depends on
// real time. The last case replays tick times measured on an iPhone at 120 Hz with a fling of
// the iOS physics, on the wall clock (no link) and on the link. Runs offscreen.
#include "frameclock.h"
#include "frameclock_p.h"
#include "flutterphysics.h"
#include "refreshrate.h"

#include <QGuiApplication>
#include <QTest>

#include <cmath>
#include <optional>

namespace NativeExtras {

namespace {

constexpr double k120 = 1000.0 / 120.0;
constexpr double k60 = 1000.0 / 60.0;

// a link that fired for the vsync at `vsync` and shows the frame being made one duration later
FrameClockLink firedLink(double vsync, double duration = k120)
{
    FrameClockLink link;
    link.timestamp = vsync;
    link.duration = duration;
    link.target = vsync + duration;
    link.paused = false;
    link.onMainRunLoop = true;
    return link;
}

bool near(double a, double b)
{
    return std::abs(a - b) < 1e-9;
}

} // namespace

class FrameClockTest : public QObject
{
    Q_OBJECT

private:
    // a clock on a fake wall clock and link
    struct FakeClock
    {
        FrameClock clock;
        QObject owner;
        QList<double> times;
        double now = 0;
        std::optional<FrameClockLink> link;

        FakeClock()
        {
            clock.m_source = {
                [this] { return now; },
                [this](FrameClockLink *out) {
                    if (link)
                        *out = *link;
                    return link.has_value();
                },
            };
        }
        ~FakeClock() { clock.unsubscribe(&owner); }
        void subscribe()
        {
            clock.subscribe(&owner, [this](double t) { times.append(t); });
        }
        // one tick at wall time `at` with the given link (none: nullopt); the frame time
        double tick(double at, std::optional<FrameClockLink> l = std::nullopt)
        {
            now = at;
            link = l;
            clock.updateCurrentTime(0);
            return clock.frameTime();
        }
    };

private Q_SLOTS:
    void delayedTickTakesTheLinkTarget();
    void sameTargetTwiceGoesOnWithTheWallClock();
    void olderTargetAfterTheWallClockRanAhead();
    void linkNotUsed_data();
    void linkNotUsed();
    void handOverKeepsTheSteps();
    void resumeAfterAPause();
    void rateChangeOnTheLink();
    void firstFrameAndSubscribeDuringATick();
    void oneTimePerTick();
    void flingStepsFollowTheFrameTime();
};

// the ticks run late by different amounts; the frames are the link's
void FrameClockTest::delayedTickTakesTheLinkTarget()
{
    FakeClock c;
    c.subscribe();
    const double late[] = { 0.4, 1.2, 6.9, 0.3, 13.0, 0.5 };
    for (int i = 0; i < 6; ++i) {
        const double vsync = 1000.0 + i * k120;
        QCOMPARE(c.tick(vsync + late[i], firedLink(vsync)), vsync + k120);
    }
    QCOMPARE(c.times.size(), 6);
}

// a tick that finds the link's last target again (it did not fire for this frame): the wall
// clock's step on from the last frame
void FrameClockTest::sameTargetTwiceGoesOnWithTheWallClock()
{
    FakeClock c;
    c.subscribe();
    const FrameClockLink link = firedLink(1000.0);
    const double first = c.tick(1000.5, link);
    QCOMPARE(first, 1000.0 + k120);
    const double second = c.tick(1000.5 + 8.0, link);
    QVERIFY(near(second, first + 8.0));
}

// frames without the link moved on; a link whose target is not after the last frame is not
// taken
void FrameClockTest::olderTargetAfterTheWallClockRanAhead()
{
    FakeClock c;
    c.subscribe();
    double last = c.tick(1000.5, firedLink(1000.0));
    for (int i = 1; i <= 3; ++i)
        last = c.tick(1000.5 + i * k120);
    QVERIFY(near(last, 1000.0 + 4 * k120));
    // fresh, but showing a frame before the last one
    FrameClockLink link = firedLink(1000.5 + 4 * k120 - 1.0);
    link.target = last - 2.0;
    const double t = c.tick(1000.5 + 4 * k120, link);
    QVERIFY(near(t, last + k120));
    for (int i = 1; i < c.times.size(); ++i)
        QVERIFY(c.times[i] > c.times[i - 1]);
}

void FrameClockTest::linkNotUsed_data()
{
    QTest::addColumn<int>("kind");
    QTest::newRow("stale") << 0; // fired more than two refreshes ago
    QTest::newRow("paused") << 1;
    QTest::newRow("not on the main run loop") << 2;
    QTest::newRow("never fired") << 3;
}

// a link that did not fire for this frame, or that is not Qt's: the wall clock's step
void FrameClockTest::linkNotUsed()
{
    QFETCH(int, kind);
    FakeClock c;
    c.subscribe();
    QCOMPARE(c.tick(500.0), 500.0); // the first frame, without a link: the wall clock
    const double now = 500.0 + 9.1;
    FrameClockLink link = firedLink(now - 1.0);
    switch (kind) {
    case 0:
        link = firedLink(now - 2.5 * k120);
        break;
    case 1:
        link.paused = true;
        break;
    case 2:
        link.onMainRunLoop = false;
        break;
    case 3:
        link.timestamp = 0;
        break;
    }
    QVERIFY(near(c.tick(now, link), 500.0 + 9.1));
}

// From the link to the wall clock and back, with the ticks late by different amounts: the
// first frame without the link moves as far as the wall clock did (not by the link's lead
// more or less), and the first frame back on the link is the one step off, by the difference
// of the two ticks' delays.
void FrameClockTest::handOverKeepsTheSteps()
{
    FakeClock c;
    c.subscribe();
    const double base = 1000.0;
    const double late[] = { 0.5, 3.0, 1.0, 1.5, 0.7, 5.0, 2.0, 0.8, 0.6 };
    const auto vsync = [base](int k) { return base + k * k120; };
    QList<double> wall;
    for (int k = 0; k < 9; ++k) {
        wall.append(vsync(k) + late[k]);
        const bool onLink = k < 4 || k >= 7;
        c.tick(wall[k], onLink ? std::optional(firedLink(vsync(k))) : std::nullopt);
    }
    const QList<double> &t = c.times;
    QCOMPARE(t.size(), 9);
    for (int k = 1; k < 4; ++k)
        QVERIFY(near(t[k] - t[k - 1], k120));
    // without the link: the wall clock's steps
    for (int k = 4; k < 7; ++k)
        QVERIFY2(near(t[k] - t[k - 1], wall[k] - wall[k - 1]),
                 qPrintable(QStringLiteral("step %1: %2").arg(k).arg(t[k] - t[k - 1])));
    // back on the link: one step off by late[3] - late[6], then the link's
    QVERIFY(near(t[7] - t[6], k120 + late[3] - late[6]));
    QVERIFY(t[7] - t[6] < k120);
    QVERIFY(near(t[8] - t[7], k120));
}

// no subscribers for a while: the clock stops; the first frame of the next subscription is the
// link's, or without it the wall clock's (no catching up, no going back)
void FrameClockTest::resumeAfterAPause()
{
    {
        FakeClock c; // no link: the wall clock
        c.subscribe();
        c.tick(0);
        c.tick(8.5);
        c.clock.unsubscribe(&c.owner);
        QCOMPARE(c.clock.state(), QAbstractAnimation::Stopped);
        c.subscribe();
        QVERIFY(near(c.tick(500.2), 500.2));
        QVERIFY(near(c.tick(509.0), 509.0));
    }
    {
        FakeClock c; // with the link
        c.subscribe();
        c.tick(1000.5, firedLink(1000.0));
        c.clock.unsubscribe(&c.owner);
        c.subscribe();
        QCOMPARE(c.tick(1500.4, firedLink(1500.0)), 1500.0 + k120);
        // the link paused at the resume: on from the last frame at the wall clock's step
        c.clock.unsubscribe(&c.owner);
        c.subscribe();
        FrameClockLink paused = firedLink(1500.0);
        paused.paused = true;
        const double t = c.tick(1600.4, paused);
        QVERIFY(near(t, 1500.0 + k120 + 100.0));
    }
}

// ProMotion or Low Power Mode changes the link's rate: the frames follow its targets; a tick
// late by more than two refreshes of 120 Hz is still fresh at 60 Hz
void FrameClockTest::rateChangeOnTheLink()
{
    FakeClock c;
    c.subscribe();
    double vsync = 1000.0;
    c.tick(vsync + 0.5, firedLink(vsync, k120));
    for (int i = 0; i < 3; ++i) {
        vsync += k120;
        QCOMPARE(c.tick(vsync + 0.5, firedLink(vsync, k120)), vsync + k120);
    }
    for (int i = 0; i < 3; ++i) {
        vsync += k60;
        QCOMPARE(c.tick(vsync + 20.0, firedLink(vsync, k60)), vsync + k60);
    }
    vsync += k60; // the vsync of the last 60 Hz frame's target, then at 120 Hz again
    QCOMPARE(c.tick(vsync + 0.5, firedLink(vsync, k120)), vsync + k120);
    for (int i = 1; i < c.times.size(); ++i)
        QVERIFY(c.times[i] > c.times[i - 1]);
}

// startTime() is one interval before the first tick; a subscriber added inside a tick gets
// its first call in the next frame, with frameTime() as its start
void FrameClockTest::firstFrameAndSubscribeDuringATick()
{
    QCOMPARE(FrameClock::startTime(100.0, nullptr), 100.0 - frameInterval(nullptr));
    FakeClock c;
    QObject late;
    QList<double> lateTimes;
    double startedAt = qQNaN();
    c.clock.subscribe(&c.owner, [&](double t) {
        c.times.append(t);
        if (c.times.size() == 1) {
            QVERIFY(c.clock.inFrame());
            startedAt = c.clock.frameTime();
            c.clock.subscribe(&late, [&](double t2) { lateTimes.append(t2); });
        }
    });
    QVERIFY(!c.clock.inFrame());
    QCOMPARE(c.tick(10.0), 10.0);
    QCOMPARE(startedAt, 10.0);
    QVERIFY(lateTimes.isEmpty());
    QVERIFY(!c.clock.inFrame());
    QCOMPARE(c.clock.frameTime(), 10.0); // outside a tick: the last frame's
    c.tick(10.0 + k120 + 0.5);
    QCOMPARE(lateTimes.size(), 1);
    QCOMPARE(lateTimes[0], c.times[1]);
    c.clock.unsubscribe(&late);
}

// every callback of one tick gets the same time, however long the others take
void FrameClockTest::oneTimePerTick()
{
    FakeClock c;
    QObject other;
    QList<double> otherTimes;
    c.clock.subscribe(&c.owner, [&](double t) {
        c.times.append(t);
        c.now += 5.0; // work that takes time
    });
    c.clock.subscribe(&other, [&](double t) {
        otherTimes.append(t);
        QCOMPARE(c.clock.frameTime(), t);
    });
    c.tick(1000.5, firedLink(1000.0));
    c.tick(1000.5 + k120 + 3.0);
    QCOMPARE(c.times, otherTimes);
    c.clock.unsubscribe(&other);
}

// The measurement: a fling of the iOS physics, its positions per frame on the tick gaps
// measured on an iPhone (7.9, 13.0, 3.4 ms, then 9.03 ms back on the grid, repeated; every
// frame shown 8.33 ms apart). Without a link (the wall clock, as before) its positions leave
// the ideal curve; on the link they are the curve's at the frames' times.
void FrameClockTest::flingStepsFollowTheFrameTime()
{
    const flutter::FrictionSimulation fling(flutter::kFrictionDrag, 0.0, 3000.0);
    const double gaps[] = { 7.9, 13.0, 3.4, 4 * k120 - 7.9 - 13.0 - 3.4 };
    const double base = 1000.0;
    const auto run = [&](bool withLink) {
        FakeClock c;
        c.subscribe();
        double now = base + 1.0; // the first tick 1 ms after its vsync, the others from the gaps
        for (int k = 0; k < 60; ++k) {
            const double vsync = base + k * k120;
            c.tick(now, withLink ? std::optional(firedLink(vsync)) : std::nullopt);
            now += gaps[k % 4];
        }
        double worst = 0;
        for (int k = 0; k < c.times.size(); ++k) {
            const double ideal = fling.x(k * k120 / 1000.0);
            worst = std::max(worst, std::abs(fling.x((c.times[k] - c.times[0]) / 1000.0) - ideal));
        }
        return worst;
    };
    const double before = run(false);
    const double after = run(true);
    qInfo("fling of 3000 lp/s on the measured tick gaps: max. off the ideal curve %.2f lp on the "
          "wall clock, %.2g lp on the link",
          before, after);
    QVERIFY(before > 1.0);
    QVERIFY(after < 1e-6);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    NativeExtras::FrameClockTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "frameclocktest.moc"
