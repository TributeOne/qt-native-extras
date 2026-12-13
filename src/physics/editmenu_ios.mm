// SPDX-License-Identifier: BSD-3-Clause
// iOS part of EditMenu. Compiled with ARC (see CMakeLists.txt). Qt 6.11.3 shows its text
// fields' menu with UIMenuController (qiostextinputoverlay.mm), a single object for the whole app
// that anyone may hide and show. Its entries come from the first responder, Qt's own, so they are
// the same when it is shown from here. The class is deprecated since iOS 16: once Qt uses
// UIEditMenuInteraction instead, isOpen() is never true and nothing here does anything.
#include "editmenu_p.h"

#include <QPointer>
#include <QRectF>
#include <QWindow>

#import <UIKit/UIKit.h>

#include <utility>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace NativeExtras {

namespace {

class IosEditMenu : public EditMenu
{
public:
    IosEditMenu()
    {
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
    return &menu;
}

} // namespace NativeExtras
