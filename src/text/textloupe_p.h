// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: the system's loupe of a platform that has one for text drawn by Qt
// (textloupe_ios.mm; none elsewhere, textloupe_stub.cpp)

#include <QPointF>
#include <QRectF>

#include <memory>

class QQuickItem;

namespace NativeExtras {

class TextLoupeBackend
{
public:
    virtual ~TextLoupeBackend() = default;

    // Shows the loupe over `item`'s window at `point`; points and rects are in the window's
    // (scene) coordinates. `caret` is empty without a caret or handle. False when the system
    // does not show it.
    virtual bool begin(QQuickItem *item, QPointF point, QRectF caret, bool tracksCaret) = 0;
    // `tracksCaret`: the loupe follows the caret instead of the finger
    virtual void move(QPointF point, QRectF caret, bool tracksCaret) = 0;
    virtual void end() = 0;
};

bool platformTextLoupeAvailable();
// null where the platform has no loupe for text drawn by Qt
std::unique_ptr<TextLoupeBackend> createPlatformTextLoupeBackend();

} // namespace NativeExtras
