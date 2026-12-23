// SPDX-License-Identifier: BSD-3-Clause
// VoiceOver on the Qt side while the native bars are shown. Compiled with ARC.
//
// Qt's iOS plugin gives each Qt window's view (QUIView) one flat list of elements
// (QMacAccessibilityElement, one per accessible QML item, in the item tree's order; Qt 6.11,
// quiview_accessibility.mm and quiaccessibilityelement.mm). Two gaps are filled at run time
// on Qt's classes once native bars are installed, and a third by Core while they are shown:
// - order: a ListView adds a delegate it creates for a row above the others at the end of
//   its children, so after scrolling back the rows read out of order. Whenever Qt builds the
//   list anew, the elements of each Flickable (ListView) are sorted by their frames, top to
//   bottom, then left to right, in the place of the first of them; everything else keeps
//   Qt's order.
// - three-finger swipes: Qt's accessibilityScroll: hands them to the item's scroll actions
//   and returns YES even without a handler, so nothing moves and VoiceOver says nothing.
//   Core moves the Flickable around the element by a page instead (accessiblescroll.h, which
//   an app without native bars turns on by itself); here it is turned on while the bars are
//   shown, with the part of a list between the bars as the page.
// - the cursor on a row behind a bar or below the visible area (swiping on from the last
//   row shown reaches rows the list keeps ready below it): Qt does not scroll there, so
//   accessibilityElementDidBecomeFocused moves the list until the row is fully shown.
//
// These reach into private classes of Qt's iOS plugin by name. If a Qt version renames
// them, the fixes are left out with a warning and VoiceOver works as Qt alone provides.
#include "shellaccessibility_p.h"

#include "accessiblescroll_p.h"
#include "appshell.h"

#include <QAccessible>
#include <QHash>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

#include <cmath>

#import <UIKit/UIKit.h>
#import <objc/message.h>
#import <objc/runtime.h>

namespace NativeExtras {

namespace {

QPointer<AppShell> g_shell; // its insets, for the visible band
IMP g_qtInitAccessibility = nullptr;
IMP g_qtClearAccessibleCache = nullptr;
char g_qtSorted; // associated with a QUIView: its list is sorted (until Qt clears it)

UIView *viewOf(QWindow *window)
{
    return (__bridge UIView *)reinterpret_cast<void *>(window->winId());
}

QQuickItem *itemOf(id element)
{
    SEL axid = NSSelectorFromString(@"axid");
    if (![element respondsToSelector:axid])
        return nullptr;
    const QAccessible::Id uid = ((QAccessible::Id (*)(id, SEL))objc_msgSend)(element, axid);
    QAccessibleInterface *iface = QAccessible::accessibleInterface(uid);
    return iface && iface->isValid() ? qobject_cast<QQuickItem *>(iface->object()) : nullptr;
}

QQuickItem *flickableOf(QQuickItem *item)
{
    for (QQuickItem *p = item ? item->parentItem() : nullptr; p; p = p->parentItem()) {
        if (p->inherits("QQuickFlickable"))
            return p;
    }
    return nullptr;
}

// what shows of a list inside a shell with native bars: only what lies between the bars
QRectF betweenBars(const QQuickItem *list, const QRectF &own)
{
    if (!g_shell || !g_shell->isAncestorOf(list))
        return own;
    const QRectF shell = g_shell->mapRectToScene(g_shell->boundingRect());
    return own.intersected(shell.adjusted(0, g_shell->topInset(), 0, -g_shell->bottomInset()));
}

void qtAccessibilityFocused(id self, SEL)
{
    QQuickItem *item = itemOf(self);
    QQuickItem *list = flickableOf(item);
    if (!list)
        return;
    const QRectF band = AccessibleScroll::visibleBand(list);
    const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    qreal dy = 0;
    if (r.top() < band.top() - 0.5 || r.height() > band.height())
        dy = r.top() - band.top();
    else if (r.bottom() > band.bottom() + 0.5)
        dy = r.bottom() - band.bottom();
    if (dy != 0)
        AccessibleScroll::scrollTo(list, list->property("contentY").toReal() + dy);
}

void qtInitAccessibility(UIView *self, SEL cmd)
{
    ((void (*)(id, SEL))g_qtInitAccessibility)(self, cmd);
    if (objc_getAssociatedObject(self, &g_qtSorted))
        return;
    Ivar ivar = class_getInstanceVariable(NSClassFromString(@"QUIView"), "m_accessibleElements");
    NSMutableArray *elements = ivar ? object_getIvar(self, ivar) : nil;
    if (![elements isKindOfClass:NSMutableArray.class] || !elements.count)
        return;
    // per element: the position of the first element of its Flickable (or its own), its frame
    struct Key {
        NSUInteger group;
        CGRect frame;
    };
    NSMapTable<id, NSValue *> *keys = [NSMapTable strongToStrongObjectsMapTable];
    QHash<QQuickItem *, NSUInteger> firsts;
    NSUInteger i = 0;
    for (id element in elements) {
        NSUInteger group = i;
        if (QQuickItem *list = flickableOf(itemOf(element))) {
            auto first = firsts.constFind(list);
            group = first != firsts.constEnd() ? first.value() : firsts.insert(list, i).value();
        }
        const Key key { group, [element accessibilityFrame] };
        [keys setObject:[NSValue valueWithBytes:&key objCType:@encode(Key)] forKey:element];
        ++i;
    }
    [elements sortWithOptions:NSSortStable usingComparator:^NSComparisonResult(id a, id b) {
        Key ka, kb;
        [[keys objectForKey:a] getValue:&ka size:sizeof(Key)];
        [[keys objectForKey:b] getValue:&kb size:sizeof(Key)];
        if (ka.group != kb.group)
            return ka.group < kb.group ? NSOrderedAscending : NSOrderedDescending;
        if (std::abs(ka.frame.origin.y - kb.frame.origin.y) > 0.5)
            return ka.frame.origin.y < kb.frame.origin.y ? NSOrderedAscending : NSOrderedDescending;
        if (std::abs(ka.frame.origin.x - kb.frame.origin.x) > 0.5)
            return ka.frame.origin.x < kb.frame.origin.x ? NSOrderedAscending : NSOrderedDescending;
        return NSOrderedSame;
    }];
    objc_setAssociatedObject(self, &g_qtSorted, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

void qtClearAccessibleCache(UIView *self, SEL cmd)
{
    ((void (*)(id, SEL))g_qtClearAccessibleCache)(self, cmd);
    objc_setAssociatedObject(self, &g_qtSorted, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

void installHooks()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    Class element = NSClassFromString(@"QMacAccessibilityElement");
    Class view = NSClassFromString(@"QUIView");
    if (!element || !view) {
        qWarning("AppShell: Qt's accessibility classes not found, VoiceOver fixes not installed");
        return;
    }
    class_addMethod(element, @selector(accessibilityElementDidBecomeFocused),
                    IMP(qtAccessibilityFocused), "v@:");
    Method init = class_getInstanceMethod(view, NSSelectorFromString(@"initAccessibility"));
    Method clear = class_getInstanceMethod(view, NSSelectorFromString(@"clearAccessibleCache"));
    if (init && clear) {
        g_qtInitAccessibility = method_setImplementation(init, IMP(qtInitAccessibility));
        g_qtClearAccessibleCache = method_setImplementation(clear, IMP(qtClearAccessibleCache));
    }
}

} // namespace

void setAccessibilityShell(AppShell *shell)
{
    g_shell = shell;
    AccessibleScroll::setBandNarrowing(shell ? betweenBars : nullptr);
    AccessibleScroll::setActiveForShell(shell);
    if (shell)
        installHooks();
}

} // namespace NativeExtras
