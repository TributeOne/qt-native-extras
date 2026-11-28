// SPDX-License-Identifier: BSD-3-Clause
// VoiceOver on the Qt side while the native bars are shown. Compiled with ARC.
//
// Qt's iOS plugin gives each Qt window's view (QUIView) one flat list of elements
// (QMacAccessibilityElement, one per accessible QML item, in the item tree's order; Qt 6.11,
// quiview_accessibility.mm and quiaccessibilityelement.mm). Three gaps, filled at run time
// on Qt's classes once native bars are installed:
// - order: a ListView adds a delegate it creates for a row above the others at the end of
//   its children, so after scrolling back the rows read out of order. Whenever Qt builds the
//   list anew, the elements of each Flickable (ListView) are sorted by their frames, top to
//   bottom, then left to right, in the place of the first of them; everything else keeps
//   Qt's order.
// - three-finger swipes: Qt's accessibilityScroll: hands them to the item's scroll actions
//   and returns YES even without a handler, so nothing moves and VoiceOver says nothing.
//   Instead the Flickable (ListView) around the element moves by about a visible page, so
//   the row cut off at the bottom becomes the first one shown (back: the row cut off at the
//   top becomes the last), VoiceOver's cursor goes to the first row fully shown and the rows
//   are announced ("Rows 9 to 16 of 400"). Swipe up or next: further down the list.
// - the cursor on a row behind a bar or below the visible area (swiping on from the last
//   row shown reaches rows the list keeps ready below it): Qt does not scroll there, so
//   accessibilityElementDidBecomeFocused moves the list until the row is fully shown.
//
// These reach into private classes of Qt's iOS plugin by name. If a Qt version renames
// them, the fixes are left out with a warning and VoiceOver works as Qt alone provides.
#include "shellaccessibility_p.h"

#include "appshell.h"

#include <QAccessible>
#include <QCoreApplication>
#include <QHash>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

#include <algorithm>
#include <cmath>

#import <UIKit/UIKit.h>
#import <objc/message.h>
#import <objc/runtime.h>
#import "NativeExtrasShell-Swift.h"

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

void post(NSString *kind, id argument)
{
    if (@available(iOS 26, *))
        [NEShellAccessibility post:kind argument:argument];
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

// where the list's content can be seen, in window coordinates: the list, inside a shell
// with native bars also only between the bars
QRectF visibleBand(QQuickItem *list)
{
    QRectF band = list->mapRectToScene(QRectF(0, 0, list->width(), list->height()));
    if (g_shell && g_shell->isAncestorOf(list)) {
        const QRectF shell = g_shell->mapRectToScene(g_shell->boundingRect());
        band = band.intersected(shell.adjusted(0, g_shell->topInset(), 0, -g_shell->bottomInset()));
    }
    return band;
}

// contentY within the list's range; false if it does not move
bool scrollListTo(QQuickItem *list, qreal y)
{
    const qreal origin = list->property("originY").toReal();
    const qreal min = origin - list->property("topMargin").toReal();
    const qreal end = origin + list->property("contentHeight").toReal() - list->height()
            + list->property("bottomMargin").toReal();
    const qreal max = std::max(min, end);
    const qreal target = std::clamp(y, min, max);
    if (std::abs(target - list->property("contentY").toReal()) < 0.5)
        return false;
    list->setProperty("contentY", target);
    return true;
}

// the list's delegates fully in the band, top to bottom
QList<QQuickItem *> rowsShown(QQuickItem *list)
{
    QList<QQuickItem *> rows;
    auto *content = list->property("contentItem").value<QQuickItem *>();
    if (!content)
        return rows;
    const QRectF band = visibleBand(list).adjusted(-0.5, -0.5, 0.5, 0.5);
    for (QQuickItem *row : content->childItems()) {
        if (row->isVisible() && row->property("index").isValid()
            && band.contains(row->mapRectToScene(QRectF(0, 0, row->width(), row->height()))))
            rows << row;
    }
    std::sort(rows.begin(), rows.end(), [](QQuickItem *a, QQuickItem *b) {
        return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
    });
    return rows;
}

// the element VoiceOver has for `row` (the row's item or one inside it), from the list Qt
// gives VoiceOver
id elementFor(QQuickItem *row)
{
    if (!row->window())
        return nil;
    for (id element in viewOf(row->window()).accessibilityElements) {
        QQuickItem *item = itemOf(element);
        if (item && (item == row || row->isAncestorOf(item)))
            return element;
    }
    return nil;
}

BOOL qtAccessibilityScroll(id self, SEL, UIAccessibilityScrollDirection direction)
{
    QQuickItem *list = flickableOf(itemOf(self));
    const bool forward = direction == UIAccessibilityScrollDirectionUp
            || direction == UIAccessibilityScrollDirectionNext;
    const bool back = direction == UIAccessibilityScrollDirectionDown
            || direction == UIAccessibilityScrollDirectionPrevious;
    if (!list || !(forward || back))
        return NO; // nothing to scroll here: VoiceOver asks further up, then says so
    const QRectF band = visibleBand(list);
    qreal dy = forward ? band.height() : -band.height();
    // the row cut off at the band's edge (or the next one beyond it) starts the new page
    if (auto *content = list->property("contentItem").value<QQuickItem *>()) {
        for (QQuickItem *row : content->childItems()) {
            if (!row->isVisible() || !row->property("index").isValid())
                continue;
            const QRectF r = row->mapRectToScene(QRectF(0, 0, row->width(), row->height()));
            if (forward && r.bottom() > band.bottom() + 0.5 && r.top() - band.top() > 0)
                dy = std::min(dy, r.top() - band.top());
            else if (!forward && r.top() < band.top() - 0.5 && r.bottom() - band.bottom() < 0)
                dy = std::max(dy, r.bottom() - band.bottom());
        }
    }
    if (!scrollListTo(list, list->property("contentY").toReal() + dy))
        return NO;
    QPointer<QQuickItem> guard(list);
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!guard)
            return;
        const QList<QQuickItem *> rows = rowsShown(guard);
        if (rows.isEmpty())
            return;
        const QString text =
                QCoreApplication::translate("NativeExtras::AppShell", "Rows %1 to %2 of %3")
                        .arg(rows.first()->property("index").toInt() + 1)
                        .arg(rows.last()->property("index").toInt() + 1)
                        .arg(guard->property("count").toInt());
        post(@"layoutChanged", elementFor(rows.first()));
        post(@"pageScrolled", text.toNSString());
    });
    return YES;
}

void qtAccessibilityFocused(id self, SEL)
{
    QQuickItem *item = itemOf(self);
    QQuickItem *list = flickableOf(item);
    if (!list)
        return;
    const QRectF band = visibleBand(list);
    const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    qreal dy = 0;
    if (r.top() < band.top() - 0.5 || r.height() > band.height())
        dy = r.top() - band.top();
    else if (r.bottom() > band.bottom() + 0.5)
        dy = r.bottom() - band.bottom();
    if (dy != 0)
        scrollListTo(list, list->property("contentY").toReal() + dy);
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
    const SEL scroll = @selector(accessibilityScroll:);
    if (Method m = class_getInstanceMethod(element, scroll))
        method_setImplementation(m, IMP(qtAccessibilityScroll));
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
    if (shell)
        installHooks();
}

} // namespace NativeExtras
