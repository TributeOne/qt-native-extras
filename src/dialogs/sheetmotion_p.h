// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QRectF>

#include <algorithm>
#include <cmath>

// Private: where the native sheet puts Qt's view, and why it writes that without an
// animation while the system moves the sheet.
//
// The system moves a sheet by animating it: its model has the new place at once, what is
// shown gets there over some frames (the spring after a finger let go of the rubber band,
// a sheet that grows, the change between floating and full, the keyboard), and it lays the
// sheet out inside that animation. What is written to a view there is animated along. For
// Qt's view and the stage it lies in that is wrong twice.
// - Its size. Qt draws for the size its view has in the model, at once; a view the system
//   animates from one size to another is shown at the sizes between while Qt's picture
//   already has the last one, so the content is stretched or squeezed until the motion has
//   ended. Seen as rows that jump down when a finger lets go of a sheet dragged beyond its
//   height (the sheet is 47 points higher at that moment, and for the length of the spring
//   the rows stand lower by up to that much), and as squeezed content while a sheet grows.
// - Its place. The stage undoes the system's scale and place, and Qt's view stands in the
//   stage where the sheet lies in the window. Animated, each of the three goes its own way
//   from the old value to the new one, and their product is not where the sheet is on the
//   way: 26 points off at the start of the change from floating to full.
// The upper left corner needs no animation. Qt's view lies on the sheet's rectangle: its
// corner stands at the sheet's own, less than a point off (the window's whole points),
// whatever the sheet's place, height and scale (contentFrame() below, and its test). So
// everything is written at once, and the corner goes with the sheet because the view lies
// in it: moved and scaled by the system exactly as the sheet is.
//
// The lower edge pays for it. While the system animates the sheet's HEIGHT, the view has
// the height of the end from the first frame on, and the shown sheet gets there later:
// - a sheet that gets lower shows bare sheet below the view until its spring has ended;
// - a sheet that gets higher has the view reach beyond its shown edge, where the system's
//   own clipping view cuts it, round corners included;
// - what the item anchors to its lower edge stands at the end's place at once and so
//   jumps against the shown edge, by as much as the height changes.
// Following the shown sheet frame by frame instead was measured and not taken: Qt does not
// draw a new size in every frame at 120 Hz (68 frames in the 108 of one spring), so the
// view lagged one to two frames and the jump only got about three times smaller
// (docs/decisions/0048). A sheet's content hangs from the top.

namespace NativeExtras::SheetMotion {

// The slack for a whole point that the arithmetic of the system's transforms left a hair
// short of or beyond (58.9999999 for 59)
constexpr double hair = 0.01;

// Qt's view's rectangle in the window, for a sheet that lies at `sheet` there and a
// keyboard whose upper edge is at `keyboardTop` (far below the window without one). Whole
// points, as Qt's window has them. Never lower than the sheet's upper edge and never
// ending above what shows of the sheet, by less than a point each: an item that just fits
// does not come to scroll, and no line of bare sheet shows at either edge. Sideways the
// nearest whole point. At least a point high, whatever the keyboard leaves.
inline QRectF contentFrame(const QRectF &sheet, double keyboardTop)
{
    const double left = std::round(sheet.left());
    const double top = std::floor(sheet.top() + hair);
    const double bottom = std::ceil(std::min(sheet.bottom(), keyboardTop) - hair);
    return QRectF(left, top, std::round(sheet.right()) - left, std::max(1.0, bottom - top));
}

} // namespace NativeExtras::SheetMotion
