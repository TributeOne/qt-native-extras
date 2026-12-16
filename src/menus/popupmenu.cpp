// SPDX-License-Identifier: BSD-3-Clause
// The Native backend on macOS is Qt's own: a Menu whose popupType is Popup.Native becomes an
// NSMenu (qt-docs 6.11, Popup.popupType). Qt emits the Menu's aboutToShow before it puts the
// entries into the native menu, and does that at every opening (Qt 6.11.3, qquickmenu.cpp,
// QQuickMenuPrivate::setNativeMenuVisible), so entries that the app fills there, or inserts and
// removes in between, are those shown. On iOS Qt's native menu is not the system's menu of
// today (Qt 6.11.3, qiosmenu.mm: UIMenuController or UIPickerView), so there is no Native
// backend there yet.
#include "popupmenu.h"
#include "popupmenu_p.h"

#include <QJSValue>
#include <QQmlEngine>
#include <QQuickItem>

namespace NativeExtras {

namespace {

// QQuickPopup::PopupType, from its QML type
constexpr int popupTypeNative = 2;

} // namespace

void PopupMenu::setMenu(QObject *menu)
{
    if (m_menu == menu)
        return;
    m_menu = menu;
    m_quickPopupType = -1;
    emit menuChanged();
}

void PopupMenu::setBackend(Backend backend)
{
    if (m_backend == backend)
        return;
    const Backend before = activeBackend();
    m_backend = backend;
    emit backendChanged();
    if (activeBackend() != before)
        emit activeBackendChanged();
}

PopupMenu::Backend PopupMenu::activeBackend() const
{
    return m_backend != QtQuick && nativeAvailable() ? Native : QtQuick;
}

bool PopupMenu::nativeAvailable()
{
    return platformPopupMenuAvailable();
}

void PopupMenu::popup(QQuickItem *item)
{
    QQmlEngine *engine = m_menu ? qmlEngine(m_menu) : nullptr;
    if (!engine) {
        qWarning("PopupMenu: no menu of a QML engine, nothing to open");
        return;
    }
    // Qt makes the menu native, or not, the next time it opens (Qt 6.11.3,
    // QQuickMenu::setVisible)
    const int type = m_menu->property("popupType").toInt();
    if (m_quickPopupType < 0)
        m_quickPopupType = type;
    const int wanted = activeBackend() == Native ? popupTypeNative : m_quickPopupType;
    if (type != wanted)
        m_menu->setProperty("popupType", wanted);
    QJSValue menu = engine->toScriptValue(m_menu.data());
    QJSValueList arguments;
    if (item)
        arguments = { engine->toScriptValue(item), 0, item->height() };
    const QJSValue result =
            menu.property(QStringLiteral("popup")).callWithInstance(menu, arguments);
    if (result.isError())
        qWarning("PopupMenu: %s", qPrintable(result.toString()));
}

} // namespace NativeExtras
