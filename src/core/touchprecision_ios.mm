// SPDX-License-Identifier: BSD-3-Clause
// iOS part of TouchPrecision. Compiled with ARC (see CMakeLists.txt). A gesture recognizer on
// the window sees every touch before the view does. This one recognizes nothing, stops no
// other recognizer and no view, and only notes where the touch is. Qt handles a touch from its
// event queue, so the note is there when Qt's event arrives.
#include "touchprecision_p.h"

#include <QGuiApplication>
#include <QWindow>

#import <UIKit/UIGestureRecognizerSubclass.h>
#import <UIKit/UIKit.h>

@interface NativeExtrasTouchRecorder : UIGestureRecognizer <UIGestureRecognizerDelegate>
@end

@implementation NativeExtrasTouchRecorder

- (instancetype)init
{
    if (self = [super initWithTarget:nil action:nil]) {
        self.cancelsTouchesInView = NO;
        self.delaysTouchesBegan = NO;
        self.delaysTouchesEnded = NO;
        self.delegate = self;
    }
    return self;
}

- (void)record:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    // the time of the event is what Qt passes on (getTimeStamp() in quiview.mm); the
    // position is in the view that gets the touch, as there
    for (UITouch *touch in touches) {
        NativeExtras::TouchPrecision::instance()->record(
                quint64(event.timestamp * 1000),
                QPointF::fromCGPoint([touch locationInView:touch.view]),
                touch.timestamp * 1000.0);
    }
}

// Begins the next sequence once no finger is left
- (void)finish:(UIEvent *)event
{
    for (UITouch *touch in [event touchesForGestureRecognizer:self]) {
        if (touch.phase != UITouchPhaseEnded && touch.phase != UITouchPhaseCancelled)
            return;
    }
    self.state = UIGestureRecognizerStateFailed;
}

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self record:touches withEvent:event];
}

- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self record:touches withEvent:event];
}

- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self record:touches withEvent:event];
    [self finish:event];
}

- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    (void)touches;
    [self finish:event];
}

- (BOOL)canPreventGestureRecognizer:(UIGestureRecognizer *)other
{
    (void)other;
    return NO;
}

- (BOOL)canBePreventedByGestureRecognizer:(UIGestureRecognizer *)other
{
    (void)other;
    return NO;
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)recognizer
        shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)other
{
    (void)recognizer;
    (void)other;
    return YES;
}

@end

namespace NativeExtras {

namespace {

// a recorder on the UIWindow of every Qt window that is shown
void attachRecorders()
{
    for (QWindow *window : QGuiApplication::topLevelWindows()) {
        if (!window->handle())
            continue;
        UIWindow *host = ((__bridge UIView *)reinterpret_cast<void *>(window->winId())).window;
        bool attached = !host;
        for (UIGestureRecognizer *recognizer in host.gestureRecognizers)
            attached = attached || [recognizer isKindOfClass:NativeExtrasTouchRecorder.class];
        if (!attached)
            [host addGestureRecognizer:[[NativeExtrasTouchRecorder alloc] init]];
    }
}

} // namespace

void startRecordingTouches()
{
    attachRecorders();
    // a window gets its UIWindow when it is shown, and the focus after that
    QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged, qGuiApp,
                     [] { attachRecorders(); });
}

} // namespace NativeExtras
