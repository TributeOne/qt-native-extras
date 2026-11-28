// SPDX-License-Identifier: BSD-3-Clause
// iOS part of FrameLog: what decides the frame rate besides Qt (thermal state, Low Power
// Mode, the screen, the Info.plist key, the display links' requested range). The display
// links are known only once the app enabled the high refresh rate (refreshrate.h), whose
// method swap sees them; without it the link lines and fields are left out. Compiled with
// ARC (see CMakeLists.txt).
#include "framelog_p.h"

#include "refreshrate_p.h"

#include <QDebug>
#include <QGuiApplication>
#include <QWindow>

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

namespace NativeExtras {

namespace {

const char *thermalName(NSProcessInfoThermalState state)
{
    switch (state) {
    case NSProcessInfoThermalStateNominal: return "nominal";
    case NSProcessInfoThermalStateFair: return "fair";
    case NSProcessInfoThermalStateSerious: return "serious";
    case NSProcessInfoThermalStateCritical: return "critical";
    }
    return "unknown";
}

// the screen of the UIWindow that holds the Qt view
UIScreen *qtScreen()
{
    for (QWindow *w : QGuiApplication::topLevelWindows()) {
        if (!w->handle())
            continue;
        UIView *view = (__bridge UIView *)reinterpret_cast<void *>(w->winId());
        if (UIWindowScene *scene = view.window.windowScene)
            return scene.screen;
    }
    return nil;
}

void logPowerState()
{
    NSProcessInfo *info = NSProcessInfo.processInfo;
    qInfo().noquote() << QStringLiteral("FrameLog: thermal=%1 lowPower=%2")
                                 .arg(QLatin1String(thermalName(info.thermalState)))
                                 .arg(info.lowPowerModeEnabled ? 1 : 0);
}

void logLinks()
{
    NSArray<CADisplayLink *> *links = knownDisplayLinks();
    qInfo().noquote() << QStringLiteral("FrameLog: %1 display link(s) known (first frame)").arg(links.count);
    for (CADisplayLink *link in links) {
        const CAFrameRateRange r = link.preferredFrameRateRange;
        // age: since the link last fired (small while it runs, large once it stopped)
        qInfo().noquote() << QStringLiteral("FrameLog: display link %1 preferredFrameRateRange min=%2 max=%3 preferred=%4 paused=%5 period=%6ms age=%7ms")
                                     .arg(quintptr((__bridge void *)link), 0, 16)
                                     .arg(r.minimum, 0, 'f', 0)
                                     .arg(r.maximum, 0, 'f', 0)
                                     .arg(r.preferred, 0, 'f', 0)
                                     .arg(link.paused ? 1 : 0)
                                     .arg((link.targetTimestamp - link.timestamp) * 1000.0, 0, 'f', 2)
                                     .arg(link.timestamp > 0 ? (CACurrentMediaTime() - link.timestamp) * 1000.0 : -1.0, 0, 'f', 0);
    }
}

} // namespace

// at the first frame of the first window measured; once per process
void frameLogPlatformStart()
{
    static bool started = false;
    if (started)
        return;
    started = true;
    logPowerState();
    UIScreen *screen = qtScreen();
    id disableMin = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CADisableMinimumFrameDurationOnPhone"];
    qInfo().noquote() << QStringLiteral("FrameLog: maximumFramesPerSecond=%1 CADisableMinimumFrameDurationOnPhone=%2")
                                 .arg(screen ? long(screen.maximumFramesPerSecond) : -1)
                                 .arg(disableMin ? QString::fromNSString([disableMin description]) : QStringLiteral("(missing)"));
    logLinks();
    // changes at runtime; the observers stay for the app's life
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    [center addObserverForName:NSProcessInfoThermalStateDidChangeNotification
                        object:nil
                         queue:NSOperationQueue.mainQueue
                    usingBlock:^(NSNotification *) { logPowerState(); }];
    [center addObserverForName:NSProcessInfoPowerStateDidChangeNotification
                        object:nil
                         queue:NSOperationQueue.mainQueue
                    usingBlock:^(NSNotification *) { logPowerState(); }];
}

namespace {

// the link that fired last (Qt's while it renders); read on the main thread, where the
// links run. UIKit adds links of its own (e.g. for its transitions) and sets their range
// itself, so links still at the range asked for on Qt's link come first.
CADisplayLink *lastLink()
{
    CADisplayLink *last = nil;
    for (int pass = 0; pass < 2 && !last; ++pass) {
        for (CADisplayLink *link in knownDisplayLinks()) {
            if (link.paused || link.timestamp <= 0)
                continue;
            if (pass == 0 && !CAFrameRateRangeIsEqualToRange(link.preferredFrameRateRange,
                                                             highRefreshRateRange()))
                continue;
            if (!last || link.timestamp > last.timestamp)
                last = link;
        }
    }
    return last;
}

} // namespace

// its target minus its time stamp is the period iOS chose for it
double frameLogLinkPeriodMs()
{
    CADisplayLink *last = lastLink();
    return last ? (last.targetTimestamp - last.timestamp) * 1000.0 : qQNaN();
}

// its time stamp is the vsync it fired for, on CACurrentMediaTime's clock
double frameLogLinkLatenessMs()
{
    CADisplayLink *last = lastLink();
    if (!last)
        return qQNaN();
    // a frame without a link behind it (e.g. the first after an expose) finds only stale
    // links, UIKit's included; that is no lateness
    const double late = (CACurrentMediaTime() - last.timestamp) * 1000.0;
    return late < 250.0 ? late : qQNaN();
}

} // namespace NativeExtras
