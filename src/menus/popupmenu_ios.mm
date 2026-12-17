// SPDX-License-Identifier: BSD-3-Clause
// iOS: PopupMenu's system menu, a UIMenu. UIKit opens a UIMenu only itself, from a control or
// a long press; this backend puts a hidden UIButton that holds the menu
// (showsMenuAsPrimaryAction) on the item's place in Qt's view and calls its
// performPrimaryAction (iOS 17.4 or later), which opens the menu there as a tap on the button
// would (docs/decisions/0039). The button goes when the menu has gone. Compiled with ARC (see
// CMakeLists.txt). UIKit API as declared in the iOS 26.2 SDK (UIControl.h, UIButton.h,
// UIMenu.h, UIMenuElement.h, UIAction.h, UIContextMenuInteraction.h).
#include "popupmenu_p.h"

#include <QQuickItem>
#include <QQuickWindow>

#include <memory>
#include <utility>

#import <UIKit/UIKit.h>

// the hidden button that opens the menu; tells when the menu shows and when it goes
@interface NativeExtrasMenuButton : UIButton
@property (nonatomic, copy) void (^willDisplay)(void);
@property (nonatomic, copy) void (^willEnd)(id<UIContextMenuInteractionAnimating> animator);
@end

@implementation NativeExtrasMenuButton

- (void)contextMenuInteraction:(UIContextMenuInteraction *)interaction
        willDisplayMenuForConfiguration:(UIContextMenuConfiguration *)configuration
                               animator:(id<UIContextMenuInteractionAnimating>)animator
{
    [super contextMenuInteraction:interaction
            willDisplayMenuForConfiguration:configuration
                                   animator:animator];
    if (self.willDisplay)
        self.willDisplay();
}

- (void)contextMenuInteraction:(UIContextMenuInteraction *)interaction
        willEndForConfiguration:(UIContextMenuConfiguration *)configuration
                       animator:(id<UIContextMenuInteractionAnimating>)animator
{
    [super contextMenuInteraction:interaction
            willEndForConfiguration:configuration
                           animator:animator];
    if (self.willEnd)
        self.willEnd(animator);
}

@end

namespace NativeExtras {

namespace {

using Entry = PopupMenuBackend::Entry;

// what the button's blocks and the menu's actions share with the backend
struct MenuState
{
    PopupMenuBackend::Listener listener; // empty after hide() and once the menu has gone
    bool displayed = false;
};

// `state` by value: a block captures a reference parameter as a reference, which would
// dangle when the block runs
UIMenuElement *elementOf(const Entry &entry, std::shared_ptr<MenuState> state);

// The entries as UIMenu children. UIKit has no separator: the entries between two separators
// become a section, an inline UIMenu, which the system shows with a separator around it.
NSArray<UIMenuElement *> *childrenOf(const QList<Entry> &entries,
                                     const std::shared_ptr<MenuState> &state)
{
    NSMutableArray<NSMutableArray<UIMenuElement *> *> *sections =
            [NSMutableArray arrayWithObject:[NSMutableArray array]];
    for (const Entry &entry : entries) {
        if (entry.kind == Entry::Separator) {
            if (sections.lastObject.count > 0)
                [sections addObject:[NSMutableArray array]];
            continue;
        }
        [sections.lastObject addObject:elementOf(entry, state)];
    }
    if (sections.lastObject.count == 0 && sections.count > 1)
        [sections removeLastObject];
    if (sections.count == 1)
        return sections.firstObject;
    NSMutableArray<UIMenuElement *> *children = [NSMutableArray array];
    for (NSArray<UIMenuElement *> *section in sections) {
        [children addObject:[UIMenu menuWithTitle:@""
                                            image:nil
                                       identifier:nil
                                          options:UIMenuOptionsDisplayInline
                                         children:section]];
    }
    return children;
}

UIMenuElement *elementOf(const Entry &entry, std::shared_ptr<MenuState> state)
{
    UIImage *image =
            entry.iconName.isEmpty() ? nil : [UIImage systemImageNamed:entry.iconName.toNSString()];
    if (entry.kind == Entry::Submenu && entry.enabled) {
        return [UIMenu menuWithTitle:entry.text.toNSString()
                               image:image
                          identifier:nil
                             options:0
                            children:childrenOf(entry.entries, state)];
    }
    // a disabled sub-Menu shows as a disabled entry: a UIMenu cannot be disabled
    const int id = entry.id;
    UIAction *action = [UIAction actionWithTitle:entry.text.toNSString()
                                           image:image
                                      identifier:nil
                                         handler:^(__kindof UIAction *) {
                                             if (state->listener.chosen)
                                                 state->listener.chosen(id);
                                         }];
    UIMenuElementAttributes attributes = 0;
    if (!entry.enabled || entry.kind == Entry::Submenu)
        attributes |= UIMenuElementAttributesDisabled;
    if (entry.destructive)
        attributes |= UIMenuElementAttributesDestructive;
    action.attributes = attributes;
    if (entry.checkable && entry.checked)
        action.state = UIMenuElementStateOn;
    return action;
}

// the menu went: hiding, then closed, each once
void finish(const std::shared_ptr<MenuState> &state)
{
    PopupMenuBackend::Listener listener = std::exchange(state->listener, {});
    if (listener.hiding)
        listener.hiding();
    if (listener.closed)
        listener.closed();
}

class IosPopupMenuBackend : public PopupMenuBackend
{
public:
    ~IosPopupMenuBackend() override { hide(); }

    void show(const Request &request, Listener listener) override
    {
        m_state = std::make_shared<MenuState>();
        m_state->listener = std::move(listener);
        const std::shared_ptr<MenuState> state = m_state;
        QQuickItem *anchor = request.anchor;
        QQuickWindow *window = anchor ? anchor->window() : nullptr;
        UIView *view = window && window->handle()
                ? (__bridge UIView *)reinterpret_cast<void *>(window->winId())
                : nil;
        if (!view || !view.window) {
            qWarning("PopupMenu: the item's window is not shown, the menu is not opened");
            finishLater(state);
            return;
        }
        NativeExtrasMenuButton *button = [NativeExtrasMenuButton buttonWithType:UIButtonTypeCustom];
        // Qt's scene coordinates are the view's points
        button.frame = anchor->mapRectToScene(anchor->boundingRect()).toCGRect();
        button.hidden = YES;
        button.menu = [UIMenu menuWithChildren:childrenOf(request.entries, state)];
        button.showsMenuAsPrimaryAction = YES;
        // in the app's order, also when the menu opens upwards
        button.preferredMenuElementOrder = UIContextMenuConfigurationElementOrderFixed;
        __weak NativeExtrasMenuButton *weakButton = button;
        button.willDisplay = ^{ state->displayed = true; };
        button.willEnd = ^(id<UIContextMenuInteractionAnimating> animator) {
            // hiding now, closed when the menu has gone from the screen
            if (state->listener.hiding)
                std::exchange(state->listener.hiding, nullptr)();
            // The chosen action's handler runs before this (iOS 17 to 26); closed waits for
            // the run loop's next turn all the same, should a handler come with the animation.
            void (^gone)(void) = ^{
                [weakButton removeFromSuperview];
                finishLater(state);
            };
            if (animator)
                [animator addCompletion:gone];
            else
                gone();
        };
        [view addSubview:button];
        m_button = button;
        if (@available(iOS 17.4, *))
            [button performPrimaryAction];
        // UIKit shows the menu within performPrimaryAction (on iOS 17.4 to 26: about 10 to
        // 45 ms on a device). Should it not show at all, the menu counts as closed, so that
        // the next popup() is not refused.
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(NSEC_PER_SEC)),
                       dispatch_get_main_queue(), ^{
                           if (state->displayed || !state->listener.closed)
                               return;
                           qWarning("PopupMenu: UIKit did not show the menu");
                           [weakButton removeFromSuperview];
                           finish(state);
                       });
    }

    void hide() override
    {
        if (m_state)
            m_state->listener = {};
        NativeExtrasMenuButton *button = m_button;
        m_button = nil;
        [button.contextMenuInteraction dismissMenu];
        [button removeFromSuperview];
    }

private:
    // not from within popup(): the menu is not open yet for its caller. `state` by value, as
    // in elementOf().
    static void finishLater(std::shared_ptr<MenuState> state)
    {
        dispatch_async(dispatch_get_main_queue(), ^{ finish(state); });
    }

    std::shared_ptr<MenuState> m_state;
    __weak NativeExtrasMenuButton *m_button = nil;
};

} // namespace

// performPrimaryAction, which opens the menu, came with iOS 17.4
bool platformPopupMenuAvailable()
{
    if (@available(iOS 17.4, *))
        return true;
    return false;
}

std::unique_ptr<PopupMenuBackend> createPlatformPopupMenuBackend()
{
    return std::make_unique<IosPopupMenuBackend>();
}

// the Native backend is the one above, not Qt's own native menu
void hideHiddenQtNativeItems(QObject *) { }

void dropQtNativeMenu(QObject *) { }

} // namespace NativeExtras
