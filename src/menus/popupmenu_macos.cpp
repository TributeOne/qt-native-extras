// SPDX-License-Identifier: BSD-3-Clause
// macOS: Qt shows a Menu with popupType Popup.Native as an NSMenu (popupmenu.cpp). Qt does not
// hand a MenuItem's visible to the NSMenu item (Qt 6.11.3, qquicknativemenuitem.cpp,
// QQuickNativeMenuItem::sync, where the call is commented out), so the menu showed hidden
// items. QCocoaMenuItem does take it (qcocoamenuitem.mm: setVisible, then sync sets the NSMenu
// item's hidden), so PopupMenu sets it on Qt's native items before Qt syncs them. Qt's
// platform interface and its native menu items are private API of Qt.
#include "popupmenu_p.h"

#include <QQuickItem>
#include <QtGui/qpa/qplatformmenu.h>
#include <QtQuick/private/qquickitem_p.h>
#include <QtQuickTemplates2/private/qquickmenu_p.h>
#include <QtQuickTemplates2/private/qquickmenu_p_p.h>
#include <QtQuickTemplates2/private/qquicknativemenuitem_p.h>

namespace NativeExtras {

bool platformPopupMenuAvailable()
{
    return true;
}

// the Native backend is Qt's own NSMenu (popupmenu.cpp)
std::unique_ptr<PopupMenuBackend> createPlatformPopupMenuBackend()
{
    return nullptr;
}

void hideHiddenQtNativeItems(QObject *object)
{
    auto *menu = qobject_cast<QQuickMenu *>(object);
    // without a native menu (where the platform has none) Qt shows the Menu itself
    if (!menu || !QQuickMenuPrivate::get(menu)->maybeNativeHandle())
        return;
    // Qt keeps a native item at the index of each of the Menu's items, also for items it
    // cannot show (qquicknativemenuitem.cpp, QQuickNativeMenuItem::createFromNonNativeItem)
    const QList<QQuickNativeMenuItem *> nativeItems = QQuickMenuPrivate::get(menu)->nativeItems;
    if (nativeItems.size() != menu->count()) {
        qWarning("PopupMenu: the native menu does not match the Menu, hidden items may show");
        return;
    }
    for (int i = 0; i < menu->count(); ++i) {
        QQuickNativeMenuItem *nativeItem = nativeItems.at(i);
        QQuickItem *item = menu->itemAt(i);
        if (!nativeItem || !nativeItem->handle() || !item)
            continue;
        nativeItem->handle()->setVisible(QQuickItemPrivate::get(item)->explicitVisible);
        if (QQuickMenu *subMenu = nativeItem->subMenu())
            hideHiddenQtNativeItems(subMenu);
    }
}

// Qt 6.11.3 resolves a Menu that has a native menu as native whatever its popupType
// (qquickmenu.cpp, QQuickMenuPrivate::resolvedPopupType: "If the root menu is native, this
// menu needs to be native as well"), and it removes the native menu only when the resolved
// type is not native (QQuickMenuPrivate::syncWithUseNativeMenu), so it never does. PopupMenu
// removes it itself, as Qt would (QQuickMenuPrivate::removeNativeMenu, which also resets the
// sub-Menus).
void dropQtNativeMenu(QObject *object)
{
    auto *menu = qobject_cast<QQuickMenu *>(object);
    if (!menu || menu->isVisible())
        return;
    QQuickMenuPrivate *d = QQuickMenuPrivate::get(menu);
    if (d->maybeNativeHandle())
        d->removeNativeMenu();
}

} // namespace NativeExtras
