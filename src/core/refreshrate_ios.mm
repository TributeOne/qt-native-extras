// SPDX-License-Identifier: BSD-3-Clause
// iOS part of the high refresh rate request (refreshrate.h). Compiled with ARC (see
// CMakeLists.txt).
#include "refreshrate.h"

#include "refreshrate_p.h"

#include <QCoreApplication>
#include <QDebug>

#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include <atomic>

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
    [self nativeextras_addToRunLoop:runLoop forMode:mode]; // the original, after the swap
}
@end

namespace NativeExtras {

void setHighRefreshRateEnabled(bool enabled)
{
    if (enabled) {
        static dispatch_once_t once;
        dispatch_once(&once, ^{
            g_displayLinks = [NSHashTable weakObjectsHashTable];
            Class cls = CADisplayLink.class;
            method_exchangeImplementations(
                class_getInstanceMethod(cls, @selector(addToRunLoop:forMode:)),
                class_getInstanceMethod(cls, @selector(nativeextras_addToRunLoop:forMode:)));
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

bool isHighRefreshRateEnabled()
{
    return g_enabled.load();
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
