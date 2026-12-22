// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QtCore/qnamespace.h>

class QObject;

namespace NativeExtras {

// Tells a Flickable that a scroller moves the velocity of that move, in lp/s along `axis`
// (positive while contentY or contentX grows), or 0 at rest; does nothing if `target` is not a
// Flickable. A write of contentY or contentX tells Qt no velocity, and a ListView or GridView
// takes the side it builds rows ahead on from it: without one only after the content, so every
// row that comes in from the other side would be built in the frame that shows it. Set it right
// before each write, as Qt's own rounding of the content (a fixup on Flickable's timeline, whose
// end calls movementEnding) sets it back to 0 in between.
//
// Uses QQuickFlickablePrivate (AxisData::smoothVelocity, velocityTimeline), checked against
// Qt 6.11: QQuickListView::viewportMoved and QQuickGridView::viewportMoved read the sign
// (qquicklistview.cpp, qquickgridview.cpp); QQuickFlickable::setContentY/setContentX set vTime, so
// QQuickFlickablePrivate::viewportAxisMoved leaves the value alone for such a write; and
// QQuickFlickable::movementEnding zeroes it (qquickflickable.cpp).
void setFlickableVelocity(QObject *target, Qt::Orientation axis, double velocity);

// the velocity told for a move whose speed the scroller does not track (a drag): its direction
constexpr double kDirectionOnlyVelocity = 1.0;

} // namespace NativeExtras
