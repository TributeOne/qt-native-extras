// SPDX-License-Identifier: BSD-3-Clause
#include "keysaftercontainer_p.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QLoggingCategory>
#include <QtGui/QGuiApplication>
#include <QtGui/QInputMethod>
#include <QtGui/QInputMethodQueryEvent>
#include <QtGui/QWindow>

#import <UIKit/UIKit.h>

Q_STATIC_LOGGING_CATEGORY(lcKeys, "nativeextras.dialogs.keys")

@interface UIResponder (NativeExtrasKeysAfterContainer)
- (void)nativeExtrasKeysFirstResponder:(id)sender;
@end

static __weak UIResponder *s_first = nil;

@implementation UIResponder (NativeExtrasKeysAfterContainer)
- (void)nativeExtrasKeysFirstResponder:(id)sender
{
    (void)sender;
    s_first = self;
}
@end

namespace NativeExtras {

namespace {

// an action nobody is named for goes to the key window's first responder
UIResponder *firstResponder()
{
    s_first = nil;
    [UIApplication.sharedApplication sendAction:@selector(nativeExtrasKeysFirstResponder:)
                                             to:nil
                                           from:nil
                                       forEvent:nil];
    UIResponder *first = s_first;
    s_first = nil;
    return first;
}

bool focusTakesText()
{
    QObject *focus = QGuiApplication::focusObject();
    if (!focus)
        return false;
    QInputMethodQueryEvent query(Qt::ImEnabled | Qt::ImReadOnly);
    QCoreApplication::sendEvent(focus, &query);
    return takesText(query.value(Qt::ImEnabled).toBool(), query.value(Qt::ImReadOnly).toBool());
}

// since the last settleKeysAfterContainer(), and for how long a change of Qt's focus is
// taken for the focus coming back from a container
QElapsedTimer s_since;
constexpr qint64 followFocusFor = 1000;

// last: the late look, which decides whatever Qt's focus is
void settleNow(const char *when, bool last)
{
    if (!qGuiApp)
        return;
    UIResponder *first = firstResponder();
    // the common case: no text responder of Qt, and Qt's focus object is not even asked
    if (!first || !isQtTextResponderName(NSStringFromClass(first.class).UTF8String))
        return;
    const bool settled = last || QGuiApplication::focusWindow() != nullptr;
    const KeysAfterContainer what = keysAfterContainer(true, focusTakesText(), settled);
    qCDebug(lcKeys) << when << "at" << (s_since.isValid() ? s_since.elapsed() : -1)
                    << "ms: a text responder of Qt is first, focus window"
                    << QGuiApplication::focusWindow() << "->"
                    << (what == KeysAfterContainer::AskQt ? "ask Qt"
                        : what == KeysAfterContainer::Resign ? "resign" : "leave");
    switch (what) {
    case KeysAfterContainer::Leave:
        break;
    case KeysAfterContainer::AskQt:
        // nothing has changed, so Qt keeps the responder it has and makes it the first one
        // if it is not (QIOSInputContext::update()); the one UIKit put back then loses the
        // keyboard to it without a gap
        QGuiApplication::inputMethod()->update(Qt::ImEnabled);
        break;
    case KeysAfterContainer::Resign:
        [first resignFirstResponder];
        break;
    }
}

} // namespace

// When to look. UIKit puts the responder back at the end of the dismissal, Qt's focus comes
// back to the window below on its own time (asked for when the container starts to go, told
// by Qt a turn of the event loop or more later), and neither says when it is done. On an
// iPhone 15 Pro Max with iOS 27.2 the responder was back by the look at the next turn of
// the run loop after viewDidDisappear for a box and a sheet closed from code; an Alert has
// it back while it still goes. So:
// - at the next turn of the run loop and 0.15 s later, without resigning while Qt has no
//   focus window (the keyboard would go down only to come back with the focus);
// - whenever Qt's focus object changes within a second of the call: that is Qt's state
//   becoming final, the moment the rule is meant for;
// - whenever a keyboard is about to show within that second: that is UIKit having put a
//   responder back (after an Alert it does so about 70 ms after the dismissal began, long
//   before the alert's controller has gone);
// - once more after 0.6 s, whatever Qt's focus is: the fallback, after which a responder
//   that serves nobody would stay for good.
void settleKeysAfterContainer()
{
    static bool following = false;
    if (!std::exchange(following, true)) {
        QObject::connect(qGuiApp, &QGuiApplication::focusObjectChanged, qGuiApp, [] {
            if (s_since.isValid() && s_since.elapsed() < followFocusFor)
                settleNow("focus object changed", false);
        });
        // never removed: one observer for the program's life, which does nothing outside
        // of the second after a call
        [NSNotificationCenter.defaultCenter
                addObserverForName:UIKeyboardWillShowNotification
                            object:nil
                             queue:NSOperationQueue.mainQueue
                        usingBlock:^(NSNotification *) {
                            if (!s_since.isValid() || s_since.elapsed() >= followFocusFor)
                                return;
                            // when the responder has it, not from within UIKit's telling
                            dispatch_async(dispatch_get_main_queue(),
                                           ^{ settleNow("keyboard will show", false); });
                        }];
    }
    s_since.start();
    dispatch_async(dispatch_get_main_queue(), ^{ settleNow("next turn", false); });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(0.15 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{ settleNow("0.15 s", false); });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(0.6 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{ settleNow("0.6 s", true); });
}

} // namespace NativeExtras
