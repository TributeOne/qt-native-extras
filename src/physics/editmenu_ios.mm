// SPDX-License-Identifier: BSD-3-Clause
// iOS part of EditMenu. Compiled with ARC (see CMakeLists.txt). Qt 6.11.3 shows its text
// fields' menu with UIMenuController (qiostextinputoverlay.mm), a single object for the whole app
// that anyone may hide and show. Its entries come from the first responder, Qt's own, so they are
// the same when it is shown from here. The class is deprecated since iOS 16: once Qt uses
// UIEditMenuInteraction instead, isOpen() is never true and the menu is left alone.
//
// Qt has no hook for the entries: its responders answer canPerformAction:withSender:
// (qiostextresponder.mm:295 and :482). That answer is asked for as before, and only a yes that
// makes no sense at the field is turned down (editMenuOffers). The classes are found by name; if a
// later Qt has none of that name, its menu stays as it is.
//
// While the menu is open, Qt's tap recognizer (QIOSTapRecognizer, qiostextinputoverlay.mm:891)
// follows a tap anywhere to close the menu, and as it leaves cancelsTouchesInView at UIKit's YES,
// the tap never reaches the button or row it was meant for. Qt sets no delegate on it, so one is
// set here as soon as a field has the focus: UIKit asks it before each touch, which is the moment
// to say whether the tap goes on (editMenuTapGoesOn). When the menu opens is too late for the
// second of two quick taps, which may be down by then. Not needed any longer once a button outside
// the field reacts to the first tap without it.
#include "editmenu_p.h"
#include "texttaps_p.h"

#include <QDebug>
#include <QGuiApplication>
#include <QPointer>
#include <QRectF>
#include <QWindow>

#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include <optional>
#include <utility>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

// The delegate of Qt's tap recognizer; only there to know of a touch before the recognizer does
@interface NativeExtrasMenuTap : NSObject <UIGestureRecognizerDelegate>
@end

@implementation NativeExtrasMenuTap
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)recognizer shouldReceiveTouch:(UITouch *)touch
{
    const QPointF at = QPointF::fromCGPoint([touch locationInView:recognizer.view]);
    // In the field the second of quick taps goes on as well (texttaps_p.h), where the first opens
    // the menu. UIKit counts them: it may ask here before Qt has had the end of the first. Not
    // asked whether the menu is open, as it may be on its way; without it the recognizer fails
    // and nothing is canceled.
    recognizer.cancelsTouchesInView = !NativeExtras::editMenuTapGoesOn(at) && touch.tapCount < 2;
    return YES;
}
@end

namespace NativeExtras {

namespace {

std::optional<EditMenuEntry> entryOf(SEL action)
{
    if (action == @selector(select:))
        return EditMenuEntry::Select;
    if (action == @selector(selectAll:))
        return EditMenuEntry::SelectAll;
    if (action == @selector(copy:))
        return EditMenuEntry::Copy;
    if (action == @selector(cut:))
        return EditMenuEntry::Cut;
    return std::nullopt;
}

void filterEntries(NSString *className)
{
    Class responder = NSClassFromString(className);
    if (!responder) {
        qWarning("PlatformScroller: Qt's class %s not found, the edit menu keeps Qt's entries",
                 className.UTF8String);
        return;
    }
    using Answer = BOOL (*)(id, SEL, SEL, id);
    const SEL question = @selector(canPerformAction:withSender:);
    Method method = class_getInstanceMethod(responder, question);
    const auto qtAnswer = reinterpret_cast<Answer>(method_getImplementation(method));
    const IMP filtered = imp_implementationWithBlock(^BOOL(id self, SEL action, id sender) {
        if (!qtAnswer(self, question, action, sender))
            return NO;
        // Without a sender it is Qt that asks (QIOSMenu::filterFirstResponderActions): it leaves
        // those entries out of the context menu of a Qt Quick Controls field that the system
        // offers already. A no would bring the entry back from there.
        if (!sender)
            return YES;
        const std::optional<EditMenuEntry> entry = entryOf(action);
        return !entry || editMenuOffers(*entry, QGuiApplication::focusObject());
    });
    // Not method_setImplementation alone: where the class only inherits the method, that would
    // change it for all of UIKit
    if (!class_addMethod(responder, question, filtered, method_getTypeEncoding(method)))
        method_setImplementation(method, filtered);
}

void letTapsGoOn()
{
    static Class tapRecognizer = NSClassFromString(@"QIOSTapRecognizer");
    static NativeExtrasMenuTap *delegate = [[NativeExtrasMenuTap alloc] init];
    if (!tapRecognizer) {
        qWarning("PlatformScroller: Qt's class QIOSTapRecognizer not found, a tap that closes the "
                 "edit menu does nothing else");
        return;
    }
    // Qt adds a new one to the view of the focus window whenever the focus object changes
    const auto setDelegate = [] {
        QWindow *window = QGuiApplication::focusWindow();
        if (!window || !window->handle())
            return;
        UIView *view = (__bridge UIView *)reinterpret_cast<void *>(window->winId());
        for (UIGestureRecognizer *recognizer in view.gestureRecognizers) {
            if ([recognizer isMemberOfClass:tapRecognizer] && !recognizer.delegate)
                recognizer.delegate = delegate;
        }
    };
    // Qt has made it by then, as it was connected first (QIOSIntegration::m_textInputOverlay). Only
    // later would be too late: the keyboard takes its time to come, and UIKit delivers the next tap
    // before that. Later and at the menu as well, in case another Qt connects after this.
    QObject::connect(qGuiApp, &QGuiApplication::focusObjectChanged, qGuiApp, setDelegate);
    QObject::connect(qGuiApp, &QGuiApplication::focusObjectChanged, qGuiApp, setDelegate,
                     Qt::QueuedConnection);
    [NSNotificationCenter.defaultCenter
            addObserverForName:UIMenuControllerWillShowMenuNotification object:nil queue:nil
                    usingBlock:^(NSNotification *) { setDelegate(); }];
}

class IosEditMenu : public EditMenu
{
public:
    IosEditMenu()
    {
        filterEntries(@"QIOSTextInputResponder");
        filterEntries(@"QIOSTextResponder"); // of a read-only field
        letTapsGoOn();
        NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
        [center addObserverForName:UIMenuControllerWillHideMenuNotification object:nil queue:nil
                        usingBlock:^(NSNotification *) { m_closing = true; }];
        [center addObserverForName:UIMenuControllerDidHideMenuNotification object:nil queue:nil
                        usingBlock:^(NSNotification *) {
                            m_closing = false;
                            // at the next turn of the main loop, as Qt does when it reopens its own
                            dispatch_async(dispatch_get_main_queue(), ^{
                                if (m_closing)
                                    return; // again, and another notification follows
                                const bool wanted = !m_context.isNull();
                                m_context = nullptr;
                                const auto then = std::exchange(m_then, nullptr);
                                if (wanted && then)
                                    then();
                            });
                        }];
    }

    bool isOpen() const override { return UIMenuController.sharedMenuController.menuVisible; }
    void hide() override { [UIMenuController.sharedMenuController hideMenu]; }
    // with the same calls as Qt
    void show(QWindow *window, const QRectF &target) override
    {
        UIView *view = (__bridge UIView *)reinterpret_cast<void *>(window->winId());
        UIMenuController *menu = UIMenuController.sharedMenuController;
        [menu setTargetRect:target.toCGRect() inView:view];
        [menu setMenuVisible:YES animated:YES];
    }
    void whenClosed(QObject *context, std::function<void()> then) override
    {
        if (!m_closing) {
            then();
            return;
        }
        m_context = context;
        m_then = std::move(then);
    }

private:
    bool m_closing = false;
    QPointer<QObject> m_context;
    std::function<void()> m_then;
};

} // namespace

EditMenu *EditMenu::platform()
{
    static IosEditMenu menu;
    // not in the menu's constructor: it shows the menu
    [[maybe_unused]] static const auto *taps = new TextTaps(&menu, qGuiApp);
    return &menu;
}

} // namespace NativeExtras
