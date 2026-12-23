// SPDX-License-Identifier: BSD-3-Clause
// accessiblescroll_p.h says what this is for. A Flickable is told by its class name and
// read through its properties, as in the other modules: Qt Quick has no public C++ type
// for it.
#include "accessiblescroll_p.h"

#include "accessiblerows_p.h"

#include <QAccessible>
#include <QCoreApplication>
#include <QQuickItem>
#include <QVariant>

#include <algorithm>
#include <cmath>
#include <utility>

namespace NativeExtras::AccessibleScroll {

namespace {

// less than this is no move and no content beyond an edge
const qreal slack = 0.5;
// of a page without rows, the part that stays in view for the eye to go on from
const qreal keptOfPage = 0.1;

std::function<QRectF(const QQuickItem *, const QRectF &)> g_narrowing;

qreal number(const QQuickItem *item, const char *name)
{
    return item->property(name).toReal();
}

struct Range
{
    qreal min;
    qreal max;
};

// contentY's range, the margins included (Flickable's minYExtent and maxYExtent)
Range rangeOf(const QQuickItem *flickable)
{
    const qreal origin = number(flickable, "originY");
    const qreal min = origin - number(flickable, "topMargin");
    const qreal end = origin + number(flickable, "contentHeight") - flickable->height()
            + number(flickable, "bottomMargin");
    return { min, std::max(min, end) };
}

bool isFlickable(const QQuickItem *item)
{
    return item->inherits("QQuickFlickable");
}

QRectF inWindow(const QQuickItem *item)
{
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

// The band and a row in the Flickable's own points: that is the measure contentY has. A
// window's content may be shown smaller than it is (a native sheet that floats), and a
// step measured in the window would fall short by as much.
QRectF ownBand(const QQuickItem *flickable)
{
    return flickable->mapRectFromScene(visibleBand(flickable));
}

QRectF inFlickable(const QQuickItem *flickable, const QQuickItem *item)
{
    return item->mapRectToItem(flickable, QRectF(0, 0, item->width(), item->height()));
}

using AccessibleRows::Row;

// A row and its index: in an item view the rows it shows now, by the view's own account
// (not a delegate it keeps for reuse, which lies at its old place); in a plain Flickable
// the items of the content that say an index (a Repeater's)
QList<Row> rowsOf(const QQuickItem *flickable)
{
    QList<Row> rows;
    if (AccessibleRows::isItemView(flickable)) {
        const QList<Row> made = AccessibleRows::rowsOf(flickable);
        for (const Row &row : made) {
            if (row.item->isVisible())
                rows << row;
        }
        return rows;
    }
    const auto *content = flickable->property("contentItem").value<QQuickItem *>();
    const QList<QQuickItem *> children = content ? content->childItems() : QList<QQuickItem *>();
    for (QQuickItem *child : children) {
        const int index = AccessibleRows::rowIndex(child);
        if (index >= 0 && child->isVisible())
            rows.append({ child, index });
    }
    return rows;
}

// the rows fully in the band, from the top
QList<Row> rowsIn(const QQuickItem *flickable)
{
    QList<Row> shown;
    const QRectF band = ownBand(flickable).adjusted(-slack, -slack, slack, slack);
    const QList<Row> rows = rowsOf(flickable);
    for (const Row &row : rows) {
        if (band.contains(inFlickable(flickable, row.item)))
            shown << row;
    }
    std::sort(shown.begin(), shown.end(), [flickable](const Row &a, const Row &b) {
        const QRectF ra = inFlickable(flickable, a.item), rb = inFlickable(flickable, b.item);
        return ra.top() != rb.top() ? ra.top() < rb.top() : ra.left() < rb.left();
    });
    return shown;
}

bool isPaged(Gesture gesture)
{
    return gesture != Gesture::Left && gesture != Gesture::Right;
}

Way wayOf(Gesture gesture)
{
    return gesture == Gesture::Down || gesture == Gesture::Next ? Way::Forward : Way::Back;
}

QString actionOf(Gesture gesture)
{
    switch (gesture) {
    case Gesture::Down:
        return QAccessibleActionInterface::scrollDownAction();
    case Gesture::Up:
        return QAccessibleActionInterface::scrollUpAction();
    case Gesture::Next:
        return QAccessibleActionInterface::nextPageAction();
    case Gesture::Previous:
        return QAccessibleActionInterface::previousPageAction();
    case Gesture::Left:
        return QAccessibleActionInterface::scrollLeftAction();
    case Gesture::Right:
        break;
    }
    return QAccessibleActionInterface::scrollRightAction();
}

// the item's own actions, where an app wrote a handler for that one (Qt Quick lists a
// scroll action only then)
QAccessibleActionInterface *handlerOf(QQuickItem *item, Gesture gesture)
{
    QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(item);
    QAccessibleActionInterface *actions =
            iface && iface->isValid() ? iface->actionInterface() : nullptr;
    return actions && actions->actionNames().contains(actionOf(gesture)) ? actions : nullptr;
}

} // namespace

bool canScroll(const QQuickItem *flickable, Way way)
{
    if (!flickable->isEnabled())
        return false;
    const Range range = rangeOf(flickable);
    const qreal y = number(flickable, "contentY");
    return way == Way::Forward ? y < range.max - slack : y > range.min + slack;
}

Target targetFor(QQuickItem *item, Gesture gesture)
{
    const bool paged = isPaged(gesture);
    for (QQuickItem *around = item; around; around = around->parentItem()) {
        if (handlerOf(around, gesture))
            return { around, true };
        if (paged && isFlickable(around) && canScroll(around, wayOf(gesture)))
            return { around, false };
    }
    return {};
}

bool runHandler(QQuickItem *item, Gesture gesture)
{
    QAccessibleActionInterface *actions = handlerOf(item, gesture);
    if (!actions)
        return false;
    actions->doAction(actionOf(gesture));
    return true;
}

QQuickItem *scrollerFor(QQuickItem *item, Way way)
{
    for (QQuickItem *around = item; around; around = around->parentItem()) {
        if (isFlickable(around) && canScroll(around, way))
            return around;
    }
    return nullptr;
}

void setBandNarrowing(std::function<QRectF(const QQuickItem *, const QRectF &)> narrowing)
{
    g_narrowing = std::move(narrowing);
}

QRectF visibleBand(const QQuickItem *flickable)
{
    const qreal top = std::max<qreal>(0, number(flickable, "topMargin"));
    const qreal bottom = std::max<qreal>(0, number(flickable, "bottomMargin"));
    QRectF own = inWindow(flickable);
    if (top + bottom < own.height())
        own.adjust(0, top, 0, -bottom);
    return g_narrowing ? g_narrowing(flickable, own) : own;
}

bool scrollTo(QQuickItem *flickable, qreal contentY)
{
    const Range range = rangeOf(flickable);
    const qreal target = std::clamp(contentY, range.min, range.max);
    if (std::abs(target - number(flickable, "contentY")) < slack)
        return false;
    flickable->setProperty("contentY", target);
    return true;
}

bool backIntoRange(QQuickItem *flickable)
{
    const Range range = rangeOf(flickable);
    const qreal y = number(flickable, "contentY");
    if (y >= range.min - slack && y <= range.max + slack)
        return false;
    flickable->setProperty("contentY", std::clamp(y, range.min, range.max));
    return true;
}

bool scrollByPage(QQuickItem *flickable, Way way)
{
    const bool forward = way == Way::Forward;
    const QRectF band = ownBand(flickable);
    const QList<Row> rows = rowsOf(flickable);
    // a band a bar has closed altogether still pages, by a point
    const qreal whole = std::max<qreal>(1, band.height());
    qreal step = rows.isEmpty() ? std::max<qreal>(1, whole * (1 - keptOfPage)) : whole;
    for (const Row &row : rows) {
        const QRectF r = inFlickable(flickable, row.item);
        // the row that reaches beyond the band's far edge, or lies beyond it
        if (forward ? r.bottom() <= band.bottom() + slack : r.top() >= band.top() - slack)
            continue;
        // It begins the page (ends it, going back) where its near edge lies inside the
        // band. Where it covers the band it is taller than a page and is paged through by
        // the band: its near edge is at or beyond the band's, by a rounding error too, and
        // a step taken from that edge would be none.
        const qreal toEdge = forward ? r.top() - band.top() : band.bottom() - r.bottom();
        step = std::min(step, toEdge > slack ? toEdge : whole);
    }
    return scrollTo(flickable, number(flickable, "contentY") + (forward ? step : -step));
}

QList<QQuickItem *> rowsShown(const QQuickItem *flickable)
{
    QList<QQuickItem *> shown;
    const QList<Row> rows = rowsIn(flickable);
    for (const Row &row : rows)
        shown << row.item;
    return shown;
}

QStringList positionTexts(const QQuickItem *flickable)
{
    // The context was NativeExtras::AppShell while only the shell paged: an app that
    // translated these texts translates them under this one now.
    const char context[] = "NativeExtras::AccessibleScroll";
    QStringList texts;
    const QList<Row> rows = rowsIn(flickable);
    const QVariant count = flickable->property("count");
    if (!rows.isEmpty() && count.isValid()) {
        texts << QCoreApplication::translate(context, "Rows %1 to %2 of %3")
                         .arg(rows.first().index + 1)
                         .arg(rows.last().index + 1)
                         .arg(count.toInt());
    }
    const Range range = rangeOf(flickable);
    const qreal way = std::max<qreal>(0, range.max - range.min);
    const qreal y = std::clamp(number(flickable, "contentY"), range.min, range.max);
    // pages of the step scrollByPage() takes where the content has no rows, of a band
    // where it has; the last page is where the content ends
    const qreal band = ownBand(flickable).height();
    const qreal page =
            std::max<qreal>(1, rowsOf(flickable).isEmpty() ? band * (1 - keptOfPage) : band);
    const int pages = way < slack ? 1 : int(std::ceil((way - slack) / page)) + 1;
    const int at = y >= range.max - slack
            ? pages
            : std::min(pages - 1, int(std::floor((y - range.min + slack) / page)) + 1);
    texts << QCoreApplication::translate(context, "Page %1 of %2").arg(std::max(1, at)).arg(pages);
    const int percent = way < slack ? 100 : int(std::lround((y - range.min) / way * 100));
    texts << QCoreApplication::translate(context, "%1 percent").arg(percent);
    return texts;
}

QString positionToTell(const QQuickItem *flickable, const QString &lastTold)
{
    const QStringList texts = positionTexts(flickable);
    for (const QString &text : texts) {
        if (text != lastTold)
            return text;
    }
    return texts.last();
}

} // namespace NativeExtras::AccessibleScroll
