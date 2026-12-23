// SPDX-License-Identifier: BSD-3-Clause
// iOS: Keyboard's inset from the keyboard notifications, animated along with the keyboard as
// Flutter's engine does it (FlutterKeyboardInsetManager.mm, ported in keyboardinset.cpp): a
// hidden view is animated inside the notification, where UIKit gives the animation the
// keyboard's own curve; if that animation is a spring, its parameters are evaluated per
// frame, otherwise the view's presentation layer is read. Compiled with ARC (see
// CMakeLists.txt). Everything runs on the main thread, which is also Qt's GUI thread. No
// UIKit type leaves this file.
//
// followsCursor: Qt's iOS plugin moves the whole window for the text cursor
// (QIOSInputContext::scrollToCursor, Qt 6.11 qiosinputcontext.mm:441-501) and has no switch
// for it. It moves the window only while its gesture recognizer that hides the keyboard
// (QIOSKeyboardListener) is attached to the window: scrollableRootView() (:429-438) answers
// nil without it, and every path of the scroll starts there. Qt attaches the recognizer to
// the focus window's UIWindow on every focus window change (:617-618); removing it after
// that is the hook. Qt still gets its keyboard notifications (the recognizer observes them
// whether attached or not), so QInputMethod keeps working. The recognizer is found by its
// class name; if a later Qt moves the window anyway, a warning says so.
//
// Whose keyboard it is (keyboardinset_p.h) is asked of UIKit, at every keyboard notification
// and at every change of Qt's focus window: UIKit posts the notifications at once, while Qt
// hears of a new focus window through a queued call, so Qt's focus window may still be the
// old one inside a notification. The first responder is found the public way, by an action
// sent to nobody (UIApplication.h, sendAction:to:from:forEvent: with a nil target goes to
// the first responder). It has the keyboard if it takes keys (UIKeyInput); it is Qt's if a
// view of a Qt window is in its responder chain, or if it is Qt's own text responder.
#include "keyboard.h"
#include "keyboard_p.h"

#include <QDebug>
#include <QGuiApplication>
#include <QPointer>
#include <QWindow>

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

@interface UIResponder (NativeExtrasKeyboard)
- (void)nativeExtrasKeyboardFirstResponder:(id)sender;
@end

static __weak UIResponder *s_firstResponder = nil;

@implementation UIResponder (NativeExtrasKeyboard)
- (void)nativeExtrasKeyboardFirstResponder:(id)sender
{
    s_firstResponder = self;
}
@end

namespace NativeExtras {

namespace {

QPointer<Keyboard> s_keyboard;
bool s_observing = false;
UIView *s_animationView = nil;

bool s_followsCursor = true;
UIGestureRecognizer *s_qtListener = nil; // Qt's recognizer while it is taken off
bool s_detachPending = false; // switched off while Qt had the window moved
bool s_warned = false;

// Qt's focus window, or the first window shown
QWindow *qtWindow()
{
    QWindow *window = QGuiApplication::focusWindow();
    if (window && window->handle())
        return window;
    for (QWindow *w : QGuiApplication::topLevelWindows()) {
        if (w->handle() && w->isVisible())
            return w;
    }
    return nullptr;
}

UIView *viewOf(QWindow *window)
{
    return window ? (__bridge UIView *)reinterpret_cast<void *>(window->winId()) : nil;
}

// the Qt view Qt's own keyboard handling is about
UIView *qtView()
{
    return viewOf(qtWindow());
}

struct Owned
{
    KeyboardOwner owner = KeyboardOwner::None;
    QWindow *window = nullptr; // Qt's window, for the two owners that are one
};

Owned ownedBy(QWindow *window)
{
    if (!window)
        return {};
    return { keyboardWindowIsHosted(window) ? KeyboardOwner::HostedWindow
                                            : KeyboardOwner::OwnWindow,
             window };
}

// whose keyboard it is, or would be, right now (see the head of the file)
Owned keyboardOwner()
{
    s_firstResponder = nil;
    [UIApplication.sharedApplication sendAction:@selector(nativeExtrasKeyboardFirstResponder:)
                                             to:nil
                                           from:nil
                                       forEvent:nil];
    UIResponder *first = s_firstResponder;
    s_firstResponder = nil;
    if (!first || ![first conformsToProtocol:@protocol(UIKeyInput)])
        return {};
    for (UIResponder *responder = first; responder; responder = responder.nextResponder) {
        if (![responder isKindOfClass:UIView.class])
            continue;
        for (QWindow *window : QGuiApplication::allWindows()) {
            if (window->handle() && window->type() != Qt::ForeignWindow
                && viewOf(window) == responder) {
                return ownedBy(window);
            }
        }
    }
    // Qt's text responder passes its keys on to the view of Qt's focus window, which it
    // has none of for a moment (QIOSTextResponder, Qt 6.11 qiostextresponder.mm)
    if ([NSStringFromClass([first class]) hasPrefix:@"QIOSText"])
        return ownedBy(qtWindow());
    return { KeyboardOwner::SystemView, nullptr };
}

// the last keyboard that was told, for a focus window that changes while it is up
struct Shown
{
    QRectF endFrame;
    KeyboardMode mode = KeyboardMode::Hidden;
    double duration = 0.25;
};
Shown s_shown;

// in the screen's coordinates, as the keyboard's frame; a window Qt moved for the cursor (a
// layer transform) does not change the view's geometry
QRectF onScreen(UIView *view)
{
    return QRectF::fromCGRect([view convertRect:view.bounds
                              toCoordinateSpace:view.window.windowScene.screen.coordinateSpace]);
}

bool windowMoved(UIWindow *window)
{
    UIView *root = window.rootViewController.view;
    return root && !CATransform3DIsIdentity(root.layer.sublayerTransform);
}

void applyFollowsCursor()
{
    UIWindow *window = qtView().window;
    if (!window)
        return;
    if (s_followsCursor) {
        s_detachPending = false;
        if (s_qtListener && !s_qtListener.view)
            [window addGestureRecognizer:s_qtListener];
        return;
    }
    for (UIGestureRecognizer *recognizer in window.gestureRecognizers) {
        if (![NSStringFromClass([recognizer class]) isEqualToString:@"QIOSKeyboardListener"])
            continue;
        // Taken off while the window is moved, Qt could not move it back
        if (windowMoved(window)) {
            s_detachPending = true;
            return;
        }
        s_detachPending = false;
        s_qtListener = recognizer;
        [window removeGestureRecognizer:recognizer];
        return;
    }
}

void warnIfMoved()
{
    if (s_followsCursor || s_detachPending || s_warned)
        return;
    UIWindow *window = qtView().window;
    if (window && windowMoved(window)) {
        s_warned = true;
        qWarning("Keyboard: Qt moved the window for the keyboard although followsCursor is "
                 "false; this Qt version is not covered by the hook (keyboard_ios.mm)");
    }
}

KeyboardNotification kindOf(NSNotificationName name)
{
    if ([name isEqualToString:UIKeyboardWillShowNotification])
        return KeyboardNotification::WillShow;
    if ([name isEqualToString:UIKeyboardWillHideNotification])
        return KeyboardNotification::WillHide;
    return KeyboardNotification::WillChangeFrame;
}

} // namespace

class KeyboardBackend::Platform
{
public:
    static void handle(NSNotification *notification);
    static void focusWindowChanged();
    static void startAnimation(UIView *view, double duration);
};

// FlutterKeyboardInsetManager.mm:41-89
void KeyboardBackend::Platform::handle(NSNotification *notification)
{
    Keyboard *keyboard = s_keyboard;
    if (!keyboard)
        return;
    const KeyboardNotification kind = kindOf(notification.name);
    NSDictionary *info = notification.userInfo;
    // another app's keyboard (:125-137); its hiding is still taken (:92-97)
    id isLocal = info[UIKeyboardIsLocalUserInfoKey];
    if (kind != KeyboardNotification::WillHide && isLocal && ![isLocal boolValue])
        return;
    const CGRect begin = [info[UIKeyboardFrameBeginUserInfoKey] CGRectValue];
    const CGRect end = [info[UIKeyboardFrameEndUserInfoKey] CGRectValue];
    const QRectF endFrame = QRectF::fromCGRect(end);
    if (keyboardNotificationIgnored(kind, endFrame))
        return;
    // Whose keyboard it is. A keyboard that is told while nothing that takes keys is the
    // first responder is taken as Qt's, as before there were other owners.
    Owned owned = keyboardOwner();
    if (owned.owner == KeyboardOwner::None)
        owned = ownedBy(qtWindow());
    // the system's view is in no Qt window: the hidden view's animation still needs one
    UIView *view = viewOf(owned.window ? owned.window : qtWindow());
    UIScreen *screen = view.window.windowScene.screen;
    if (!view || !screen)
        return;

    const KeyboardMode mode = keyboardMode(kind, endFrame,
                                           QSizeF::fromCGSize(screen.bounds.size));
    const qreal inset = keyboardInsetOf(owned.owner, endFrame, onScreen(view), mode);
    const double duration = [info[UIKeyboardAnimationDurationUserInfoKey] doubleValue];
    const bool showing = begin.origin.y > end.origin.y;
    s_shown = { endFrame, mode, duration > 0 ? duration : s_shown.duration };

    const auto action = keyboard->change(inset, mode, duration, showing,
                                         mode != KeyboardMode::Hidden);
    if (action == KeyboardInsetAnimation::Action::Start)
        startAnimation(view, duration);
    else if (action == KeyboardInsetAnimation::Action::Jump && s_animationView)
        [s_animationView.layer removeAllAnimations];
}

// The keyboard stays and the focus went elsewhere, without a notification: into a window in
// a native container, back out of it, or to a view of the system. The inset goes to what the
// keyboard is to its new owner, along the keyboard's last duration.
void KeyboardBackend::Platform::focusWindowChanged()
{
    Keyboard *keyboard = s_keyboard;
    if (!keyboard || s_shown.mode == KeyboardMode::Hidden)
        return;
    const Owned owned = keyboardOwner();
    UIView *view = viewOf(owned.window ? owned.window : qtWindow());
    if (!view.window.windowScene.screen)
        return;
    const std::optional<qreal> inset = keyboardInsetAfterFocusChange(
            owned.owner, s_shown.endFrame, onScreen(view), s_shown.mode);
    if (!inset || qFuzzyCompare(*inset + 1, keyboard->targetInset() + 1))
        return;
    const auto action = keyboard->change(*inset, s_shown.mode, s_shown.duration,
                                         *inset > keyboard->targetInset(), true);
    if (action == KeyboardInsetAnimation::Action::Start)
        startAnimation(view, s_shown.duration);
}

// FlutterKeyboardInsetManager.mm:249-315 and :331-347
void KeyboardBackend::Platform::startAnimation(UIView *view, double duration)
{
    Keyboard *keyboard = s_keyboard;
    if (!s_animationView) {
        s_animationView = [[UIView alloc] init];
        s_animationView.hidden = YES;
        s_animationView.userInteractionEnabled = NO;
    }
    // in the UIWindow rather than in Qt's view, whose subviews are Qt's windows
    UIWindow *host = view.window;
    if (s_animationView.superview != host)
        [host addSubview:s_animationView];
    UIView *animated = s_animationView;
    [animated.layer removeAllAnimations];
    animated.frame = CGRectMake(0, keyboard->inset(), 0, 0);

    const quint64 generation = keyboard->generation();
    const qreal target = keyboard->targetInset();
    keyboard->setSampler([animated]() -> std::optional<qreal> {
        CALayer *layer = animated.layer.presentationLayer;
        if (!layer)
            return std::nullopt;
        return layer.frame.origin.y;
    });
    [UIView animateWithDuration:duration
        animations:^{
            animated.frame = CGRectMake(0, target, 0, 0);
            [animated layoutIfNeeded];
            CAAnimation *animation = [animated.layer animationForKey:@"position"];
            if ([animation isKindOfClass:[CASpringAnimation class]] && s_keyboard) {
                CASpringAnimation *spring = (CASpringAnimation *)animation;
                s_keyboard->setSpring({ spring.stiffness, spring.damping, spring.mass,
                                        spring.initialVelocity });
            }
        }
        completion:^(BOOL) {
            Keyboard *k = s_keyboard;
            if (!k || k->generation() != generation)
                return; // replaced by another animation
            k->finish(generation);
            [animated removeFromSuperview];
        }];
}

void KeyboardBackend::attach(Keyboard *keyboard)
{
    s_keyboard = keyboard;
    if (s_observing)
        return;
    s_observing = true;
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    // delivered at once (queue nil): the hidden view's animation has to be set up inside
    // the notification to get the keyboard's curve
    for (NSNotificationName name in @[ UIKeyboardWillShowNotification,
                                       UIKeyboardWillHideNotification,
                                       UIKeyboardWillChangeFrameNotification ]) {
        [center addObserverForName:name
                            object:nil
                             queue:nil
                        usingBlock:^(NSNotification *n) { Platform::handle(n); }];
    }
    [center addObserverForName:UIKeyboardDidShowNotification
                        object:nil
                         queue:nil
                    usingBlock:^(NSNotification *) { warnIfMoved(); }];
    [center addObserverForName:UIKeyboardDidHideNotification
                        object:nil
                         queue:nil
                    usingBlock:^(NSNotification *) {
                        if (s_detachPending)
                            applyFollowsCursor();
                    }];
    // connected after Qt's input context (created with the platform plugin), so this runs
    // after Qt attached its recognizer to the new focus window
    QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged, qGuiApp, [] {
        applyFollowsCursor();
        Platform::focusWindowChanged();
    });
}

void KeyboardBackend::detach(Keyboard *keyboard)
{
    if (s_keyboard == keyboard)
        s_keyboard = nullptr;
}

void KeyboardBackend::setFollowsCursor(bool follows)
{
    s_followsCursor = follows;
    applyFollowsCursor();
}

} // namespace NativeExtras
