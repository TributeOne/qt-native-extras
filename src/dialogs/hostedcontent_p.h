// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: an item of the app for the time a container of the module shows it. The item is
// taken from its place, lies in the container and has the container's size, and is given
// back afterwards. This half knows nothing of the container: what the container is made of
// (a box of the system's glass, a pane of Qt Quick Controls), where it lies and how it comes
// and goes is the backend's.

#include <QObject>
#include <QPointer>
#include <QPropertyBinding>
#include <QQuickItem>
#include <QQuickWindow>

namespace NativeExtras {

// One item is in one container at a time, whatever the container: who shows which item,
// from open() until the container has gone from the screen.
namespace HostedItems {
QObject *holderOf(QQuickItem *item);
void add(QQuickItem *item, QObject *holder);
// `item` may have been deleted meanwhile: then whatever `holder` holds
void remove(QQuickItem *item, QObject *holder);
} // namespace HostedItems

// The item lies either in an item of the container, in the window the container is shown
// over (moveInto), or in a transparent window of its own, which a native container takes as
// a child window of one of its views (moveIntoWindow, showIn).
//
// One rule gives the item its size: it has the size of what it lies in, whatever changes
// that and when. How high it asks to be (implicitHeight) is the container's to follow.
//
// The destructor gives the item back: to its former parent item (or to none), before the
// sibling it lay before, with its former place, size and bindings on them, and with the
// `focus` it had. Anchors are not handled: an anchored item is not for a container. The
// window goes after the item, when the call has returned to the event loop: this may run
// inside an event of that window. A window that goes with the keys gives them on first.
class HostedContent : public QObject
{
    Q_OBJECT

public:
    // `over`: the window the container is shown over (the app's, or the window of a
    // container the app's object lies in)
    explicit HostedContent(QQuickItem *item, QQuickWindow *over, QObject *parent = nullptr);
    ~HostedContent() override;

    QQuickItem *item() const { return m_item; }
    // null unless the item lies in a window of its own
    QQuickWindow *window() const { return m_window; }
    // how high the item asks to be, at least 1
    qreal implicitHeight() const;

    // The item into `holder`, an item of the container, which it fills from now on
    void moveInto(QQuickItem *holder);
    // The item into a window of its own, `width` wide and as high as the item asks to be at
    // that width, until the container gives the window another size. The window has an
    // alpha channel and clears to transparent: the container's material shows through where
    // the item draws nothing. It carries the dynamic property "_nativeextras_hosted", by
    // which NativeExtras.Shell's Keyboard knows a window that a container keeps above the
    // keyboard (the modules do not link each other).
    QQuickWindow *moveIntoWindow(qreal width);
    // The container gives the item's window `size` and shows it `scale` times as large as
    // the item is laid out (a sheet of the system that floats is shown smaller than the
    // window it is shown over, with all it holds): the item is laid out for the size divided
    // by the scale, now, also where the window hears of its size only later. The scale is
    // that of an item between the window and the app's item, which keeps its own.
    void setShown(QSizeF size, qreal scale);

    // Whether a finger's vertical drag from `position` (in the item's window) would scroll
    // something of the item: a Flickable under it with more content than room; and whether
    // that can still go back, towards its beginning.
    enum Scroll { ScrollsNothing = 0, Scrolls = 1, ScrollsBack = 2 };
    int scrollAt(QPointF position) const;

    // The keyboard focus to the item (and to its window, if it has one of its own) ...
    void takeFocus();
    // ... and back to where it was: to the window that had it (the window of a container
    // below this one, say) if that still shows and is not on its way out itself, else to the
    // app's window, and to the item that had it there. Not if the focus has gone elsewhere
    // in the meantime. The container is on its way out from here on.
    void returnFocus();

    // Native containers (hostedcontent_ios.mm; not defined elsewhere).
    // Makes the window a child window of the native view `hostView` and shows it; false if
    // the platform has no window for the view.
    bool showIn(WId hostView);
    // The container laid its views out: tells Qt where the window lies now
    void hostLaidOut();

signals:
    void implicitHeightChanged();
    // the app deleted the item while it was here
    void itemDestroyed();

private:
    void take();
    void fill();
    void layOut();
    void settle();
    QWindow *focusTarget() const;
    // hostedcontent_ios.mm: what Qt's iOS plugin tells assistive technology of the window
    // is built anew soon (accessibleplugin_p.h in Core)
    void followAccessibility();
    void refreshAccessibilitySoon();

    QPointer<QQuickItem> m_item;
    QPointer<QQuickWindow> m_over;
    QPointer<QWindow> m_base; // the app's window under every container
    QPointer<QQuickItem> m_holder; // what the item lies in: an item of the container or of m_window
    QQuickWindow *m_window = nullptr;
    QWindow *m_host = nullptr; // the foreign window of a native container's view

    // the item's place before it was taken
    QPointer<QQuickItem> m_formerParent;
    QPointer<QQuickItem> m_formerNext;
    QPointer<QQuickItem> m_formerFocusItem;
    QPointer<QWindow> m_formerFocusWindow; // with a window of its own
    QPointF m_formerPosition;
    QSizeF m_formerSize;
    QPropertyBinding<qreal> m_formerBindings[4]; // x, y, width, height
    bool m_formerImplicitWidth = false;
    bool m_formerImplicitHeight = false;
    bool m_formerFocus = false;
    bool m_taken = false;
    bool m_leaving = false; // returnFocus() was called
    qreal m_scale = 1;
    QSizeF m_shownSize; // setShown(): the size the window is getting; empty once it has it
    QPointF m_reported; // hostLaidOut(): the window's place Qt was told last
    bool m_accessibilityDue = false;
    qint64 m_accessibilityBuilt = 0;
};

} // namespace NativeExtras
