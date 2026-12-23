// SPDX-License-Identifier: BSD-3-Clause
// iOS: Sheet's native backend, the container. A view controller presented as a sheet of the
// system (UISheetPresentationController) from the top of what the anchor window's root
// presents, with one detent as high as the app's item asks to be. Material, corners, grabber,
// dim, the way it comes and goes and its gestures are the system's. The app's item lies in a
// window of its own (HostedContent), whose view is a direct subview of a "stage": a view in
// the sheet that is kept where the window is. hostedcontent_ios.mm says why Qt's view has to
// lie in such a view; here the sheet moves, and below its largest height the system shows it
// smaller than it is (it floats), so the stage follows both. Compiled with ARC (see
// CMakeLists.txt). UIKit API as declared in the iOS 26.2 SDK (UISheetPresentationController.h,
// UIPresentationController.h, UIGestureRecognizerSubclass.h,
// UIViewControllerTransitionCoordinator.h). No UIKit type leaves this file.
#include "hostedcontent_p.h"
#include "keysaftercontainer_p.h"
#include "presenter_ios_p.h"
#include "sheetbackend_p.h"
#include "sheetmotion_p.h"

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#import <UIKit/UIGestureRecognizerSubclass.h>
#import <UIKit/UIKit.h>

namespace {

// The travel after which the gate decides whose a drag over a list is: below the 10 points
// at which UIKit's pan and a Flickable begin, so neither has moved anything by then
const CGFloat gateSlop = 6;
// how often the watch looks where the sheet lies
const NSTimeInterval watchInterval = 0.25;
// after a finger left the sheet, the system's spring has brought it to rest by then
const NSTimeInterval settleDelay = 0.5;

// Where the keyboard ended up, by its last notification, in the screen's coordinates; null
// before the first one. UIKit has no call that tells where the keyboard is, and a sheet has
// to know its edge when it comes up: followed from the time the app makes its first Sheet
// (preparePlatformSheet), not only while a sheet is open. (A view's keyboardLayoutGuide does
// not serve in a sheet: it leaves the scale of a floating sheet out, and in the middle of
// the sheet's layout passes it gave heights that no keyboard had.)
CGRect s_keyboardEnd = CGRectNull;

void followKeyboard()
{
    static bool following = false;
    if (std::exchange(following, true))
        return;
    for (NSNotificationName name in
         @[ UIKeyboardWillChangeFrameNotification, UIKeyboardDidChangeFrameNotification ]) {
        [NSNotificationCenter.defaultCenter
                addObserverForName:name
                            object:nil
                             queue:nil
                        usingBlock:^(NSNotification *notification) {
                            s_keyboardEnd = [notification.userInfo[UIKeyboardFrameEndUserInfoKey]
                                    CGRectValue];
                        }];
    }
}

// the keyboard's upper edge in `window`; far below it without a keyboard
CGFloat keyboardTopIn(UIWindow *window)
{
    if (!window || CGRectIsNull(s_keyboardEnd))
        return CGFLOAT_MAX;
    const CGRect keyboard = [window convertRect:s_keyboardEnd
                            fromCoordinateSpace:window.windowScene.screen.coordinateSpace];
    return !CGRectIsEmpty(keyboard) && CGRectIntersectsRect(keyboard, window.bounds)
            ? CGRectGetMinY(keyboard)
            : CGFLOAT_MAX;
}

bool nearlyEqual(CGFloat a, CGFloat b)
{
    return std::abs(a - b) < 0.01;
}

bool nearlyEqual(CGRect a, CGRect b)
{
    return nearlyEqual(CGRectGetMinX(a), CGRectGetMinX(b))
            && nearlyEqual(CGRectGetMinY(a), CGRectGetMinY(b))
            && nearlyEqual(CGRectGetWidth(a), CGRectGetWidth(b))
            && nearlyEqual(CGRectGetHeight(a), CGRectGetHeight(b));
}

} // namespace

// Kept where the window is, and as large, whatever place and scale the system gives the
// sheet it lies in: a point of the stage is that point of the window. Takes no touch itself.
@interface NativeExtrasSheetStage : UIView
@end

@implementation NativeExtrasSheetStage
- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event
{
    UIView *hit = [super hitTest:point withEvent:event];
    return hit == self ? nil : hit;
}
@end

// The sheet's own view. VoiceOver's escape gesture sends the sheet away as a press beside it
// does: answered here, so that the reason does not hang on the order of UIKit's calls.
@interface NativeExtrasSheetView : UIView
// false where the sheet is held open
@property (nonatomic, copy) BOOL (^onEscape)(void);
@end

@implementation NativeExtrasSheetView
- (BOOL)accessibilityPerformEscape
{
    return self.onEscape && self.onEscape();
}
@end

// Decides between the sheet's own pan and the content. The pans of the views the sheet lies
// in have to wait until this recognizer fails (the controller is its delegate). It decides
// once, when a finger has travelled gateSlop:
// - sideways: it begins. The drag is the content's (a slider, a list that goes sideways, a
//   row that is swiped, a selection in a field), and what waited fails.
// - up or down where nothing scrolls, or down over a list that is at its beginning: it
//   fails. The sheet has the drag, and UIKit cancels the touch in Qt's view.
// - every other drag over a list: it begins, the drag is the list's.
// A recognizer that only failed when the finger lifts would let the waiting pan recognize
// for that moment: UIKit then cancels the touch in Qt's view instead of ending it, and a
// list is never flicked. It cancels and delays no touch itself.
@interface NativeExtrasSheetDragGate : UIGestureRecognizer
// what scrolls at a point of the content's view: HostedContent::Scroll flags
@property (nonatomic, copy) int (^scrollAt)(CGPoint point);
@property (nonatomic, weak) UIView *content;
// the last finger has left
@property (nonatomic, copy) void (^onFinished)(void);
@end

@implementation NativeExtrasSheetDragGate {
    // where each finger that is down came down, in the content's view. All of them: a finger
    // that lifts while another one drags a list must not end the gate.
    NSMapTable<UITouch *, NSValue *> *_starts;
    BOOL _decided;
}

- (instancetype)init
{
    if (self = [super initWithTarget:nil action:nil]) {
        self.cancelsTouchesInView = NO;
        self.delaysTouchesBegan = NO;
        self.delaysTouchesEnded = NO;
        _starts = [NSMapTable strongToStrongObjectsMapTable];
    }
    return self;
}

- (void)reset
{
    [super reset];
    [_starts removeAllObjects];
    _decided = NO;
}

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    (void)event;
    UIView *content = self.content;
    for (UITouch *touch in touches) {
        if (content && touch.view && [touch.view isDescendantOfView:content]) {
            [_starts setObject:[NSValue valueWithCGPoint:[touch locationInView:content]]
                        forKey:touch];
        }
    }
    // on nothing of the content (the sheet's own edge): the sheet's
    if (_starts.count == 0 && !_decided) {
        _decided = YES;
        self.state = UIGestureRecognizerStateFailed;
    }
}

- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    (void)event;
    if (_decided) {
        if (self.state == UIGestureRecognizerStateBegan
            || self.state == UIGestureRecognizerStateChanged) {
            self.state = UIGestureRecognizerStateChanged;
        }
        return;
    }
    for (UITouch *touch in touches) {
        NSValue *start = [_starts objectForKey:touch];
        if (!start)
            continue;
        const CGPoint from = start.CGPointValue;
        const CGPoint now = [touch locationInView:self.content];
        const CGFloat dx = now.x - from.x, dy = now.y - from.y;
        if (std::max(std::abs(dx), std::abs(dy)) < gateSlop)
            continue;
        _decided = YES;
        bool sheets = false;
        if (std::abs(dy) > std::abs(dx)) {
            const int scroll = self.scrollAt ? self.scrollAt(from) : 0;
            sheets = scroll == NativeExtras::HostedContent::ScrollsNothing
                    || (dy > 0 && !(scroll & NativeExtras::HostedContent::ScrollsBack));
        }
        self.state = sheets ? UIGestureRecognizerStateFailed : UIGestureRecognizerStateBegan;
        return;
    }
}

- (void)finish:(NSSet<UITouch *> *)touches cancelled:(BOOL)cancelled
{
    for (UITouch *touch in touches)
        [_starts removeObjectForKey:touch];
    if (_starts.count > 0)
        return;
    if (self.state == UIGestureRecognizerStateBegan
        || self.state == UIGestureRecognizerStateChanged) {
        self.state = cancelled ? UIGestureRecognizerStateCancelled : UIGestureRecognizerStateEnded;
    } else if (self.state == UIGestureRecognizerStatePossible) {
        self.state = UIGestureRecognizerStateFailed;
    }
    if (self.onFinished)
        self.onFinished();
}

- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    (void)event;
    [self finish:touches cancelled:NO];
}

- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    (void)event;
    [self finish:touches cancelled:YES];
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

@end

@interface NativeExtrasSheetController
    : UIViewController <UISheetPresentationControllerDelegate, UIGestureRecognizerDelegate,
                        NativeExtrasPresented>
@property (nonatomic, strong) NativeExtrasSheetStage *stage;
@property (nonatomic, strong) NativeExtrasSheetDragGate *gate;
// Qt's view, once attached
@property (nonatomic, weak) UIView *content;
// how much smaller than its own points the system shows the sheet (1: as it is), and the
// size Qt's view has got, by the last alignment
@property (nonatomic, readonly) CGFloat shownScale;
@property (nonatomic, readonly) CGSize shownSize;
// the stage and Qt's view were put where the sheet lies now
@property (nonatomic, copy) void (^onAligned)(void);
// a person sent the sheet away: with a swipe, or else with a press beside it
@property (nonatomic, copy) void (^onPersonDismissed)(BOOL swipe);
// gone from the screen by another hand: what presented it was dismissed, or the backend
// asked for it
@property (nonatomic, copy) void (^onDismissed)(void);
// NativeExtrasPresented
@property (nonatomic) BOOL leaving;
- (instancetype)initWithFrame:(CGRect)frame;
- (void)attachContent:(UIView *)view;
- (void)align;
@end

@implementation NativeExtrasSheetController {
    CGRect _frame;
    CGFloat _shownScale;
    CGSize _shownSize;
    // what the stage was last aligned for: the sheet's rectangle in the window, the window's
    // bounds and the keyboard's edge
    CGRect _alignedSheet;
    CGRect _alignedWindow;
    CGFloat _alignedKeyboard;
    // where the watch saw the sheet at its last look
    CGRect _watched;
    NSTimer *_watch;
    NSMutableArray<UIPanGestureRecognizer *> *_pans;
    BOOL _personDismissing;
    BOOL _swipe;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    if ((self = [super initWithNibName:nil bundle:nil])) {
        _frame = frame;
        _shownScale = 1;
        _alignedSheet = CGRectNull;
        _watched = CGRectNull;
        _pans = [NSMutableArray array];
        NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
        [center addObserver:self selector:@selector(keyboardMoved:)
                       name:UIKeyboardWillChangeFrameNotification object:nil];
        [center addObserver:self selector:@selector(keyboardMoved:)
                       name:UIKeyboardDidChangeFrameNotification object:nil];
    }
    return self;
}

- (CGFloat)shownScale
{
    return _shownScale;
}

- (CGSize)shownSize
{
    return _shownSize;
}

- (void)dealloc
{
    [_watch invalidate];
    for (UIPanGestureRecognizer *pan in _pans)
        [pan removeTarget:self action:@selector(panned:)];
}

- (void)loadView
{
    NativeExtrasSheetView *view = [[NativeExtrasSheetView alloc] initWithFrame:_frame];
    // the system's own material shows
    view.backgroundColor = UIColor.clearColor;
    self.stage = [[NativeExtrasSheetStage alloc] initWithFrame:view.bounds];
    self.stage.backgroundColor = UIColor.clearColor;
    [view addSubview:self.stage];
    self.gate = [[NativeExtrasSheetDragGate alloc] init];
    self.gate.delegate = self;
    __weak NativeExtrasSheetController *weakSelf = self;
    self.gate.onFinished = ^{ [weakSelf alignWhenSettled]; };
    [view addGestureRecognizer:self.gate];
    view.onEscape = ^BOOL { return [weakSelf escape]; };
    self.view = view;
}

- (void)attachContent:(UIView *)view
{
    self.content = view;
    self.gate.content = view;
    // placed by align, in the stage's coordinates
    view.translatesAutoresizingMaskIntoConstraints = YES;
    view.autoresizingMask = UIViewAutoresizingNone;
}

// The stage where the window is, seen from the sheet's view, and Qt's view on the sheet's
// rectangle in the window above the keyboard, in whole points. The mapping from the sheet's
// view to the window is taken from three of its points: the system shows a floating sheet
// smaller by a transform of a view the sheet lies in. Nothing is written unless the sheet
// lies elsewhere than at the last call.
- (void)align
{
    UIView *view = self.viewIfLoaded;
    UIWindow *window = view.window;
    UIView *content = self.content;
    // not on the way out: the sheet's place is where it goes to then, and what it holds
    // goes with it as it is
    if (!window || !content || self.beingDismissed)
        return;
    const CGPoint origin = [view convertPoint:CGPointZero toView:nil];
    const CGPoint alongX = [view convertPoint:CGPointMake(1, 0) toView:nil];
    const CGPoint alongY = [view convertPoint:CGPointMake(0, 1) toView:nil];
    const CGAffineTransform toWindow =
            CGAffineTransformMake(alongX.x - origin.x, alongX.y - origin.y, alongY.x - origin.x,
                                  alongY.y - origin.y, origin.x, origin.y);
    const CGRect sheet = CGRectApplyAffineTransform(view.bounds, toWindow);
    const CGFloat keyboard = keyboardTopIn(window);
    const CGRect bounds = window.bounds;
    if (!CGRectIsNull(_alignedSheet) && nearlyEqual(sheet, _alignedSheet)
        && nearlyEqual(bounds, _alignedWindow) && keyboard == _alignedKeyboard) {
        return;
    }
    _alignedSheet = sheet;
    _alignedWindow = bounds;
    _alignedKeyboard = keyboard;
    _shownScale = toWindow.a;

    const CGAffineTransform toView = CGAffineTransformInvert(toWindow);
    UIView *stage = self.stage;
    const CGRect frame =
            NativeExtras::SheetMotion::contentFrame(QRectF::fromCGRect(sheet), keyboard)
                    .toCGRect();
    // Never animated, also where the system lays the sheet out inside an animation of its
    // own (sheetmotion_p.h): Qt's view's corner stands at the sheet's before and after, so
    // it goes with the sheet as it is, and Qt's picture is not shown stretched to sizes on
    // the way that it was not drawn for. The price is at the lower edge while the system
    // animates the sheet's height: the view has the height of the end at once.
    [UIView performWithoutAnimation:^{
        stage.transform = CGAffineTransformIdentity;
        stage.bounds = bounds;
        stage.center = CGPointApplyAffineTransform(
                CGPointMake(CGRectGetMidX(bounds), CGRectGetMidY(bounds)), toView);
        stage.transform = CGAffineTransformMake(toView.a, toView.b, toView.c, toView.d, 0, 0);
        content.frame = frame;
    }];
    _shownSize = content.frame.size;
    if (self.onAligned)
        self.onAligned();
}

// UIKit tells a view when its own size changes, and nothing when a view it lies in moves it.
// What is known to move the sheet aligns: its layout, the keyboard, a change of the detent
// (the backend), a finger that leaves the sheet. Whatever else moves it is found by the
// watch.

- (void)viewIsAppearing:(BOOL)animated
{
    [super viewIsAppearing:animated];
    [self align];
}

- (void)viewDidLayoutSubviews
{
    [super viewDidLayoutSubviews];
    [self align];
}

- (void)viewDidAppear:(BOOL)animated
{
    [super viewDidAppear:animated];
    [self align];
    [self followPans];
    // Not a second one: a swipe that is taken back makes the view appear again without
    // having disappeared
    [_watch invalidate];
    __weak NativeExtrasSheetController *weakSelf = self;
    _watch = [NSTimer scheduledTimerWithTimeInterval:watchInterval
                                             repeats:YES
                                               block:^(NSTimer *) { [weakSelf watch]; }];
    _watch.tolerance = watchInterval / 2;
}

// when the system has laid the sheet out for the keyboard: before that the keyboard has its
// new place and the sheet its old one
- (void)keyboardMoved:(NSNotification *)notification
{
    (void)notification;
    __weak NativeExtrasSheetController *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{ [weakSelf align]; });
}

// The pans of the views the sheet lies in, the sheet's own among them, tell when a finger
// that dragged the sheet has left: also one on the grabber or on the dim, which the gate
// does not see.
- (void)followPans
{
    for (UIView *above = self.view.superview; above; above = above.superview) {
        for (UIGestureRecognizer *recognizer in above.gestureRecognizers) {
            if ([recognizer isKindOfClass:UIPanGestureRecognizer.class]
                && ![_pans containsObject:(UIPanGestureRecognizer *)recognizer]) {
                [recognizer addTarget:self action:@selector(panned:)];
                [_pans addObject:(UIPanGestureRecognizer *)recognizer];
            }
        }
    }
}

- (void)panned:(UIPanGestureRecognizer *)recognizer
{
    if (recognizer.state == UIGestureRecognizerStateEnded
        || recognizer.state == UIGestureRecognizerStateCancelled) {
        [self alignWhenSettled];
    }
}

// The sheet has its place of rest again when the finger has left (the system then only
// animates to it): now, and once more when the system's spring is through.
- (void)alignWhenSettled
{
    __weak NativeExtrasSheetController *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{ [weakSelf align]; });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(settleDelay * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{ [weakSelf align]; });
}

// The fallback: one comparison a look. Aligns when the sheet lies where it lay at the look
// before (so not while it moves) and that is not where the stage was aligned for.
- (void)watch
{
    UIView *view = self.viewIfLoaded;
    if (!view.window)
        return;
    const CGRect sheet = [view convertRect:view.bounds toView:nil];
    if (!CGRectIsNull(_watched) && nearlyEqual(sheet, _watched)
        && !nearlyEqual(sheet, _alignedSheet)) {
        [self align];
    }
    _watched = sheet;
}

- (void)viewDidDisappear:(BOOL)animated
{
    [super viewDidDisappear:animated];
    // UIKit puts back who had the keyboard before the container came: a responder Qt
    // has replaced since (keysaftercontainer_p.h)
    NativeExtras::settleKeysAfterContainer();
    [_watch invalidate];
    _watch = nil;
    for (UIPanGestureRecognizer *pan in _pans)
        [pan removeTarget:self action:@selector(panned:)];
    [_pans removeAllObjects];
    // Gone, or only covered by something presented over it? UIKit does not promise either
    // sign for a controller that is taken along with the one below it: asked now, and again
    // when the call has returned and UIKit has finished its books. (A container of the
    // module below this one says so itself, presenterGoes.)
    if (self.beingDismissed || !self.presentingViewController) {
        [self wentFromTheScreen];
        return;
    }
    __weak NativeExtrasSheetController *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        NativeExtrasSheetController *strongSelf = weakSelf;
        if (strongSelf && !strongSelf.presentingViewController && !strongSelf.viewIfLoaded.window)
            [strongSelf wentFromTheScreen];
    });
}

- (void)wentFromTheScreen
{
    if (_personDismissing)
        [self personDismissed];
    else if (self.onDismissed)
        self.onDismissed();
}

// NativeExtrasPresented
- (void)presenterGoes
{
    _personDismissing = NO;
    if (self.onDismissed)
        self.onDismissed();
}

// VoiceOver's escape: as a press beside the sheet, where a person may send it away
- (BOOL)escape
{
    UIViewController *presenter = self.presentingViewController;
    if (self.modalInPresentation || !presenter || self.beingDismissed || !self.onPersonDismissed)
        return NO;
    _personDismissing = YES;
    _swipe = NO;
    NativeExtras::tellPresentedOf(self);
    __weak NativeExtrasSheetController *weakSelf = self;
    [presenter dismissViewControllerAnimated:YES completion:^{ [weakSelf wentFromTheScreen]; }];
    return YES;
}

- (void)personDismissed
{
    _personDismissing = NO;
    void (^told)(BOOL) = self.onPersonDismissed;
    self.onPersonDismissed = nil;
    self.onDismissed = nil;
    if (told)
        told(_swipe);
}

// UISheetPresentationControllerDelegate. A person sends the sheet away: with a swipe the
// transition is one that follows the finger, and may be taken back.

- (void)presentationControllerWillDismiss:(UIPresentationController *)presentationController
{
    (void)presentationController;
    id<UIViewControllerTransitionCoordinator> coordinator = self.transitionCoordinator;
    _personDismissing = YES;
    _swipe = coordinator ? coordinator.isInteractive : NO;
    __weak NativeExtrasSheetController *weakSelf = self;
    [coordinator notifyWhenInteractionChangesUsingBlock:^(
                         id<UIViewControllerTransitionCoordinatorContext> context) {
        NativeExtrasSheetController *strongSelf = weakSelf;
        if (strongSelf && context.isCancelled) {
            strongSelf->_personDismissing = NO;
            [strongSelf alignWhenSettled];
        }
    }];
}

// after viewDidDisappear on iOS 27.2; whichever comes first tells
- (void)presentationControllerDidDismiss:(UIPresentationController *)presentationController
{
    (void)presentationController;
    [self personDismissed];
}

// a sheet that is held open springs back from a drag
- (void)presentationControllerDidAttemptToDismiss:(UIPresentationController *)presentationController
{
    (void)presentationController;
    [self alignWhenSettled];
}

// UIGestureRecognizerDelegate: the pans of the views the sheet lies in wait for the gate

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)gestureRecognizer
        shouldBeRequiredToFailByGestureRecognizer:(UIGestureRecognizer *)other
{
    return gestureRecognizer == self.gate && [other isKindOfClass:UIPanGestureRecognizer.class]
            && other.view && other.view != self.view && [self.view isDescendantOfView:other.view];
}

@end

namespace NativeExtras {

namespace {

// One sheet on the screen. The backend owns it; the controller's blocks, the dismissal's end
// and the connections reach it through weak pointers and find nothing once it is torn down.
struct Shown
{
    SheetBackend::Listener listener;
    std::unique_ptr<HostedContent> content;
    NativeExtrasSheetController *controller = nil;
    bool hiding = false;

    // Off the screen at once, by whatever way: what the module presented over the sheet
    // goes first, the keyboard focus goes back, the item goes back (HostedContent), then the
    // listener hears of it: that a person sent the sheet away (`way`), or else that it has
    // gone.
    void tearDown(const SheetBackend::Way *way = nullptr)
    {
        NativeExtrasSheetController *shown = std::exchange(controller, nil);
        if (!shown)
            return;
        // every way out ends here, also where the controller was taken along with what
        // presented it and never said that it disappeared (keysaftercontainer_p.h)
        settleKeysAfterContainer();
        shown.leaving = YES;
        shown.onAligned = nil;
        shown.onPersonDismissed = nil;
        shown.onDismissed = nil;
        shown.gate.scrollAt = nil;
        tellPresentedOf(shown);
        if (!std::exchange(hiding, true) && content)
            content->returnFocus();
        // also while a transition of UIKit's runs on it: a swipe under way, its way in
        dismissForSure(shown);
        content.reset();
        const SheetBackend::Listener told = std::exchange(listener, {});
        if (way && told.dismissed)
            told.dismissed(*way);
        else if (told.closed)
            told.closed();
    }
};

// how long after a presentation or a dismissal was asked of UIKit it is looked at whether it
// came about: UIKit says nothing when it refuses one
const NSTimeInterval transitionLook = 1.0;

void lookLater(void (^look)(void))
{
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(transitionLook * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), look);
}

class IosSheetBackend : public SheetBackend
{
public:
    ~IosSheetBackend() override { hide(true); }

    bool show(const Request &request, Listener listener) override
    {
        QQuickItem *anchor = request.anchor;
        QQuickWindow *window = anchor ? anchor->window() : nullptr;
        UIView *anchorView = window && window->handle()
                ? (__bridge UIView *)reinterpret_cast<void *>(window->winId())
                : nil;
        UIViewController *presenter = anchorView ? presenterOf(anchorView) : nil;
        if (!presenter || !request.content) {
            qWarning("Sheet: the window is not shown, not shown");
            return false;
        }
        UIWindow *under = anchorView.window;
        NativeExtrasSheetController *controller =
                [[NativeExtrasSheetController alloc] initWithFrame:under.bounds];
        controller.modalPresentationStyle = UIModalPresentationPageSheet;
        controller.modalInPresentation = !request.dismissible;
        // Unknown is the system's appearance
        controller.overrideUserInterfaceStyle =
                request.colorScheme == Qt::ColorScheme::Dark ? UIUserInterfaceStyleDark
                : request.colorScheme == Qt::ColorScheme::Light ? UIUserInterfaceStyleLight
                : UIUserInterfaceStyleUnspecified;
        [controller loadViewIfNeeded];

        // The item is laid out for the sheet's own width, the window's, also where the
        // system shows the sheet smaller
        auto content = std::make_unique<HostedContent>(request.content, window);
        content->moveIntoWindow(CGRectGetWidth(under.bounds));
        // The stage is the host while its frame begins at (0, 0), before the sheet is
        // presented (hostedcontent_ios.mm)
        if (!content->showIn(WId((__bridge void *)controller.stage))) {
            qWarning("Sheet: no window for the sheet's view, not shown");
            return false;
        }
        [controller attachContent:(__bridge UIView *)reinterpret_cast<void *>(
                                          content->window()->winId())];

        const auto shown = std::make_shared<Shown>();
        m_shown = shown;
        shown->listener = std::move(listener);
        shown->controller = controller;
        shown->content = std::move(content);
        HostedContent *hosted = shown->content.get();
        const std::weak_ptr<Shown> weak = shown;

        // One detent: as high as the item asks to be, at most what the system gives a sheet.
        // The item fills the sheet down to the screen's edge, and a detent's value is
        // counted above the lower safe area (UISheetPresentationController.h).
        UISheetPresentationController *sheet = controller.sheetPresentationController;
        __weak UIWindow *weakWindow = under;
        sheet.detents = @[ [UISheetPresentationControllerDetent
                customDetentWithIdentifier:nil
                                  resolver:^CGFloat(
                                          id<UISheetPresentationControllerDetentResolutionContext>
                                                  context) {
                                      const std::shared_ptr<Shown> shown = weak.lock();
                                      if (!shown || !shown->content)
                                          return 1;
                                      const CGFloat asked =
                                              std::ceil(shown->content->implicitHeight())
                                              - weakWindow.safeAreaInsets.bottom;
                                      return std::max<CGFloat>(
                                              1, std::min(asked, context.maximumDetentValue));
                                  }] ];
        sheet.prefersGrabberVisible = YES;
        sheet.delegate = controller;

        QObject::connect(hosted, &HostedContent::implicitHeightChanged, hosted, [weak] {
            const std::shared_ptr<Shown> shown = weak.lock();
            if (!shown || !shown->controller || !shown->content)
                return;
            NativeExtrasSheetController *controller = shown->controller;
            UISheetPresentationController *sheet = controller.sheetPresentationController;
            [sheet animateChanges:^{ [sheet invalidateDetents]; }];
            // laid out when that has returned: the sheet's new place is known
            [controller align];
        });
        // The sheet cannot stay without its item or its window. Not from within their
        // destructors: it goes when they have returned to the event loop.
        const auto withdraw = [weak] {
            if (const std::shared_ptr<Shown> shown = weak.lock())
                shown->tearDown();
        };
        QObject::connect(hosted, &HostedContent::itemDestroyed, hosted, withdraw,
                         Qt::QueuedConnection);
        QObject::connect(window, &QObject::destroyed, hosted, withdraw, Qt::QueuedConnection);

        controller.onAligned = ^{
            const std::shared_ptr<Shown> shown = weak.lock();
            if (shown && shown->content && shown->controller) {
                // the size Qt's view has got with it: Qt's window hears of it only later
                shown->content->setShown(QSizeF::fromCGSize(shown->controller.shownSize),
                                         shown->controller.shownScale);
                shown->content->hostLaidOut();
            }
        };
        controller.gate.scrollAt = ^int(CGPoint point) {
            const std::shared_ptr<Shown> shown = weak.lock();
            return shown && shown->content
                    ? shown->content->scrollAt(QPointF::fromCGPoint(point))
                    : 0;
        };
        controller.onPersonDismissed = ^(BOOL swipe) {
            const Way way = swipe ? Way::Swipe : Way::OutsidePress;
            if (const std::shared_ptr<Shown> shown = weak.lock())
                shown->tearDown(&way);
        };
        // by another hand than a person's: something dismissed what presented the sheet, or
        // this backend asked UIKit for it
        controller.onDismissed = ^{
            if (const std::shared_ptr<Shown> shown = weak.lock())
                shown->tearDown();
        };

        // Not while a transition runs on what presents it, nor before what the app has closed
        // there has gone (a sheet that is still on its way out): UIKit may refuse it, and
        // says nothing.
        __weak UIView *weakAnchor = anchorView;
        whenClearToPresent(presenter, ^{
            const std::shared_ptr<Shown> shown = weak.lock();
            UIView *anchorView = weakAnchor;
            // closed or taken away meanwhile
            if (!shown || shown->controller != controller || shown->hiding)
                return;
            UIViewController *presenter = anchorView ? presenterOf(anchorView) : nil;
            if (!presenter) {
                shown->tearDown();
                return;
            }
            [presenter presentViewController:controller
                                    animated:YES
                                  completion:^{
                                      // Qt gives a child window in a foreign view no focus
                                      // by itself
                                      const std::shared_ptr<Shown> shown = weak.lock();
                                      if (shown && shown->content && !shown->hiding)
                                          shown->content->takeFocus();
                                  }];
            lookLater(^{
                const std::shared_ptr<Shown> shown = weak.lock();
                // refused: nothing shows, and the sheet says that it could not stay
                if (shown && shown->controller == controller && !controller.presentingViewController
                    && !controller.viewIfLoaded.window) {
                    shown->tearDown();
                }
            });
        });
        return true;
    }

    void hide(bool now) override
    {
        const std::shared_ptr<Shown> shown = m_shown;
        if (!shown || !shown->controller)
            return;
        if (now) {
            shown->tearDown();
            return;
        }
        // once: a second call starts no second dismissal
        if (std::exchange(shown->hiding, true))
            return;
        NativeExtrasSheetController *controller = shown->controller;
        // from here on nothing is presented over it (presenterOf)
        controller.leaving = YES;
        tellPresentedOf(controller);
        if (shown->content)
            shown->content->returnFocus();
        const std::weak_ptr<Shown> weak = shown;
        // Nobody sends this sheet away any more: however it goes from the screen from here
        // on (by this call, or by a swipe that was under way), it has closed. The sheet's
        // own word of having gone stays: UIKit drops a dismissal that comes during a swipe.
        controller.onPersonDismissed = ^(BOOL) {
            if (const std::shared_ptr<Shown> shown = weak.lock())
                shown->tearDown();
        };
        // not while a finger holds it or while it still comes up: when that is through
        whenNoTransitionRuns(controller, ^{
            const std::shared_ptr<Shown> shown = weak.lock();
            if (!shown || shown->controller != controller)
                return; // gone by the swipe
            UIViewController *presenter = controller.presentingViewController;
            if (!presenter) {
                // never came up (its presentation was still waiting), or gone already
                shown->tearDown();
                return;
            }
            [presenter dismissViewControllerAnimated:YES
                                          completion:^{
                                              if (const std::shared_ptr<Shown> shown = weak.lock())
                                                  shown->tearDown();
                                          }];
            lookLater(^{
                const std::shared_ptr<Shown> shown = weak.lock();
                // dropped after all: off the screen without the animation
                if (shown && shown->controller == controller)
                    shown->tearDown();
            });
        });
    }

    void setDismissible(bool dismissible) override
    {
        if (m_shown && m_shown->controller)
            m_shown->controller.modalInPresentation = !dismissible;
    }

private:
    std::shared_ptr<Shown> m_shown;
};

} // namespace

bool platformSheetAvailable()
{
    if (@available(iOS 26.0, *))
        return true;
    return false;
}

void preparePlatformSheet()
{
    if (platformSheetAvailable())
        followKeyboard();
}

std::unique_ptr<SheetBackend> createPlatformSheetBackend()
{
    if (!platformSheetAvailable())
        return nullptr;
    return std::make_unique<IosSheetBackend>();
}

} // namespace NativeExtras
