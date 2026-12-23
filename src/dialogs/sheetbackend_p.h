// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what a backend of Sheet implements. A Sheet makes a backend for each open() and
// drops it when the sheet has gone. A backend is the container: it shows the content through
// a HostedContent (hostedcontent_p.h), which knows nothing of the container.

#include <QPointer>
#include <QQuickItem>

#include <functional>
#include <memory>

namespace NativeExtras {

class SheetBackend
{
public:
    // how a person sent the sheet away
    enum class Way { Swipe, OutsidePress };

    struct Request
    {
        QPointer<QQuickItem> content;
        QPointer<QQuickItem> anchor; // an item in the window to show the sheet over
        // the object of the app that asks: the Qt Quick backend makes its items with that
        // object's QML engine and context (the anchor may be an item made in C++, without one)
        QPointer<QObject> owner;
        Qt::ColorScheme colorScheme = Qt::ColorScheme::Unknown; // Unknown: the system's
        bool dismissible = true;
    };
    // A backend calls exactly one of the two, once, when its sheet has gone from the screen
    // and the content is back (or deleted).
    struct Listener
    {
        // a person sent the sheet away
        std::function<void(Way)> dismissed;
        // by any other way: after hide(), or without it when the sheet cannot stay (the
        // content or the window was deleted, the system took the container away)
        std::function<void()> closed;
    };

    virtual ~SheetBackend() = default;

    // Shows the sheet and gives the content the keyboard focus; false, after a warning, when
    // it cannot be shown
    virtual bool show(const Request &request, Listener listener) = 0;
    // Takes the sheet from the screen and gives the keyboard focus back to where it was;
    // listener.closed follows when it has gone. With `now` nothing is animated and
    // the listener is called before hide() returns. A second call without `now` does nothing.
    virtual void hide(bool now) = 0;
    // whether a person may send the open sheet away, from now on
    virtual void setDismissible(bool dismissible) = 0;
};

// a pane of Qt Quick Controls at the lower edge of the overlay of the anchor's window
// (quicksheetbackend.cpp)
std::unique_ptr<SheetBackend> createQuickSheetBackend();
// the system's sheet (sheet_ios.mm; none elsewhere, sheet_stub.cpp)
bool platformSheetAvailable();
// Called when a Sheet is made: what the platform has to follow from then on, before a sheet
// is ever shown (on iOS: where the keyboard is)
void preparePlatformSheet();
std::unique_ptr<SheetBackend> createPlatformSheetBackend();

} // namespace NativeExtras
