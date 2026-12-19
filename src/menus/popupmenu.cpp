// SPDX-License-Identifier: BSD-3-Clause
// The Native backend on macOS is Qt's own: a Menu whose popupType is Popup.Native becomes an
// NSMenu (qt-docs 6.11, Popup.popupType). Qt emits the Menu's aboutToShow before it puts the
// entries into the native menu, and does that at every opening (Qt 6.11.3, qquickmenu.cpp,
// QQuickMenuPrivate::setNativeMenuVisible), so entries that the app fills there, or inserts and
// removes in between, are those shown.
//
// On iOS Qt's native menu is not the system's menu of today (Qt 6.11.3, qiosmenu.mm:
// UIMenuController or UIPickerView). There PopupMenu reads the Menu itself and hands the
// entries to a backend of its own (popupmenu_ios.mm), and plays the Menu's part: it emits the
// Menu's aboutToShow before it reads the entries, and its aboutToHide and closed when the
// system's menu goes. The Menu of Qt Quick Controls itself is not opened then.
#include "popupmenu.h"
#include "popupmenu_p.h"

#include <QJSValue>
#include <QMetaProperty>
#include <QQmlEngine>
#include <QQuickItem>

// QQuickItemPrivate::explicitVisible: whether the app hid an entry. Its public `visible` is
// false for every entry of a Menu that is not open, so it cannot tell.
#include <QtQuick/private/qquickitem_p.h>

#include <utility>

namespace NativeExtras {

namespace {

// QQuickPopup::PopupType, from its QML type
constexpr int popupTypeNative = 2;

// emits a signal of the Menu (aboutToShow, aboutToHide, closed) as Qt's native menu does
void emitMenuSignal(QObject *menu, const char *signal)
{
    if (menu)
        QMetaObject::invokeMethod(menu, signal);
}

QQuickItem *menuItemAt(QObject *menu, int index)
{
    QQuickItem *item = nullptr;
    QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, index));
    return item;
}

// the name of a MenuItem's icon (QQuickIcon, a value type)
QString iconName(const QObject *item)
{
    const QVariant icon = item->property("icon");
    const QMetaObject *metaObject = icon.metaType().metaObject();
    if (!metaObject)
        return {};
    const int index = metaObject->indexOfProperty("name");
    return index < 0 ? QString()
                     : metaObject->property(index).readOnGadget(icon.constData()).toString();
}

bool isDestructive(QObject *item)
{
    auto *attached =
            qobject_cast<PopupMenuAttached *>(qmlAttachedPropertiesObject<PopupMenu>(item, false));
    return attached && attached->isDestructive();
}

// What Qt's own native menu does when the user chooses an entry (Qt 6.11.3,
// qquicknativemenuitem.cpp, QQuickNativeMenuItem::createFromNonNativeItem): an Action's entry
// triggers the Action, which clicks the MenuItem; a plain MenuItem is toggled when it is
// checkable and then emits clicked, and so triggered (qquickmenuitem.cpp, the constructor).
void triggerEntry(QQuickItem *item, QObject *menu)
{
    if (auto *action = item->property("action").value<QObject *>()) {
        QMetaObject::invokeMethod(action, "trigger", Q_ARG(QObject *, menu));
        return;
    }
    if (item->property("checkable").toBool())
        QMetaObject::invokeMethod(item, "toggle");
    QMetaObject::invokeMethod(item, "clicked");
}

// The entries of `menu` (or of a sub-Menu) as the app has them after the Menu's aboutToShow,
// which this emits first, without the entries the app hid. Adds the menu to `shownMenus` and
// each entry that can be chosen to `shownItems`, at the index that is its id.
QList<PopupMenuBackend::Entry> readEntries(QObject *menu, QList<QPointer<QObject>> &shownMenus,
                                           QList<QPointer<QQuickItem>> &shownItems)
{
    using Entry = PopupMenuBackend::Entry;
    QList<Entry> entries;
    QPointer<QObject> guard(menu);
    shownMenus.append(menu);
    emitMenuSignal(menu, "aboutToShow");
    if (!guard)
        return entries;
    const int count = menu->property("count").toInt();
    for (int i = 0; i < count; ++i) {
        QQuickItem *item = menuItemAt(menu, i);
        if (!item || !QQuickItemPrivate::get(item)->explicitVisible)
            continue;
        Entry entry;
        if (item->inherits("QQuickMenuSeparator")) {
            entry.kind = Entry::Separator;
        } else if (!item->inherits("QQuickMenuItem")) {
            continue;
        } else if (auto *subMenu = item->property("subMenu").value<QObject *>()) {
            entry.kind = Entry::Submenu;
            entry.text = subMenu->property("title").toString();
            entry.enabled = subMenu->property("enabled").toBool();
            entry.entries = readEntries(subMenu, shownMenus, shownItems);
        } else {
            entry.text = item->property("text").toString();
            entry.iconName = iconName(item);
            entry.enabled = item->isEnabled();
            entry.checkable = item->property("checkable").toBool();
            entry.checked = item->property("checked").toBool();
            entry.destructive = isDestructive(item);
            entry.id = int(shownItems.size());
            shownItems.append(item);
        }
        entries.append(std::move(entry));
    }
    return entries;
}

} // namespace

void PopupMenuAttached::setDestructive(bool destructive)
{
    if (m_destructive == destructive)
        return;
    m_destructive = destructive;
    emit destructiveChanged();
}

PopupMenu::PopupMenu(QObject *parent) : QObject(parent) { }

// the system's menu goes without a word to the Menu
PopupMenu::~PopupMenu()
{
    if (m_backendInUse)
        m_backendInUse->hide();
}

void PopupMenu::setMenu(QObject *menu)
{
    if (m_menu == menu)
        return;
    disconnect(m_qtNativeShow);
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
    if (m_backendInUse)
        return;
    std::unique_ptr<PopupMenuBackend> backend = std::move(m_testBackend);
    if (!backend && activeBackend() == Native)
        backend = createPlatformPopupMenuBackend();
    if (backend) {
        // without an item at the Menu's parent: there is no mouse to open it at
        QQuickItem *anchor = item ? item : m_menu->property("parent").value<QQuickItem *>();
        if (anchor && anchor->window()) {
            popupOwn(anchor, std::move(backend));
            return;
        }
        qWarning("PopupMenu: no item in a window to open the system's menu at, opening the "
                 "Menu instead");
    }
    popupQt(engine, item, activeBackend() == Native && !backend);
}

// the QtQuick backend, and the Native one where it is Qt's own
void PopupMenu::popupQt(QQmlEngine *engine, QQuickItem *item, bool native)
{
    // Qt makes the menu native, or not, the next time it opens (Qt 6.11.3,
    // QQuickMenu::setVisible)
    const int type = m_menu->property("popupType").toInt();
    if (m_quickPopupType < 0)
        m_quickPopupType = type;
    const int wanted = native ? popupTypeNative : m_quickPopupType;
    // Qt's own native menu shows items whose visible is false (Qt 6.11.3,
    // qquicknativemenuitem.cpp, QQuickNativeMenuItem::sync), so PopupMenu hides them in the
    // Menu's aboutToShow, which comes before Qt fills the native menu
    // (QQuickMenuPrivate::setNativeMenuVisible). Connected anew at each opening: it runs after
    // the app's own handlers of aboutToShow, which may change what is visible.
    disconnect(m_qtNativeShow);
    if (native) {
        m_qtNativeShow = connect(m_menu.data(), SIGNAL(aboutToShow()), this,
                                 SLOT(hideHiddenQtNativeItems()));
    }
    if (type != wanted)
        m_menu->setProperty("popupType", wanted);
    // a Menu that was native stays so in Qt 6.11.3 unless its native menu goes (macOS)
    if (!native)
        dropQtNativeMenu(m_menu);
    QJSValue menu = engine->toScriptValue(m_menu.data());
    QJSValueList arguments;
    if (item)
        arguments = { engine->toScriptValue(item), 0, item->height() };
    const QJSValue result =
            menu.property(QStringLiteral("popup")).callWithInstance(menu, arguments);
    if (result.isError())
        qWarning("PopupMenu: %s", qPrintable(result.toString()));
}

void PopupMenu::hideHiddenQtNativeItems()
{
    NativeExtras::hideHiddenQtNativeItems(m_menu);
}

// the system's menu of a backend of our own
void PopupMenu::popupOwn(QQuickItem *anchor, std::unique_ptr<PopupMenuBackend> backend)
{
    m_shownMenus.clear();
    m_shownItems.clear();
    PopupMenuBackend::Request request;
    request.anchor = anchor;
    request.entries = readEntries(m_menu, m_shownMenus, m_shownItems);
    m_backendInUse = std::move(backend);
    PopupMenuBackend *inUse = m_backendInUse.get();
    const quint64 generation = ++m_shownGeneration;
    QPointer<PopupMenu> self(this);
    const auto mine = [self, inUse, generation] {
        return self && self->m_backendInUse.get() == inUse && self->m_shownGeneration == generation;
    };
    PopupMenuBackend::Listener listener;
    listener.chosen = [self, mine](int id) {
        if (!mine())
            return;
        QPointer<QQuickItem> item = self->m_shownItems.value(id);
        if (item && item->isEnabled())
            triggerEntry(item, self->m_menu);
    };
    listener.hiding = [self, mine] {
        if (mine())
            self->hideOwn();
    };
    listener.closed = [self, mine] {
        if (mine())
            self->closeOwn(false);
    };
    inUse->show(request, std::move(listener));
}

void PopupMenu::hideOwn()
{
    const QList<QPointer<QObject>> menus = m_shownMenus;
    for (const QPointer<QObject> &menu : menus)
        emitMenuSignal(menu, "aboutToHide");
}

void PopupMenu::closeOwn(bool dismiss)
{
    // Whatever the system sends for this menu later is dropped, and a close() or popup() from
    // a handler of the signals below finds no menu open.
    ++m_shownGeneration;
    // The backend may be the caller: it goes when the call has returned to the event loop
    std::shared_ptr<PopupMenuBackend> done = std::move(m_backendInUse);
    QMetaObject::invokeMethod(this, [done] { }, Qt::QueuedConnection);
    const QList<QPointer<QObject>> menus = std::exchange(m_shownMenus, {});
    m_shownItems.clear();
    if (dismiss) {
        done->hide();
        for (const QPointer<QObject> &menu : menus)
            emitMenuSignal(menu, "aboutToHide");
    }
    for (const QPointer<QObject> &menu : menus)
        emitMenuSignal(menu, "closed");
}

// The own backend's menu goes as after a dismissal by the user. Qt's menus, its own native
// one included (on macOS the NSMenu's cancelTracking, Qt 6.11.3 QCocoaMenu::dismiss), close
// through the Menu's close().
void PopupMenu::close()
{
    if (m_backendInUse)
        closeOwn(true);
    else if (m_menu && m_menu->property("visible").toBool())
        QMetaObject::invokeMethod(m_menu, "close");
}

} // namespace NativeExtras
