// SPDX-License-Identifier: BSD-3-Clause
// iOS part of FrameLog: what decides the frame rate besides Qt (thermal state, Low Power
// Mode, the screen, the display links' requested range), and the request for 120 Hz on
// every display link (below), which is why the links are known here at all. Compiled with
// ARC (see CMakeLists.txt).
#include "framelog.h"

#include <QDebug>
#include <QGuiApplication>
#include <QWindow>

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>

// 120 Hz on ProMotion iPhones. Qt 6.11 drives QQuickWindow updates from a CADisplayLink
// (QIOSScreen) without a preferredFrameRateRange, so it fires at 60 Hz even with
// CADisableMinimumFrameDurationOnPhone in the app's Info.plist (both are needed; measured:
// key only 55 fps, range only 57, both 120). So every display link is asked for 80 to
// 120 Hz as it is added to a run loop; +load runs before main, i.e. before Qt creates its
// link. This file is part of every app that links a module of this repo (the modules use
// FrameLog), so the request needs nothing from the app but the Info.plist key.
// The links are also remembered (weakly) for the frame log below, which only reads them.
// UIKit adds some links on a queue of its own (its in-process animation manager, e.g. for
// the navigation bar), so the table is only touched under its lock.
static NSHashTable<CADisplayLink *> *g_displayLinks;

@implementation CADisplayLink (NativeExtrasFrameRate)
+ (void)load
{
    g_displayLinks = [NSHashTable weakObjectsHashTable];
    method_exchangeImplementations(
        class_getInstanceMethod(self, @selector(addToRunLoop:forMode:)),
        class_getInstanceMethod(self, @selector(nativeextras_addToRunLoop:forMode:)));
}
- (void)nativeextras_addToRunLoop:(NSRunLoop *)runLoop forMode:(NSRunLoopMode)mode
{
    self.preferredFrameRateRange = CAFrameRateRangeMake(80, 120, 120);
    @synchronized (g_displayLinks) {
        [g_displayLinks addObject:self];
    }
    [self nativeextras_addToRunLoop:runLoop forMode:mode]; // the original, after the swap
}
@end

namespace NativeExtras {

namespace {

// the display links added to a run loop so far that still exist
NSArray<CADisplayLink *> *displayLinks()
{
    @synchronized (g_displayLinks) {
        return g_displayLinks.allObjects ?: @[];
    }
}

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

} // namespace

void frameLogLogLinks(const QString &reason)
{
    NSArray<CADisplayLink *> *links = displayLinks();
    qInfo().noquote() << QStringLiteral("FrameLog: %1 display link(s) added since start (%2)").arg(links.count).arg(reason);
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

// at each window's first frame; the screen and the observers only once
void frameLogPlatformStart(const QString &window)
{
    static bool started = false;
    if (started) {
        frameLogLogLinks(QStringLiteral("first frame of window=%1").arg(window));
        return;
    }
    started = true;
    logPowerState();
    UIScreen *screen = qtScreen();
    id disableMin = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CADisableMinimumFrameDurationOnPhone"];
    qInfo().noquote() << QStringLiteral("FrameLog: maximumFramesPerSecond=%1 CADisableMinimumFrameDurationOnPhone=%2")
                                 .arg(screen ? long(screen.maximumFramesPerSecond) : -1)
                                 .arg(disableMin ? QString::fromNSString([disableMin description]) : QStringLiteral("(missing)"));
    frameLogLogLinks(QStringLiteral("first frame of window=%1").arg(window));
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
// links run. UIKit adds links of its own (the zoom transition: one at 60 Hz, one at 48 to
// 120 Hz) and sets their range itself, so links still at 80/120/120 (the range an app's
// frame rate fix asks for on Qt's link) come first.
CADisplayLink *lastLink()
{
    CADisplayLink *last = nil;
    for (int pass = 0; pass < 2 && !last; ++pass) {
        for (CADisplayLink *link in displayLinks()) {
            if (link.paused || link.timestamp <= 0)
                continue;
            const CAFrameRateRange r = link.preferredFrameRateRange;
            if (pass == 0 && !(r.minimum == 80 && r.maximum == 120 && r.preferred == 120))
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
