// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class QQmlEngine;

namespace NativeExtras {

class PopupMenuBackend;

// PopupMenu's attached properties of a MenuItem
class PopupMenuAttached : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    // the system's menu shows the entry as one that destroys something (red on iOS); no effect
    // on macOS and with the QtQuick backend
    Q_PROPERTY(bool destructive READ isDestructive WRITE setDestructive NOTIFY destructiveChanged
                       FINAL)

public:
    explicit PopupMenuAttached(QObject *parent) : QObject(parent) { }

    bool isDestructive() const { return m_destructive; }
    void setDestructive(bool destructive);

signals:
    void destructiveChanged();

private:
    bool m_destructive = false;
};

// Opens a Menu of Qt Quick Controls as the system's menu (NSMenu on macOS) or as the Menu
// itself, in the app's style. The entries are the Menu's own: they are read each time it
// opens, after its aboutToShow.
class PopupMenu : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_ATTACHED(NativeExtras::PopupMenuAttached)
    // a Menu of QtQuick.Controls (QQuickMenu, whose header is private to Qt)
    Q_PROPERTY(QObject *menu READ menu WRITE setMenu NOTIFY menuChanged FINAL)
    // the backend asked for; Automatic is Native where it is available
    Q_PROPERTY(Backend backend READ backend WRITE setBackend NOTIFY backendChanged FINAL)
    // the backend the next popup() uses: Native or QtQuick
    Q_PROPERTY(Backend activeBackend READ activeBackend NOTIFY activeBackendChanged FINAL)
    Q_PROPERTY(bool nativeAvailable READ nativeAvailable CONSTANT FINAL)

public:
    enum Backend { Automatic, Native, QtQuick };
    Q_ENUM(Backend)

    explicit PopupMenu(QObject *parent = nullptr);
    ~PopupMenu() override;

    QObject *menu() const { return m_menu; }
    void setMenu(QObject *menu);
    Backend backend() const { return m_backend; }
    void setBackend(Backend backend);
    Backend activeBackend() const;
    static bool nativeAvailable();

    static PopupMenuAttached *qmlAttachedProperties(QObject *object)
    {
        return new PopupMenuAttached(object);
    }

    // Opens the menu below `item` (or at the mouse without one), as Menu.popup(item, 0,
    // item.height) does: the menu's place does not follow the item while it is open.
    Q_INVOKABLE void popup(QQuickItem *item = nullptr);
    // Closes the open menu, as a dismissal by the user does: the Menu hears aboutToHide and
    // closed, nothing is triggered, and a choice the system sends afterwards is dropped.
    // Without an open menu it does nothing.
    Q_INVOKABLE void close();

signals:
    void menuChanged();
    void backendChanged();
    void activeBackendChanged();

private:
    friend class TestPopupMenuBackend; // tests/auto/testpopupmenubackend.h; not part of the library

    void popupQt(QQmlEngine *engine, QQuickItem *item, bool native);
    Q_SLOT void hideHiddenQtNativeItems();
    void popupOwn(QQuickItem *anchor, std::unique_ptr<PopupMenuBackend> backend);
    void hideOwn();
    // with `dismiss`, the backend's menu is taken away and the Menu hears aboutToHide first
    void closeOwn(bool dismiss);

    QPointer<QObject> m_menu;
    Backend m_backend = Automatic;
    // the menu's popupType before this object first changed it: the QtQuick backend's
    int m_quickPopupType = -1;
    std::unique_ptr<PopupMenuBackend> m_backendInUse; // while the system's menu is open
    // counts the menus of the own backends: a call for an earlier one is dropped
    quint64 m_shownGeneration = 0;
    QList<QPointer<QObject>> m_shownMenus; // the open one's Menu and sub-Menus
    QList<QPointer<QQuickItem>> m_shownItems; // the open one's entries, by their ids
    std::unique_ptr<PopupMenuBackend> m_testBackend; // used by the next popup() instead
    // to the Menu's aboutToShow while Qt's own native menu is asked for
    QMetaObject::Connection m_qtNativeShow;
};

} // namespace NativeExtras
