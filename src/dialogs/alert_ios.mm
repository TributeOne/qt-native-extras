// SPDX-License-Identifier: BSD-3-Clause
// iOS: the Alert's backend, a UIAlertController presented by the view controller at the top of
// the window the alert belongs to. Compiled with ARC (see CMakeLists.txt). UIKit API as declared
// in the iOS 26.2 SDK (UIAlertController.h, UIPopoverPresentationController.h).
#include "alertbackend_p.h"
#include "keysaftercontainer_p.h"
#include "presenter_ios_p.h"

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

#include <memory>
#include <utility>

#import <UIKit/UIKit.h>
#import <objc/runtime.h>

// Goes with the alert's controller and tells when that goes: an alert that something else
// dismissed (the box it was presented over closed, say) ends as one without a button.
// UIAlertController is not for subclassing (UIAlertController.h), and no delegate hears of
// a dismissal from code.
@interface NativeExtrasAlertEnd : NSObject
@property (nonatomic, copy) void (^onEnd)(void);
@end

@implementation NativeExtrasAlertEnd
- (void)dealloc
{
    // An alert is a presented controller as a container is: UIKit puts back who had the
    // keyboard before it came, a text responder Qt has dropped (under an alert the field
    // below loses the focus), and its keyboard comes up again for nobody
    // (keysaftercontainer_p.h; seen on an iPhone with iOS 27.2). Here for an alert that
    // something else dismissed; a button and hide() say it earlier.
    dispatch_async(dispatch_get_main_queue(), ^{ NativeExtras::settleKeysAfterContainer(); });
    void (^end)(void) = self.onEnd;
    if (!end)
        return;
    // the controller may be released on any thread, and in the middle of a dismissal
    dispatch_async(dispatch_get_main_queue(), end);
}
@end

namespace NativeExtras {

namespace {

UIAlertActionStyle actionStyle(AlertButton::Role role)
{
    switch (role) {
    case AlertButton::Cancel:
        return UIAlertActionStyleCancel;
    case AlertButton::Destructive:
        return UIAlertActionStyleDestructive;
    case AlertButton::Default:
        break;
    }
    return UIAlertActionStyleDefault;
}

class IosAlertBackend : public AlertBackend
{
public:
    ~IosAlertBackend() override { hide(); }

    void show(const Request &request, std::function<void(int)> finished) override
    {
        m_finished = std::make_shared<std::function<void(int)>>(std::move(finished));
        QQuickItem *anchor = request.anchor;
        QQuickWindow *window = anchor ? anchor->window() : nullptr;
        UIView *view = window && window->handle()
                ? (__bridge UIView *)reinterpret_cast<void *>(window->winId())
                : nil;
        UIViewController *presenter = view ? presenterOf(view) : nil;
        if (!presenter) {
            qWarning("Alert: the window is not shown, not shown");
            finishLater(-1);
            return;
        }
        auto toNs = [](const QString &text) { return text.isEmpty() ? nil : text.toNSString(); };
        UIAlertController *controller = [UIAlertController
                alertControllerWithTitle:toNs(request.title)
                                 message:toNs(request.message)
                          preferredStyle:request.style == Alert::ActionSheet
                                  ? UIAlertControllerStyleActionSheet
                                  : UIAlertControllerStyleAlert];
        const std::shared_ptr<std::function<void(int)>> callback = m_finished;
        for (qsizetype i = 0; i < request.buttons.size(); ++i) {
            const Button &button = request.buttons.at(i);
            const int index = int(i);
            [controller addAction:[UIAlertAction actionWithTitle:button.text.toNSString()
                                                           style:actionStyle(button.role)
                                                         handler:^(UIAlertAction *) {
                                                             // the alert goes from here on
                                                             settleKeysAfterContainer();
                                                             if (auto f = std::exchange(*callback,
                                                                                        nullptr))
                                                                 f(index);
                                                         }]];
        }
        // An action sheet is a popover on an iPad, which points at the item the alert belongs
        // to; an iPhone does not ask for it.
        if (UIPopoverPresentationController *popover = controller.popoverPresentationController) {
            const QRectF rect = anchor->mapRectToScene(anchor->boundingRect());
            popover.sourceView = view;
            popover.sourceRect = rect.toCGRect();
        }
        // without a button: only if none was chosen and hide() did not come first
        NativeExtrasAlertEnd *end = [[NativeExtrasAlertEnd alloc] init];
        end.onEnd = ^{
            if (auto f = std::exchange(*callback, nullptr))
                f(-1);
        };
        static const char endKey = 0;
        objc_setAssociatedObject(controller, &endKey, end, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        m_controller = controller;
        // Not while a transition runs on what presents it, nor before a container the app
        // has just closed there has gone: over that one the alert would go with it.
        __weak UIView *weakView = view;
        whenClearToPresent(presenter, ^{
            UIView *view = weakView;
            // closed meanwhile (hide() takes the callback away)
            if (!view || !*callback)
                return;
            [presenterOf(view) presentViewController:controller animated:YES completion:nil];
        });
    }

    void hide() override
    {
        if (m_finished)
            *m_finished = nullptr;
        UIAlertController *controller = m_controller;
        m_controller = nil;
        if (controller.presentingViewController && !controller.beingDismissed) {
            settleKeysAfterContainer();
            [controller dismissViewControllerAnimated:YES completion:nil];
        }
    }

private:
    // not from within open(): the alert is not open yet for its caller
    void finishLater(int index)
    {
        const std::shared_ptr<std::function<void(int)>> callback = m_finished;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (auto f = std::exchange(*callback, nullptr))
                f(index);
        });
    }

    std::shared_ptr<std::function<void(int)>> m_finished;
    __weak UIAlertController *m_controller = nil;
};

} // namespace

bool platformAlertAvailable()
{
    return true;
}

std::unique_ptr<AlertBackend> createPlatformAlertBackend()
{
    return std::make_unique<IosAlertBackend>();
}

} // namespace NativeExtras
