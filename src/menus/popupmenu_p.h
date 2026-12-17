// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: the system's menu of a platform where PopupMenu brings its own (iOS), and whether
// a platform has the system's menus at all (popupmenu_ios.mm, popupmenu_macos.cpp;
// popupmenu_stub.cpp elsewhere)

#include <QList>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>

class QObject;
class QQuickItem;

namespace NativeExtras {

class PopupMenuBackend
{
public:
    // an entry as PopupMenu read it from the Menu, visible entries only
    struct Entry
    {
        enum Kind { Item, Separator, Submenu };
        Kind kind = Item;
        QString text; // a Submenu's: the sub-Menu's title
        QString iconName; // the MenuItem's icon.name
        bool enabled = true;
        bool checkable = false;
        bool checked = false;
        bool destructive = false; // PopupMenu.destructive
        int id = -1; // an Item's, which chosen() reports
        QList<Entry> entries; // a Submenu's
    };
    struct Request
    {
        QList<Entry> entries;
        QPointer<QQuickItem> anchor; // the menu opens at it, in its window
    };
    // What the backend calls, in this order, each at most once: chosen with the id of the
    // entry the user chose (not without a choice), hiding when the menu begins to go, closed
    // when it has gone. Nothing after hide().
    struct Listener
    {
        std::function<void(int)> chosen;
        std::function<void()> hiding;
        std::function<void()> closed;
    };

    virtual ~PopupMenuBackend() = default;

    virtual void show(const Request &request, Listener listener) = 0;
    // closes the menu without a word to the listener
    virtual void hide() = 0;
};

bool platformPopupMenuAvailable();
// the system's menu where PopupMenu brings its own; null where the Native backend is Qt's own
// (macOS) or there is none
std::unique_ptr<PopupMenuBackend> createPlatformPopupMenuBackend();
// Where the Native backend is Qt's own (macOS): leaves the items that the app hid out of the
// native menu of `menu`, a Menu of Qt Quick Controls, and of its sub-Menus. Called in the Menu's
// aboutToShow, before Qt fills the native menu. Does nothing elsewhere.
void hideHiddenQtNativeItems(QObject *menu);
// Where the Native backend is Qt's own (macOS): removes the native menu that Qt made for
// `menu`, so that the Menu opens as itself again. Qt keeps a Menu native once it has a native
// menu, whatever its popupType says. Does nothing elsewhere, or while the Menu is open.
void dropQtNativeMenu(QObject *menu);

} // namespace NativeExtras
