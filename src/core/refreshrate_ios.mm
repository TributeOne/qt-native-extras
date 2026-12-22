// SPDX-License-Identifier: BSD-3-Clause
// iOS part of the high refresh rate request (refreshrate.h). Compiled with ARC (see
// CMakeLists.txt).
// The touch rate correction is derived from the Flutter engine
// (https://github.com/flutter/flutter), version 3.47.9, FlutterViewController.mm:1308-1364.
// Copyright 2013 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).
#include "refreshrate.h"

#include "composedlayers_p.h"
#include "refreshrate_p.h"
#include "touchactivity_p.h"

#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QPointer>
#include <QScreen>
#include <QWindow>

#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include <algorithm>
#include <atomic>
#include <chrono>

// 120 Hz on ProMotion devices. Qt 6.11 drives QQuickWindow updates from a CADisplayLink
// (QIOSScreen) without a preferredFrameRateRange, so it fires at 60 Hz even with
// CADisableMinimumFrameDurationOnPhone in the app's Info.plist (both are needed; measured
// on an iPhone: key only 55 fps, range only 57, both 120). Qt offers no way to reach its
// link, so once an app enables the high refresh rate, -addToRunLoop:forMode: is swapped
// for a method that first asks for 80 to 120 Hz; QIOSScreen adds its link in its
// constructor, i.e. while the QGuiApplication is constructed, hence the calling rule.
// The swap is installed at the first enable and stays (other code may have swapped the
// method on top of it by then); g_enabled alone decides whether a link is asked.
// The links are also remembered (weakly) for the frame log, which only reads them.
// UIKit adds some links on a queue of its own (its in-process animation manager, e.g. for
// the navigation bar), so the table is only touched under its lock.
static NSHashTable<CADisplayLink *> *g_displayLinks; // set once, before the swap
static std::atomic<bool> g_enabled { false };
// Qt's link for the frame clock: the first link added on the main thread after an enable that
// came before the application object (see recordedDisplayLink). Main thread only.
static __weak CADisplayLink *g_firstLink;
static bool g_firstOnMainRunLoop = false;
static bool g_recordFirst = false;

@interface CADisplayLink (NativeExtrasRefreshRate)
- (void)nativeextras_addToRunLoop:(NSRunLoop *)runLoop forMode:(NSRunLoopMode)mode;
@end

@implementation CADisplayLink (NativeExtrasRefreshRate)
// reached as -addToRunLoop:forMode: once the swap is installed, never before
- (void)nativeextras_addToRunLoop:(NSRunLoop *)runLoop forMode:(NSRunLoopMode)mode
{
    if (g_enabled.load())
        self.preferredFrameRateRange = NativeExtras::highRefreshRateRange();
    @synchronized (g_displayLinks) {
        [g_displayLinks addObject:self];
    }
    if (g_recordFirst && NSThread.isMainThread) {
        g_recordFirst = false;
        g_firstLink = self;
        g_firstOnMainRunLoop = runLoop == NSRunLoop.mainRunLoop;
    }
    [self nativeextras_addToRunLoop:runLoop forMode:mode]; // the original, after the swap
}
@end

// The target of a display link that does nothing (see holdTouchRate)
@interface NativeExtrasIdleTick : NSObject
- (void)tick:(CADisplayLink *)link;
@end

@implementation NativeExtrasIdleTick
- (void)tick:(CADisplayLink *)link
{
    (void)link;
}
@end

namespace NativeExtras {

namespace {

// iOS delivers the moves of a finger at 60 Hz, also on a 120 Hz display, unless a display
// link runs at the display's rate. Qt's does not while a finger drags something: QIOSScreen
// pauses its link after every frame that asked for no further one
// (QIOSScreen::deliverUpdateRequests, Qt 6.11.3), and a drag asks for one per move. So the
// moves stay at 60 Hz and the content with them. Flutter runs a display link of its own
// while a finger is down, with an empty callback, "to trigger system to callback touch events
// with correct rate"; only on displays faster than 60 Hz. The same here.
void holdTouchRate(bool hold)
{
    static CADisplayLink *link = nil; // created at the first touch, paused between touches
    if (hold && !g_enabled.load())
        return;
    if (hold && !link) {
        if (UIScreen.mainScreen.maximumFramesPerSecond <= 60)
            return;
        link = [CADisplayLink displayLinkWithTarget:[[NativeExtrasIdleTick alloc] init]
                                           selector:@selector(tick:)];
        link.preferredFrameRateRange = highRefreshRateRange();
        [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
        // the frame log looks for Qt's link in the table, and this one drives no frame
        @synchronized (g_displayLinks) {
            [g_displayLinks removeObject:link];
        }
    }
    link.paused = !hold;
}

// when the application object exists (a pre-routine runs while it is constructed)
void followTouches()
{
    if (qGuiApp)
        new TouchActivity(holdTouchRate, qGuiApp);
}

// Right after an activation iOS shows Qt's opaque Metal layer directly, without its
// compositor, and for about half a second each picture then takes one refresh longer to
// appear. The layer's three drawables come back later, Qt waits for them, and 80 pictures a
// second are left. A layer that is not opaque goes through the compositor and has 120 from
// the start, but each of its pictures appears one refresh later for as long as it is so.
// Hence only for a time; after 1 s the change back still costs pictures (decision 0029).
constexpr std::chrono::milliseconds composedAfterActivation { 2400 };

// The same happens now and then while the keyboard comes or goes and the page moves with it, then
// for the whole motion. A keyboard's motion and a page's take about 0.6 s; the rest is reserve.
// From the notification on, which comes before anything moves (decision 0031).
constexpr std::chrono::milliseconds composedWithTheKeyboard { 1100 };

ComposedLayers::SetOpaque metalLayerOf(QWindow *window)
{
    UIView *view = (__bridge UIView *)reinterpret_cast<void *>(window->winId());
    if (![view.layer isKindOfClass:CAMetalLayer.class])
        return {};
    __weak CALayer *weakLayer = view.layer;
    return [weakLayer](bool opaque) {
        CALayer *layer = weakLayer;
        if (layer && layer.opaque != opaque)
            layer.opaque = opaque;
    };
}

// when the application object exists, before its first window
void composeWhereItHelps()
{
    if (!qGuiApp || UIScreen.mainScreen.maximumFramesPerSecond <= 60)
        return;
    const QPointer<ComposedLayers> layers =
            new ComposedLayers(metalLayerOf, composedAfterActivation, qGuiApp);
    for (NSNotificationName name in @[ UIKeyboardWillShowNotification,
                                       UIKeyboardWillHideNotification ]) {
        [NSNotificationCenter.defaultCenter
                addObserverForName:name object:nil queue:nil usingBlock:^(NSNotification *) {
                    if (layers)
                        layers->compose(composedWithTheKeyboard);
                }];
    }
}

} // namespace

void setHighRefreshRateEnabled(bool enabled)
{
    if (enabled) {
        static dispatch_once_t once;
        dispatch_once(&once, ^{
            g_displayLinks = [NSHashTable weakObjectsHashTable];
            // Qt's link is the next one added only while there is no application object yet
            g_recordFirst = !QCoreApplication::instance();
            Class cls = CADisplayLink.class;
            method_exchangeImplementations(
                class_getInstanceMethod(cls, @selector(addToRunLoop:forMode:)),
                class_getInstanceMethod(cls, @selector(nativeextras_addToRunLoop:forMode:)));
            qAddPreRoutine(followTouches);
            qAddPreRoutine(composeWhereItHelps);
        });
        if (!g_enabled.load()) {
            if (QCoreApplication::instance()) {
                qWarning("NativeExtras::setHighRefreshRateEnabled(true) was called after the "
                         "application object was created: Qt's display link exists already "
                         "and keeps its frame rate. Call it first in main().");
            }
            id key = [NSBundle.mainBundle
                    objectForInfoDictionaryKey:@"CADisableMinimumFrameDurationOnPhone"];
            if (UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPhone
                && !([key respondsToSelector:@selector(boolValue)] && [key boolValue])) {
                qWarning("NativeExtras::setHighRefreshRateEnabled(true): the app's Info.plist "
                         "lacks CADisableMinimumFrameDurationOnPhone (true), without which "
                         "iOS caps the frame rate at 60 Hz on iPhone.");
            }
        }
    }
    g_enabled.store(enabled);
}

CADisplayLink *recordedDisplayLink(bool *onMainRunLoop)
{
    CADisplayLink *link = g_firstLink;
    if (onMainRunLoop)
        *onMainRunLoop = link && g_firstOnMainRunLoop;
    return link;
}

bool isHighRefreshRateEnabled()
{
    return g_enabled.load();
}

double frameInterval(const QScreen *screen)
{
    // the screen's highest rate; Qt's display link gets 60 Hz of it unless it was asked for more
    const double rate = screen ? screen->refreshRate() : 60.0;
    return 1000.0 / (isHighRefreshRateEnabled() ? rate : std::min(rate, 60.0));
}

NSArray<CADisplayLink *> *knownDisplayLinks()
{
    if (!g_displayLinks)
        return @[];
    @synchronized (g_displayLinks) {
        return g_displayLinks.allObjects ?: @[];
    }
}

} // namespace NativeExtras
