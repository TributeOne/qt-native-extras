// SPDX-License-Identifier: BSD-3-Clause
// iOS: TextEditMenu's backend, a UIEditMenuInteraction (iOS 16), as Flutter 3.47.9's engine shows
// the system's menu for its own text (FlutterTextInputPlugin.mm: the interaction at :878, the
// menu built in editMenuInteraction:menuForConfiguration:suggestedActions:, shown at a target
// rect). Compiled with ARC (see CMakeLists.txt). UIKit API as declared in the iOS 26.2 SDK
// (UIEditMenuInteraction.h, UIResponder.h, UIPasteboard.h, UIReferenceLibraryViewController.h,
// UIActivityViewController.h).
//
// UIKit knows nothing of the text, which Qt draws. The interaction sits on a view of this
// backend that lies over Qt's view, lets every touch through, and is the responder the
// interaction asks: it can perform the system's actions the app asked for, so the menu's
// Cut, Copy, Paste, Select and Select All are UIKit's own commands with UIKit's labels, taken
// from the suggested actions as Flutter takes them. The view does none of them itself: it tells the
// app, which edits its text. For Paste it reads the pasteboard inside the system's paste
// command, as Flutter's engine does (paste:), so the system asks no permission; reading it
// later through Qt's clipboard would. Look Up and Share show UIKit's own views of the
// selected text (UIReferenceLibraryViewController, UIActivityViewController), as Flutter's
// platform plugin does (FlutterPlatformPlugin.mm, showLookUpViewController:,
// showShareViewController:).
#include "texteditmenu_p.h"

#include <QQuickItem>
#include <QQuickWindow>

#include <memory>
#include <utility>

#import <UIKit/UIKit.h>

namespace {

using Action = NativeExtras::TextEditMenuBackend::Action;

// what the view's blocks and actions share with the backend
struct MenuState
{
    NativeExtras::TextEditMenuBackend::Listener listener; // empty after hide() or once closed
    QList<Action> actions;
    QString selectedText;
    CGRect target = CGRectNull; // in the view's coordinates
    bool presented = false;
};

SEL selectorOf(Action::Kind kind)
{
    switch (kind) {
    case Action::Cut:
        return @selector(cut:);
    case Action::Copy:
        return @selector(copy:);
    case Action::Paste:
        return @selector(paste:);
    case Action::Select:
        return @selector(select:);
    case Action::SelectAll:
        return @selector(selectAll:);
    case Action::LookUp:
    case Action::Share:
    case Action::Custom:
        break;
    }
    return nullptr;
}

// what presents Look Up and Share: the top of what the window's root presents
UIViewController *presenterOf(UIView *view)
{
    UIViewController *presenter = view.window.rootViewController;
    while (presenter.presentedViewController && !presenter.presentedViewController.beingDismissed)
        presenter = presenter.presentedViewController;
    return presenter;
}

} // namespace

@interface NativeExtrasTextEditMenuView : UIView <UIEditMenuInteractionDelegate>
@property (nonatomic, strong) UIEditMenuInteraction *interaction;
- (void)setState:(std::shared_ptr<MenuState>)state;
@end

@implementation NativeExtrasTextEditMenuView {
    std::shared_ptr<MenuState> _state;
}

- (void)setState:(std::shared_ptr<MenuState>)state
{
    _state = std::move(state);
}

// every touch goes on to Qt's view below
- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event
{
    return nil;
}

- (int)indexOfKind:(Action::Kind)kind
{
    if (!_state)
        return -1;
    for (qsizetype i = 0; i < _state->actions.size(); ++i) {
        if (_state->actions.at(i).kind == kind)
            return int(i);
    }
    return -1;
}

- (void)choose:(int)index pasted:(const QString &)pasted
{
    if (index >= 0 && _state && _state->listener.chosen)
        std::exchange(_state->listener.chosen, nullptr)(index, pasted);
}

// the system's actions the app asked for, Paste only with text to paste (as Flutter's
// engine: hasStrings asks no permission); nothing else, so the menu suggests nothing else
- (BOOL)canPerformAction:(SEL)action withSender:(id)sender
{
    for (const Action &a : _state ? _state->actions : QList<Action>()) {
        if (selectorOf(a.kind) == action)
            return a.kind != Action::Paste || UIPasteboard.generalPasteboard.hasStrings;
    }
    return NO;
}

- (void)cut:(id)sender
{
    [self choose:[self indexOfKind:Action::Cut] pasted:QString()];
}

- (void)copy:(id)sender
{
    [self choose:[self indexOfKind:Action::Copy] pasted:QString()];
}

- (void)paste:(id)sender
{
    // read here, inside the system's paste command
    NSString *text = UIPasteboard.generalPasteboard.string;
    if (text)
        [self choose:[self indexOfKind:Action::Paste] pasted:QString::fromNSString(text)];
}

// UITextView's Select in the menu at a caret: the app selects the word there
- (void)select:(id)sender
{
    [self choose:[self indexOfKind:Action::Select] pasted:QString()];
}

- (void)selectAll:(id)sender
{
    [self choose:[self indexOfKind:Action::SelectAll] pasted:QString()];
}

// depth first, as Flutter's searchCommandWithSelector:element:
- (UICommand *)commandWithSelector:(SEL)selector in:(UIMenuElement *)element
{
    if ([element isKindOfClass:UICommand.class])
        return ((UICommand *)element).action == selector ? (UICommand *)element : nil;
    if ([element isKindOfClass:UIMenu.class]) {
        for (UIMenuElement *child in ((UIMenu *)element).children) {
            if (UICommand *command = [self commandWithSelector:selector in:child])
                return command;
        }
    }
    return nil;
}

- (void)showLookUp
{
    UIViewController *presenter = presenterOf(self);
    if (!presenter || !_state)
        return;
    [presenter presentViewController:[[UIReferenceLibraryViewController alloc]
                                             initWithTerm:_state->selectedText.toNSString()]
                            animated:YES
                          completion:nil];
}

- (void)showShare
{
    UIViewController *presenter = presenterOf(self);
    if (!presenter || !_state)
        return;
    UIActivityViewController *controller = [[UIActivityViewController alloc]
            initWithActivityItems:@[_state->selectedText.toNSString()]
            applicationActivities:nil];
    // a popover on an iPad, pointing at the selection
    if (UIPopoverPresentationController *popover = controller.popoverPresentationController) {
        popover.sourceView = self;
        popover.sourceRect = _state->target;
    }
    [presenter presentViewController:controller animated:YES completion:nil];
}

- (UIMenu *)editMenuInteraction:(UIEditMenuInteraction *)interaction
           menuForConfiguration:(UIEditMenuConfiguration *)configuration
               suggestedActions:(NSArray<UIMenuElement *> *)suggestedActions
{
    UIMenu *suggested = [UIMenu menuWithChildren:suggestedActions];
    NSMutableArray<UIMenuElement *> *items = [NSMutableArray array];
    if (!_state)
        return [UIMenu menuWithChildren:items];
    __weak NativeExtrasTextEditMenuView *weakSelf = self;
    for (qsizetype i = 0; i < _state->actions.size(); ++i) {
        const Action &action = _state->actions.at(i);
        const int index = int(i);
        if (SEL selector = selectorOf(action.kind)) {
            // UIKit's own command, which it offers when canPerformAction: says yes
            if (UICommand *command = [self commandWithSelector:selector in:suggested])
                [items addObject:command];
            continue;
        }
        [items addObject:[UIAction actionWithTitle:action.title.toNSString()
                                             image:nil
                                        identifier:nil
                                           handler:^(__kindof UIAction *) {
                                               NativeExtrasTextEditMenuView *view = weakSelf;
                                               if (!view)
                                                   return;
                                               const Action::Kind kind = view->_state
                                                       ? view->_state->actions.value(index).kind
                                                       : Action::Custom;
                                               if (kind == Action::LookUp)
                                                   [view showLookUp];
                                               else if (kind == Action::Share)
                                                   [view showShare];
                                               [view choose:index pasted:QString()];
                                           }]];
    }
    return [UIMenu menuWithChildren:items];
}

- (CGRect)editMenuInteraction:(UIEditMenuInteraction *)interaction
        targetRectForConfiguration:(UIEditMenuConfiguration *)configuration
{
    return _state ? _state->target : CGRectNull;
}

- (void)editMenuInteraction:(UIEditMenuInteraction *)interaction
        willPresentMenuForConfiguration:(UIEditMenuConfiguration *)configuration
                               animator:(id<UIEditMenuInteractionAnimating>)animator
{
    if (_state)
        _state->presented = true;
}

// The chosen action runs before the menu goes; closed follows when it has gone, at the run
// loop's next turn all the same
- (void)editMenuInteraction:(UIEditMenuInteraction *)interaction
        willDismissMenuForConfiguration:(UIEditMenuConfiguration *)configuration
                               animator:(id<UIEditMenuInteractionAnimating>)animator
{
    std::shared_ptr<MenuState> state = _state;
    __weak NativeExtrasTextEditMenuView *weakSelf = self;
    [animator addCompletion:^{
        dispatch_async(dispatch_get_main_queue(), ^{
            [weakSelf removeFromSuperview];
            if (state && state->listener.closed) {
                state->listener.chosen = nullptr;
                std::exchange(state->listener.closed, nullptr)();
            }
        });
    }];
}

@end

namespace NativeExtras {

namespace {

class IosTextEditMenuBackend : public TextEditMenuBackend
{
public:
    ~IosTextEditMenuBackend() override { hide(); }

    void show(const Request &request, Listener listener) override
    {
        auto state = std::make_shared<MenuState>();
        state->listener = std::move(listener);
        state->actions = request.actions;
        state->selectedText = request.selectedText;
        m_state = state;
        QQuickItem *item = request.item;
        QQuickWindow *window = item ? item->window() : nullptr;
        UIView *qtView = window && window->handle()
                ? (__bridge UIView *)reinterpret_cast<void *>(window->winId())
                : nil;
        if (!qtView || !qtView.window) {
            qWarning("TextEditMenu: the item's window is not shown, nothing shown");
            closeLater(state);
            return;
        }
        NativeExtrasTextEditMenuView *view =
                [[NativeExtrasTextEditMenuView alloc] initWithFrame:qtView.bounds];
        view.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        [view setState:state];
        view.interaction = [[UIEditMenuInteraction alloc] initWithDelegate:view];
        [view addInteraction:view.interaction];
        [qtView addSubview:view];
        m_view = view;
        // Qt's scene coordinates are the view's points
        state->target = item->mapRectToScene(request.rect).toCGRect();
        const CGPoint source =
                CGPointMake(CGRectGetMidX(state->target), CGRectGetMidY(state->target));
        [view.interaction
                presentEditMenuWithConfiguration:[UIEditMenuConfiguration
                                                         configurationWithIdentifier:nil
                                                                         sourcePoint:source]];
        // Should UIKit not show it at all, the menu counts as closed after a second
        __weak NativeExtrasTextEditMenuView *weakView = view;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(NSEC_PER_SEC)),
                       dispatch_get_main_queue(), ^{
                           if (state->presented || !state->listener.closed)
                               return;
                           qWarning("TextEditMenu: UIKit did not show the menu");
                           [weakView removeFromSuperview];
                           state->listener.chosen = nullptr;
                           std::exchange(state->listener.closed, nullptr)();
                       });
    }

    void hide() override
    {
        if (m_state)
            m_state->listener = {};
        NativeExtrasTextEditMenuView *view = m_view;
        m_view = nil;
        [view.interaction dismissMenu];
        [view removeFromSuperview];
    }

private:
    // not from within show(): the menu is not open yet for its caller. `state` by value: a
    // block captures a reference parameter as a reference.
    static void closeLater(std::shared_ptr<MenuState> state)
    {
        dispatch_async(dispatch_get_main_queue(), ^{
            if (state->listener.closed)
                std::exchange(state->listener.closed, nullptr)();
        });
    }

    std::shared_ptr<MenuState> m_state;
    __weak NativeExtrasTextEditMenuView *m_view = nil;
};

} // namespace

// UIEditMenuInteraction came with iOS 16; the module's iOS code needs iOS 17 (the deployment
// target of nativeextras_ios_backend)
bool platformTextEditMenuAvailable()
{
    return true;
}

std::unique_ptr<TextEditMenuBackend> createPlatformTextEditMenuBackend()
{
    return std::make_unique<IosTextEditMenuBackend>();
}

} // namespace NativeExtras
