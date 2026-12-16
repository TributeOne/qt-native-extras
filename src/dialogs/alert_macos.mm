// SPDX-License-Identifier: BSD-3-Clause
// macOS: the Alert's backend, an NSAlert as a sheet of the window the alert belongs to.
// Compiled with ARC (see CMakeLists.txt). AppKit API as declared in the macOS 26.2 SDK
// (NSAlert.h, NSButton.h, NSWindow.h).
//
// NSAlert puts the first button it is given rightmost and gives it Return; a button titled
// "Cancel" gets Escape (NSAlert.h, addButtonWithTitle:). So the buttons go in as the Mac orders
// them: the app's last button first, Cancel last. Escape is given to the Cancel button whatever
// its text, and Return is taken from a destructive first button, so that a key alone never
// destroys anything.
#include "alertbackend_p.h"

#include <QList>
#include <QQuickItem>
#include <QQuickWindow>

#include <memory>
#include <utility>

#import <AppKit/AppKit.h>

namespace NativeExtras {

namespace {

class MacosAlertBackend : public AlertBackend
{
public:
    ~MacosAlertBackend() override { hide(); }

    void show(const Request &request, std::function<void(int)> finished) override
    {
        m_finished = std::make_shared<std::function<void(int)>>(std::move(finished));
        QQuickItem *anchor = request.anchor;
        QQuickWindow *window = anchor ? anchor->window() : nullptr;
        NSView *view = window && window->handle()
                ? (__bridge NSView *)reinterpret_cast<void *>(window->winId())
                : nil;
        NSWindow *parent = view.window;
        if (!parent) {
            qWarning("Alert: the window is not shown, not shown");
            finishLater(-1);
            return;
        }
        NSAlert *alert = [[NSAlert alloc] init];
        // NSAlert's message text is the bold one; a message without a title takes its place
        alert.messageText = (request.title.isEmpty() ? request.message : request.title)
                                    .toNSString();
        alert.informativeText = request.title.isEmpty() ? @"" : request.message.toNSString();
        QList<int> order; // the app's index of each button, in the order they go in
        int cancel = -1;
        for (qsizetype i = request.buttons.size() - 1; i >= 0; --i) {
            if (request.buttons.at(i).role == AlertButton::Cancel)
                cancel = int(i);
            else
                order.append(int(i));
        }
        if (cancel >= 0)
            order.append(cancel);
        for (qsizetype position = 0; position < order.size(); ++position) {
            const Button &button = request.buttons.at(order.at(position));
            NSButton *ns = [alert addButtonWithTitle:button.text.toNSString()];
            if (button.role == AlertButton::Destructive) {
                ns.hasDestructiveAction = YES;
                if (position == 0)
                    ns.keyEquivalent = @"";
            } else if (button.role == AlertButton::Cancel) {
                ns.keyEquivalent = @"\033";
            }
        }
        const std::shared_ptr<std::function<void(int)>> callback = m_finished;
        m_alert = alert;
        m_parent = parent;
        [alert beginSheetModalForWindow:parent
                      completionHandler:^(NSModalResponse response) {
                          // the first three are NSAlertFirstButtonReturn and on, and every
                          // later one counts on from the third (NSAlert.h)
                          const qsizetype position = response - NSAlertFirstButtonReturn;
                          const int index = position >= 0 && position < order.size()
                                  ? order.at(position)
                                  : -1;
                          if (auto f = std::exchange(*callback, nullptr))
                              f(index);
                      }];
    }

    void hide() override
    {
        if (m_finished)
            *m_finished = nullptr;
        NSAlert *alert = m_alert;
        NSWindow *parent = m_parent;
        m_alert = nil;
        if (alert && parent && alert.window.sheetParent == parent)
            [parent endSheet:alert.window returnCode:NSModalResponseAbort];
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
    NSAlert *m_alert = nil;
    __weak NSWindow *m_parent = nil;
};

} // namespace

bool platformAlertAvailable()
{
    return true;
}

std::unique_ptr<AlertBackend> createPlatformAlertBackend()
{
    return std::make_unique<MacosAlertBackend>();
}

} // namespace NativeExtras
