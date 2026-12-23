// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what a backend of GlassBox implements. A GlassBox makes a backend for each open()
// and drops it when the box has gone. A backend is the container: it shows the content
// through a HostedContent (hostedcontent_p.h), which knows nothing of the container.

#include <QPointer>
#include <QQuickItem>

#include <functional>
#include <memory>

namespace NativeExtras {

// The width of a box: that of the system's alerts. UIKit has no public value for it; 320 is
// what a UIAlertController's view measures on an iPhone 15 Pro Max with iOS 27.2, with and
// without a text field. Less only where the window leaves less.
inline constexpr qreal glassBoxWidth = 320;
// what a box keeps free of the window's sides, of the upper safe area and of the keyboard
inline constexpr qreal glassBoxMargin = 16;

class GlassBoxBackend
{
public:
    struct Request
    {
        QPointer<QQuickItem> content;
        QPointer<QQuickItem> anchor; // an item in the window to show the box over
        // the object of the app that asks: the Qt Quick backend makes its items with that
        // object's QML engine and context (the anchor may be an item made in C++, without one)
        QPointer<QObject> owner;
        Qt::ColorScheme colorScheme = Qt::ColorScheme::Unknown; // Unknown: the system's
    };
    struct Listener
    {
        // a press beside the box
        std::function<void()> outsidePressed;
        // The box has gone from the screen and the content is back (or deleted). Once: after
        // hide(), or without it when the box cannot stay (the content or the window was
        // deleted, the system took the container away).
        std::function<void()> closed;
    };

    virtual ~GlassBoxBackend() = default;

    // Shows the box and gives the content the keyboard focus; false, after a warning, when it
    // cannot be shown
    virtual bool show(const Request &request, Listener listener) = 0;
    // Takes the box from the screen and gives the keyboard focus back to the window it was
    // shown over; listener.closed follows when it has gone. With `now` nothing is animated and
    // the listener is called before hide() returns. A second call without `now` does nothing.
    virtual void hide(bool now) = 0;
};

// a pane of Qt Quick Controls in the overlay of the anchor's window (quickglassboxbackend.cpp)
std::unique_ptr<GlassBoxBackend> createQuickGlassBoxBackend();
// the system's glass (glassbox_ios.mm; none elsewhere, glassbox_stub.cpp)
bool platformGlassBoxAvailable();
std::unique_ptr<GlassBoxBackend> createPlatformGlassBoxBackend();

} // namespace NativeExtras
