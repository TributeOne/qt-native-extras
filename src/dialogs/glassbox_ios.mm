// SPDX-License-Identifier: BSD-3-Clause
// iOS: GlassBox's native backend, the container. A view controller presented over the full
// screen from the top of what the anchor window's root presents (as alert_ios.mm) shows a
// dim and, in the middle of the room above the keyboard, a UIVisualEffectView with the
// system's glass (UIGlassEffect, iOS 26). The app's item lies in a window of its own
// (HostedContent), whose view is a direct subview of the controller's view, held on the
// glass by constraints: a sibling over the glass, not in the effect view's contentView.
// hostedcontent_ios.mm says why. Auto Layout moves glass and Qt's view together, also with
// the keyboard. Compiled with ARC (see CMakeLists.txt). UIKit API as declared in the iOS 26.2
// SDK (UIGlassEffect.h, UICornerConfiguration.h, UIKeyboardLayoutGuide.h, UIViewController.h,
// UIAccessibility.h). No UIKit type leaves this file.
#include "glassboxbackend_p.h"
#include "hostedcontent_p.h"
#include "keysaftercontainer_p.h"
#include "presenter_ios_p.h"

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

namespace {

// the corners of the box, as a UIAlertController's view has them (read on iOS 27.2)
const CGFloat boxCornerRadius = 34;
const CGFloat boxDimAlpha = 0.2;
// the least height of the room for the box, whatever the keyboard leaves
const CGFloat boxLeastRoom = 44;
const NSTimeInterval boxInDuration = 0.25;
const NSTimeInterval boxOutDuration = 0.2;

} // namespace

// The controller's view: covers the screen; VoiceOver's escape gesture counts as a press
// beside the box.
@interface NativeExtrasGlassBoxStage : UIView
@property (nonatomic, copy) void (^onEscape)(void);
@end

@implementation NativeExtrasGlassBoxStage
- (BOOL)accessibilityPerformEscape
{
    if (!self.onEscape)
        return NO;
    self.onEscape();
    return YES;
}
@end

@interface NativeExtrasGlassBoxController : UIViewController <NativeExtrasPresented>
@property (nonatomic, strong) UIView *dim;
@property (nonatomic, strong) UIVisualEffectView *glass;
// Qt's view, once attached
@property (nonatomic, weak) UIView *content;
// a press on the dim, or VoiceOver's escape
@property (nonatomic, copy) void (^onOutside)(void);
@property (nonatomic, copy) void (^onLayout)(void);
// dismissed, by whatever hand
@property (nonatomic, copy) void (^onDismissed)(void);
// NativeExtrasPresented
@property (nonatomic) BOOL leaving;
- (instancetype)initWithFrame:(CGRect)frame;
- (void)setBoxHeight:(CGFloat)height;
- (void)attachContent:(UIView *)view;
- (void)animateOut:(void (^)(void))completion;
@end

@implementation NativeExtrasGlassBoxController {
    CGRect _frame;
    NSLayoutConstraint *_height;
    BOOL _cameIn;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    if ((self = [super initWithNibName:nil bundle:nil]))
        _frame = frame;
    return self;
}

- (void)loadView
{
    NativeExtrasGlassBoxStage *stage = [[NativeExtrasGlassBoxStage alloc] initWithFrame:_frame];
    stage.backgroundColor = UIColor.clearColor;
    stage.opaque = NO;
    // nothing behind the box is an element while it is open
    stage.accessibilityViewIsModal = YES;
    __weak NativeExtrasGlassBoxController *weakSelf = self;
    stage.onEscape = ^{
        if (weakSelf.onOutside)
            weakSelf.onOutside();
    };

    self.dim = [[UIView alloc] initWithFrame:stage.bounds];
    self.dim.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    self.dim.backgroundColor = [UIColor colorWithWhite:0 alpha:boxDimAlpha];
    [self.dim addGestureRecognizer:[[UITapGestureRecognizer alloc]
                                           initWithTarget:self
                                                   action:@selector(dimTapped:)]];
    [stage addSubview:self.dim];

    // the effect comes with the opening animation
    self.glass = [[UIVisualEffectView alloc] initWithEffect:nil];
    self.glass.translatesAutoresizingMaskIntoConstraints = NO;
    if (@available(iOS 26.0, *)) {
        self.glass.cornerConfiguration = [UICornerConfiguration
                configurationWithRadius:[UICornerRadius fixedRadius:boxCornerRadius]];
    }
    [stage addSubview:self.glass];

    // The room for the box: below the upper safe area, above the keyboard (or the lower safe
    // area, where the keyboard layout guide rests without a keyboard). The box is in its
    // middle, as wide as an alert and as high as the content asks, and never larger than it.
    // What the content asks is a wish of low priority: a nearly required one moves the
    // keyboard layout guide instead (seen on iOS 27.2: a content higher than the room pushed
    // the guide's top down to the screen's edge, and the box stood under the keyboard).
    // The room has a floor, and its upper edge is what gives way for it (just above the
    // wishes): where the keyboard leaves less than that below the safe area, in landscape
    // say, the required constraints would contradict each other otherwise.
    const CGFloat margin = NativeExtras::glassBoxMargin;
    UILayoutGuide *room = [[UILayoutGuide alloc] init];
    [stage addLayoutGuide:room];
    NSLayoutConstraint *width =
            [self.glass.widthAnchor constraintEqualToConstant:NativeExtras::glassBoxWidth];
    _height = [self.glass.heightAnchor constraintEqualToConstant:1];
    width.priority = UILayoutPriorityDefaultLow;
    _height.priority = UILayoutPriorityDefaultLow;
    NSLayoutConstraint *top =
            [room.topAnchor constraintEqualToAnchor:stage.safeAreaLayoutGuide.topAnchor
                                           constant:margin];
    top.priority = UILayoutPriorityDefaultLow + 1;
    [NSLayoutConstraint activateConstraints:@[
        top,
        [room.heightAnchor constraintGreaterThanOrEqualToConstant:boxLeastRoom],
        [room.bottomAnchor constraintEqualToAnchor:stage.keyboardLayoutGuide.topAnchor
                                          constant:-margin],
        [room.leadingAnchor constraintEqualToAnchor:stage.leadingAnchor constant:margin],
        [room.trailingAnchor constraintEqualToAnchor:stage.trailingAnchor constant:-margin],
        [self.glass.centerXAnchor constraintEqualToAnchor:room.centerXAnchor],
        [self.glass.centerYAnchor constraintEqualToAnchor:room.centerYAnchor],
        [self.glass.widthAnchor constraintLessThanOrEqualToAnchor:room.widthAnchor],
        [self.glass.heightAnchor constraintLessThanOrEqualToAnchor:room.heightAnchor],
        width,
        _height,
    ]];
    self.view = stage;
}

// the height the content asks for at the box's width
- (void)setBoxHeight:(CGFloat)height
{
    [self loadViewIfNeeded];
    _height.constant = std::ceil(height);
    [self.view setNeedsLayout];
}

// Qt's view over the glass, with the glass's frame and corners
- (void)attachContent:(UIView *)view
{
    self.content = view;
    view.layer.cornerRadius = boxCornerRadius;
    view.layer.cornerCurve = kCACornerCurveContinuous;
    view.layer.masksToBounds = YES;
    view.translatesAutoresizingMaskIntoConstraints = NO;
    [NSLayoutConstraint activateConstraints:@[
        [view.leadingAnchor constraintEqualToAnchor:self.glass.leadingAnchor],
        [view.trailingAnchor constraintEqualToAnchor:self.glass.trailingAnchor],
        [view.topAnchor constraintEqualToAnchor:self.glass.topAnchor],
        [view.bottomAnchor constraintEqualToAnchor:self.glass.bottomAnchor],
    ]];
    // what the opening animation starts from
    self.dim.alpha = 0;
    view.alpha = 0;
    [self.view layoutIfNeeded];
}

- (void)viewDidAppear:(BOOL)animated
{
    [super viewDidAppear:animated];
    if (!std::exchange(_cameIn, YES))
        [self animateIn];
}

- (void)viewDidLayoutSubviews
{
    [super viewDidLayoutSubviews];
    if (self.onLayout)
        self.onLayout();
}

// Gone, or only covered by something presented over it? UIKit does not promise either sign
// for a controller that is taken along with the one below it: asked now, and again when the
// call has returned and UIKit has finished its books. (A container of the module below this
// one says so itself, presenterGoes.)
- (void)viewDidDisappear:(BOOL)animated
{
    [super viewDidDisappear:animated];
    // UIKit puts back who had the keyboard before the container came: a responder Qt
    // has replaced since (keysaftercontainer_p.h)
    NativeExtras::settleKeysAfterContainer();
    if (self.beingDismissed || !self.presentingViewController) {
        if (self.onDismissed)
            self.onDismissed();
        return;
    }
    __weak NativeExtrasGlassBoxController *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        NativeExtrasGlassBoxController *strongSelf = weakSelf;
        if (strongSelf && !strongSelf.presentingViewController && !strongSelf.viewIfLoaded.window
            && strongSelf.onDismissed) {
            strongSelf.onDismissed();
        }
    });
}

// NativeExtrasPresented
- (void)presenterGoes
{
    if (self.onDismissed)
        self.onDismissed();
}

- (void)dimTapped:(UITapGestureRecognizer *)recognizer
{
    if (self.onOutside)
        self.onOutside();
}

// As the system's alerts come: the dim and the content fade, the glass forms, and all of it
// settles from slightly larger. The scale is a transform of the stage's sublayers, since
// Qt's view takes none of its own (quiview.mm:214-215).
- (void)animateIn
{
    UIVisualEffect *effect = nil;
    if (@available(iOS 26.0, *))
        effect = [UIGlassEffect effectWithStyle:UIGlassEffectStyleRegular];
    UIView *content = self.content;
    CABasicAnimation *scale = [CABasicAnimation animationWithKeyPath:@"sublayerTransform"];
    scale.fromValue = [NSValue valueWithCATransform3D:CATransform3DMakeScale(1.1, 1.1, 1)];
    scale.toValue = [NSValue valueWithCATransform3D:CATransform3DIdentity];
    scale.duration = boxInDuration;
    scale.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];
    [self.view.layer addAnimation:scale forKey:@"nativeExtrasBoxIn"];
    [UIView animateWithDuration:boxInDuration
                          delay:0
                        options:UIViewAnimationOptionCurveEaseOut
                     animations:^{
                         self.dim.alpha = 1;
                         content.alpha = 1;
                         self.glass.effect = effect;
                     }
                     completion:nil];
}

- (void)animateOut:(void (^)(void))completion
{
    UIView *content = self.content;
    self.view.userInteractionEnabled = NO;
    [UIView animateWithDuration:boxOutDuration
            delay:0
            options:UIViewAnimationOptionCurveEaseIn | UIViewAnimationOptionBeginFromCurrentState
            animations:^{
                self.dim.alpha = 0;
                content.alpha = 0;
                self.glass.effect = nil;
            }
            completion:^(BOOL) { completion(); }];
}

@end

namespace NativeExtras {

namespace {

// One box on the screen. The backend owns it; the controller's blocks, the animation's end
// and the connections reach it through weak pointers and find nothing once it is torn down.
struct Box
{
    GlassBoxBackend::Listener listener;
    std::unique_ptr<HostedContent> content;
    NativeExtrasGlassBoxController *controller = nil;
    bool hiding = false;

    // Off the screen at once, by whatever way: the keyboard focus goes back to the window
    // below, the item goes back (HostedContent), then the listener hears of it.
    void tearDown()
    {
        NativeExtrasGlassBoxController *shown = std::exchange(controller, nil);
        if (!shown)
            return;
        // every way out ends here, also where the controller was taken along with what
        // presented it and never said that it disappeared (keysaftercontainer_p.h)
        settleKeysAfterContainer();
        shown.leaving = YES;
        shown.onLayout = nil;
        shown.onOutside = nil;
        shown.onDismissed = nil;
        // a container of the module that is presented over the box goes first
        tellPresentedOf(shown);
        if (!std::exchange(hiding, true) && content)
            content->returnFocus();
        // Through the presenter: that takes the box and whatever is presented over it, an
        // alert say. Also while a transition of UIKit's runs (the way out of a sheet below).
        dismissForSure(shown);
        content.reset();
        const GlassBoxBackend::Listener told = std::exchange(listener, {});
        if (told.closed)
            told.closed();
    }
};

class IosGlassBoxBackend : public GlassBoxBackend
{
public:
    ~IosGlassBoxBackend() override { hide(true); }

    bool show(const Request &request, Listener listener) override
    {
        QQuickItem *anchor = request.anchor;
        QQuickWindow *window = anchor ? anchor->window() : nullptr;
        UIView *anchorView = window && window->handle()
                ? (__bridge UIView *)reinterpret_cast<void *>(window->winId())
                : nil;
        UIViewController *presenter = anchorView ? presenterOf(anchorView) : nil;
        if (!presenter || !request.content) {
            qWarning("GlassBox: the window is not shown, not shown");
            return false;
        }
        const CGRect screen = anchorView.window.bounds;
        NativeExtrasGlassBoxController *controller =
                [[NativeExtrasGlassBoxController alloc] initWithFrame:screen];
        controller.modalPresentationStyle = UIModalPresentationOverFullScreen;
        // Unknown is the system's appearance
        controller.overrideUserInterfaceStyle =
                request.colorScheme == Qt::ColorScheme::Dark ? UIUserInterfaceStyleDark
                : request.colorScheme == Qt::ColorScheme::Light ? UIUserInterfaceStyleLight
                : UIUserInterfaceStyleUnspecified;
        [controller loadViewIfNeeded];

        auto content = std::make_unique<HostedContent>(request.content, window);
        content->moveIntoWindow(
                std::min(glassBoxWidth, CGRectGetWidth(screen) - 2 * glassBoxMargin));
        // The controller's view is the host while its frame begins at (0, 0), before it is
        // presented (hostedcontent_ios.mm)
        if (!content->showIn(WId((__bridge void *)controller.view))) {
            qWarning("GlassBox: no window for the box's view, not shown");
            return false;
        }
        [controller setBoxHeight:content->implicitHeight()];
        [controller attachContent:(__bridge UIView *)reinterpret_cast<void *>(
                                          content->window()->winId())];

        const auto box = std::make_shared<Box>();
        m_box = box;
        box->listener = std::move(listener);
        box->controller = controller;
        box->content = std::move(content);
        HostedContent *hosted = box->content.get();
        const std::weak_ptr<Box> weak = box;
        QObject::connect(hosted, &HostedContent::implicitHeightChanged, hosted, [weak] {
            const std::shared_ptr<Box> box = weak.lock();
            if (box && box->controller && box->content)
                [box->controller setBoxHeight:box->content->implicitHeight()];
        });
        // The box cannot stay without its item or its window. Not from within their
        // destructors: it goes when they have returned to the event loop.
        const auto withdraw = [weak] {
            if (const std::shared_ptr<Box> box = weak.lock())
                box->tearDown();
        };
        QObject::connect(hosted, &HostedContent::itemDestroyed, hosted, withdraw,
                         Qt::QueuedConnection);
        QObject::connect(window, &QObject::destroyed, hosted, withdraw, Qt::QueuedConnection);

        controller.onLayout = ^{
            const std::shared_ptr<Box> box = weak.lock();
            if (box && box->content)
                box->content->hostLaidOut();
        };
        controller.onOutside = ^{
            const std::shared_ptr<Box> box = weak.lock();
            // a copy: what it calls may tear the box down, or open another
            const std::function<void()> pressed =
                    box && !box->hiding ? box->listener.outsidePressed : nullptr;
            if (pressed)
                pressed();
        };
        // by another hand than this backend's, which takes the block away first: something
        // dismissed what presented the box
        controller.onDismissed = ^{
            if (const std::shared_ptr<Box> box = weak.lock())
                box->tearDown();
        };
        // Not while a transition runs on what presents it, nor before what the app has closed
        // there has gone (a sheet that is still on its way out): UIKit may refuse it, and
        // says nothing.
        __weak UIView *weakAnchor = anchorView;
        whenClearToPresent(presenter, ^{
            const std::shared_ptr<Box> box = weak.lock();
            UIView *anchorView = weakAnchor;
            // closed or taken away meanwhile
            if (!box || box->controller != controller || box->hiding)
                return;
            UIViewController *presenter = anchorView ? presenterOf(anchorView) : nil;
            if (!presenter) {
                box->tearDown();
                return;
            }
            [presenter presentViewController:controller
                                    animated:NO
                                  completion:^{
                                      // Qt gives a child window in a foreign view no focus
                                      // by itself
                                      const std::shared_ptr<Box> box = weak.lock();
                                      if (box && box->content && !box->hiding)
                                          box->content->takeFocus();
                                  }];
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(1.0 * NSEC_PER_SEC)),
                           dispatch_get_main_queue(), ^{
                               const std::shared_ptr<Box> box = weak.lock();
                               // refused: nothing shows, and the box says that it could not stay
                               if (box && box->controller == controller
                                   && !controller.presentingViewController
                                   && !controller.viewIfLoaded.window) {
                                   box->tearDown();
                               }
                           });
        });
        return true;
    }

    void hide(bool now) override
    {
        const std::shared_ptr<Box> box = m_box;
        if (!box || !box->controller)
            return;
        if (now) {
            box->tearDown();
            return;
        }
        // once: a second call starts no second animation
        if (std::exchange(box->hiding, true))
            return;
        // from here on nothing is presented over it (presenterOf)
        box->controller.leaving = YES;
        // a container of the module that is presented over the box goes first
        tellPresentedOf(box->controller);
        if (box->content)
            box->content->returnFocus();
        const std::weak_ptr<Box> weak = box;
        [box->controller animateOut:^{
            if (const std::shared_ptr<Box> box = weak.lock())
                box->tearDown();
        }];
    }

private:
    std::shared_ptr<Box> m_box;
};

} // namespace

bool platformGlassBoxAvailable()
{
    if (@available(iOS 26.0, *))
        return true;
    return false;
}

std::unique_ptr<GlassBoxBackend> createPlatformGlassBoxBackend()
{
    if (!platformGlassBoxAvailable())
        return nullptr;
    return std::make_unique<IosGlassBoxBackend>();
}

} // namespace NativeExtras
