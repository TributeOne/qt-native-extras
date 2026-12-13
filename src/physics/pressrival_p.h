// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QPointF>

namespace NativeExtras {

// An item that sees the pointer events of the items inside it (a child event filter) and
// may take a touch from them, but only one that begins at certain places. A PlatformScroller
// inside it asks before its drag wins at touch down. An item with a child event filter that
// does not implement this counts as a rival everywhere.
class PressRival
{
public:
    virtual ~PressRival() = default;
    // whether a touch that begins at scenePos may be taken by this item
    virtual bool mayTakePressAt(QPointF scenePos) const = 0;
    // whether the edge strip a PlatformScroller has for this item (setEdgeGesture) may take a
    // touch that begins now
    virtual bool edgeStripFree() const { return true; }
};

} // namespace NativeExtras

Q_DECLARE_INTERFACE(NativeExtras::PressRival, "NativeExtras.PressRival")
