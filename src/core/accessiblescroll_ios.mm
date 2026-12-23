// SPDX-License-Identifier: BSD-3-Clause
// iOS: VoiceOver's scroll gesture reaches the Flickable around the element it is asked on
// (accessiblescroll.h). Compiled with ARC (see CMakeLists.txt).
//
// VoiceOver asks the element under its cursor with accessibilityScroll: and, where that
// answers NO, the views above it (UIAccessibility.h). Qt's elements are instances of one
// class of Qt's iOS plugin, QMacAccessibilityElement, whose method runs the element's own
// scroll action and answers YES (Qt 6.11, quiaccessibilityelement.mm). An item of Qt Quick
// has a scroll action only where an app wrote a handler for it (Accessible.onScrollDownAction;
// QAccessibleQuickItem::actionNames() lists those), and a Flickable has none of its own:
// asking the accessible interfaces above the element would find one only in an app that
// wrote handlers on its lists. So the items around the element are asked: the nearest one
// with a handler of the app runs it, the nearest Flickable that can move is moved.
//
// The method is replaced on that class. What this leans on is part of Qt's plugin and of
// no public header: the class's name, its property `axid` (the id of the element's
// QAccessibleInterface, which QAccessible::accessibleInterface() takes), and for the
// elements to be made anew the view's clearAccessibleCache. accessibleplugin_p.h looks at
// each before anything is replaced or called. Where one is missing or shaped otherwise,
// nothing is replaced, a warning says so once, and VoiceOver works as Qt alone provides.
// Qt's own method is kept and called while nobody has turned this on.
#include "accessiblescroll.h"
#include "accessiblescroll_p.h"

#include "accessibleplugin_p.h"
#include "accessiblerows_p.h"

#include <QAccessible>
#include <QLibraryInfo>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVersionNumber>

#include <cmath>
#include <utility>

#import <UIKit/UIKit.h>
#import <objc/message.h>
#import <objc/runtime.h>

namespace NativeExtras {

namespace {

using AccessibleScroll::Gesture;

// The first Qt whose plugin asks what scrolls around an element by itself. None is known:
// Qt 6.11 does not. Once one does, its version goes here, and from it on nothing is
// replaced: this version would run before Qt's and page by another rule.
const QVersionNumber firstQtThatScrollsItself;

// after the scroll, before VoiceOver is told: the view has made its rows by then (a frame),
// and a hosted window's elements may be made anew
const NSTimeInterval tellDelay = 0.15;
// how often the content is looked at again while it still moves (an app's Behavior on
// contentY animates the page) before VoiceOver is told where it is anyway
const int tellTries = 12;

bool g_enabled = false;
bool g_shellActive = false;
IMP g_qtScroll = nullptr;
// what VoiceOver was told last: the same text again means an end to it
QString g_lastTold;

BOOL qtScroll(id self, SEL cmd, UIAccessibilityScrollDirection direction)
{
    return ((BOOL (*)(id, SEL, UIAccessibilityScrollDirection))g_qtScroll)(self, cmd, direction);
}

// the item of the element, or of the nearest interface above it that is an item's
QQuickItem *itemOf(id element)
{
    if (!hasAccessibleId((__bridge void *)element))
        return nullptr;
    const QAccessible::Id axid =
            ((QAccessible::Id (*)(id, SEL))objc_msgSend)(element, NSSelectorFromString(@"axid"));
    QAccessibleInterface *iface = QAccessible::accessibleInterface(axid);
    for (; iface && iface->isValid(); iface = iface->parent()) {
        if (auto *item = qobject_cast<QQuickItem *>(iface->object()))
            return item;
    }
    return nullptr;
}

UIView *viewOf(QQuickItem *item)
{
    QQuickWindow *window = item->window();
    return window && window->handle() ? (__bridge UIView *)reinterpret_cast<void *>(window->winId())
                                      : nil;
}

qreal contentY(const QQuickItem *flickable)
{
    return flickable->property("contentY").toReal();
}

// The element for VoiceOver's cursor after a page: the topmost one that lies whole in the
// band and is a row's own or inside a row. Where the page shows no such element (content
// without rows, a paragraph), the topmost one of any item in the Flickable: only then,
// since a header that lies over the list or a scroll bar with a name would win over the
// first row otherwise. Nil where the page shows none whole.
id firstElementIn(QQuickItem *flickable, UIView *view)
{
    const QRectF band = AccessibleScroll::visibleBand(flickable).adjusted(-0.5, -0.5, 0.5, 0.5);
    const QList<QQuickItem *> rows = AccessibleScroll::rowsShown(flickable);
    const auto inRow = [&rows](const QQuickItem *item) {
        for (const QQuickItem *row : rows) {
            if (row == item || row->isAncestorOf(item))
                return true;
        }
        return false;
    };
    struct Best
    {
        id element = nil;
        QPointF place;
        void take(id candidate, const QPointF &at)
        {
            if (!element || at.y() < place.y() || (at.y() == place.y() && at.x() < place.x())) {
                element = candidate;
                place = at;
            }
        }
    };
    Best ofRows, ofAll;
    for (id element in view.accessibilityElements) {
        QQuickItem *item = itemOf(element);
        if (!item || !flickable->isAncestorOf(item))
            continue;
        const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        if (!band.contains(r))
            continue;
        (inRow(item) ? ofRows : ofAll).take(element, r.topLeft());
    }
    return ofRows.element ?: ofAll.element;
}

void tellLater(QPointer<QQuickItem> moved, qreal from, qreal seen, int tries);

// The Flickable went in the meantime, with its page or its window. There is no place to
// tell: VoiceOver is told to read the screen's layout again instead of being left with a
// YES and nothing after it.
void tellItIsGone()
{
    UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, nil);
}

// VoiceOver has its YES; UIAccessibility.h asks for the page to be told once the scrolling
// has completed. `from` is where the content was before the page, `seen` where it was at
// the last look. What is written here on the way (the position, the rows' flags) runs the
// app's handlers, and one of them may take the Flickable away: `moved` is looked at again
// after each.
void tell(const QPointer<QQuickItem> &moved, qreal from, qreal seen, int tries)
{
    UIView *view = moved ? viewOf(moved) : nil;
    if (!view)
        return tellItIsGone();
    // still on its way, or beyond an end the view has found by now: looked at again
    const qreal y = contentY(moved);
    if (tries > 0) {
        bool again = std::abs(y - seen) >= 0.5;
        if (!again) {
            again = AccessibleScroll::backIntoRange(moved);
            if (!moved)
                return tellItIsGone();
        }
        if (again) {
            tellLater(moved, from, contentY(moved), tries - 1);
            return;
        }
    }
    // The rows of the new page are told and the others not, whether or not the app has
    // asked for that (accessiblerows.h): the cursor is to go to one of them.
    if (AccessibleRows::isItemView(moved)) {
        AccessibleRows::putRight(moved);
        if (!moved)
            return tellItIsGone();
    }
    // Qt's view forgets the elements it has built. Qt does that itself for a top-level
    // window when items come and go, not for a child window.
    clearAccessibleCache((__bridge void *)view);
    UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification,
                                    firstElementIn(moved, view));
    // Where the content is back where it was (something wrote it back), the place is told
    // as it is: the same text again is VoiceOver's sign for an end. After a move the text
    // differs from the last one.
    g_lastTold = std::abs(y - from) < 0.5 ? AccessibleScroll::positionTexts(moved).first()
                                          : AccessibleScroll::positionToTell(moved, g_lastTold);
    UIAccessibilityPostNotification(UIAccessibilityPageScrolledNotification,
                                    g_lastTold.toNSString());
}

// `moved` by value: the block keeps its own pointer, a reference would be to the caller's
void tellLater(QPointer<QQuickItem> moved, qreal from, qreal seen, int tries)
{
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(tellDelay * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{ tell(moved, from, seen, tries); });
}

// Down is "the user is scrolling down" (Apple's reference for UIAccessibilityScrollDirection;
// UIAccessibility.h says nothing per value): what lies below comes into view, the swipe
// upward with three fingers. Qt's plugin maps Down to the scroll-down action, and Flutter's
// engine maps it the same way and says why (the direction names the way the scroll bar
// goes). Up brings back what lies above; Next and Previous are the same without a
// direction. Not confirmed against a UIScrollView on a device: without an assistive
// technology running it answers NO to every direction (decision 0049).
BOOL scroll(id self, SEL cmd, UIAccessibilityScrollDirection direction)
{
    if (!g_enabled && !g_shellActive)
        return qtScroll(self, cmd, direction);
    Gesture gesture;
    switch (direction) {
    case UIAccessibilityScrollDirectionDown:
        gesture = Gesture::Down;
        break;
    case UIAccessibilityScrollDirectionUp:
        gesture = Gesture::Up;
        break;
    case UIAccessibilityScrollDirectionNext:
        gesture = Gesture::Next;
        break;
    case UIAccessibilityScrollDirectionPrevious:
        gesture = Gesture::Previous;
        break;
    case UIAccessibilityScrollDirectionLeft:
        gesture = Gesture::Left;
        break;
    case UIAccessibilityScrollDirectionRight:
        gesture = Gesture::Right;
        break;
    default:
        return NO;
    }
    const AccessibleScroll::Target target = AccessibleScroll::targetFor(itemOf(self), gesture);
    // NO: VoiceOver asks the views above and then makes its sound for an end
    if (!target.item)
        return NO;
    // The app's own handler, on the element or around it: run as Qt's method runs the
    // element's, with Qt's answer. What VoiceOver is told after it is the app's to say.
    if (target.handler)
        return AccessibleScroll::runHandler(target.item, gesture) ? YES : NO;
    // before the move: a handler of the app on contentY may take the Flickable away
    const QPointer<QQuickItem> moved(target.item);
    const qreal from = contentY(target.item);
    const AccessibleScroll::Way way = gesture == Gesture::Down || gesture == Gesture::Next
            ? AccessibleScroll::Way::Forward
            : AccessibleScroll::Way::Back;
    if (!AccessibleScroll::scrollByPage(target.item, way))
        return NO;
    tellLater(moved, from, moved ? contentY(moved) : from, tellTries);
    return YES;
}

// once: Qt's method is replaced and stays replaced; scroll() hands back to it while off
void install()
{
    static bool tried = false;
    if (std::exchange(tried, true))
        return;
    if (!firstQtThatScrollsItself.isNull() && QLibraryInfo::version() >= firstQtThatScrollsItself) {
        return;
    }
    Class element = NSClassFromString(@"QMacAccessibilityElement");
    auto method = static_cast<Method>(scrollMethodToReplace((__bridge void *)element));
    if (!method) {
        qWarning("NativeExtras: Qt's accessibility element is not as in Qt 6.11, VoiceOver's "
                 "scroll gesture is left to Qt");
        return;
    }
    g_qtScroll = method_setImplementation(method, IMP(scroll));
}

} // namespace

void setAccessibleScrollEnabled(bool enabled)
{
    if (enabled)
        install();
    g_enabled = enabled && g_qtScroll;
}

bool isAccessibleScrollEnabled()
{
    return g_enabled;
}

void AccessibleScroll::setActiveForShell(bool active)
{
    if (active)
        install();
    g_shellActive = active && g_qtScroll;
}

} // namespace NativeExtras
