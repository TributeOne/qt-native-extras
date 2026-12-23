// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QList>
#include <QRectF>
#include <QString>

#include <functional>

class QQuickItem;

// Private: what VoiceOver's scroll gesture moves and how far (accessiblescroll.h). The
// rule is Qt Quick's and the same on every platform, so that it is tested on a desktop;
// asking it is iOS's (accessiblescroll_ios.mm).

namespace NativeExtras::AccessibleScroll {

// The gesture as VoiceOver names it: Down brings into view what lies further down the
// content, Up what lies above; Next and Previous are the same without a direction.
// Sideways nothing is paged here: Left and Right reach only a handler an app wrote.
enum class Gesture { Down, Up, Next, Previous, Left, Right };

// Forward: what lies further down the content comes into view. Back: what lies above.
enum class Way { Forward, Back };

// What answers a gesture asked on `item`: the nearest item around it, `item` itself
// counted, that either has a handler of the app for that direction
// (Accessible.onScrollDownAction and the like: `handler`, to be run with runHandler()) or
// is a Flickable that can still move that way (to be moved with scrollByPage()). A list at
// its end hands the gesture to what lies around it; `item` is null where nothing answers.
struct Target
{
    QQuickItem *item = nullptr;
    bool handler = false;
};
Target targetFor(QQuickItem *item, Gesture gesture);

// runs the app's handler for `gesture` on `item`, as Qt's own method does for the element
// under the cursor; false where the item has none
bool runHandler(QQuickItem *item, Gesture gesture);

// The Flickable a scroll asked on `item` moves by the rule alone: the nearest one around
// it, `item` itself counted, that can still move that way; null where none can.
QQuickItem *scrollerFor(QQuickItem *item, Way way);

// Whether `flickable` has content beyond its edge that way and takes input: a disabled
// one is not scrolled. One that is not interactive is: it is moved by something else than
// Qt's own drag, a scroller or the app, and the gesture is one more such thing.
bool canScroll(const QQuickItem *flickable, Way way);

// Where the content of `flickable` can be seen, in its window's coordinates: its own
// rectangle less its top and bottom margin, made smaller by what setBandNarrowing() names.
// The margins are taken for the place of an app's own bars over the list; where they are
// plain padding the page is that much shorter, and one row more is repeated.
QRectF visibleBand(const QQuickItem *flickable);

// For a shell whose bars cover a part of a list: gets the Flickable and its rectangle in
// the window and gives the part that shows. An empty function takes it away again.
void setBandNarrowing(std::function<QRectF(const QQuickItem *, const QRectF &)> narrowing);

// Moves `flickable` by a page, at most to its end: forward so that the row cut off at the
// band's lower edge becomes the first one shown, back so that the row cut off at the
// upper edge becomes the last; a row taller than the band is paged through by the band;
// by nine tenths of the band where the content has no rows. A row is an item of the
// content with a whole-numbered `index` (a view's delegate, a Repeater's item) that the
// view shows now. False, and nothing moves, at the end; never false while canScroll().
bool scrollByPage(QQuickItem *flickable, Way way);

// contentY within the range of `flickable`; false where that moves nothing
bool scrollTo(QQuickItem *flickable, qreal contentY);

// Puts contentY back into the range the Flickable has now; true where it was outside. A
// ListView estimates its content's height from the rows it has made: a move to the
// estimated end can lie beyond the end the view finds once it has made the rows there, and
// a position written from outside is not put back by the view.
bool backIntoRange(QQuickItem *flickable);

// the rows fully in the band, from the top
QList<QQuickItem *> rowsShown(const QQuickItem *flickable);

// The place in words, the best first: "Rows 9 to 16 of 400" for a view with a count and
// rows fully shown; "Page 2 of 5"; "40 percent". Never empty, the last two always there.
QStringList positionTexts(const QQuickItem *flickable);

// The place for VoiceOver to tell after a move: the first of positionTexts() that is not
// `lastTold`. VoiceOver takes the same text twice for an end that was reached, and no
// single wording differs after every move in every kind of view.
QString positionToTell(const QQuickItem *flickable, const QString &lastTold);

// While `active`, the gesture is handled as if the app had enabled it: for a shell whose
// native bars are shown. Installs what setAccessibleScrollEnabled() installs.
void setActiveForShell(bool active);

} // namespace NativeExtras::AccessibleScroll
