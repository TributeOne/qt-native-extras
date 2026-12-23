// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QList>

class QQuickItem;
class QQuickWindow;

// Private: which delegates of an item view are told to assistive technology
// (accessiblerows.h). The rule reads and writes Qt Quick's items through their meta
// objects, the same on every platform, so that it is tested on a desktop.

namespace NativeExtras::AccessibleRows {

// a ListView or a GridView
bool isItemView(const QQuickItem *item);

// The place in a model that an item of a plain Flickable's content says it has: its
// property `index` (a Repeater's item with a required property), or `index` of its
// context's object. -1: it says none. A view's delegates are asked through indexIn().
int rowIndex(const QQuickItem *row);

// The index for which `view` (an item view) shows `item` as a row now; -1 where it shows
// another item there or none: for its header, footer, highlight and sections, for
// anything an app put into its content, and for a delegate that waits for reuse (a view
// with reuseItems keeps those among its items, at their old places). Asked of the view
// (indexAt() at the item's middle, itemAtIndex() of the answer), so a delegate needs no
// `index` of its own.
int indexIn(const QQuickItem *view, const QQuickItem *item);

// the rows `view` shows now, the ones it keeps ready outside its viewport too
struct Row
{
    QQuickItem *item;
    int index;
};
QList<Row> rowsOf(const QQuickItem *view);

// Qt's rule for a delegate that is told: it lies in the viewport, the display margins
// counted, an edge that touches counted too; a grid's delegate by its cell
bool inViewport(const QQuickItem *view, const QQuickItem *row);

// Puts the rows of `view` right: a row in the viewport is told, another row and a current
// item the view has let go are not. The number of rows that changed. What is no row now
// is not touched: a delegate that waits for reuse was already put right by Qt when it
// was let go.
int putRight(QQuickItem *view);

// the same for every item view shown in `window`
int putRightIn(QQuickWindow *window);

// iOS: the accessibility elements Qt's plugin has built for `window` are forgotten. Called
// for every window whose rows changed: Qt does that itself for a top-level window when a
// flag changes (there this is once more), not for a child window, which the window of a
// native container is. Elsewhere nothing.
void forgetElements(QQuickWindow *window);

} // namespace NativeExtras::AccessibleRows
