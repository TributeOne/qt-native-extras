// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QtQmlIntegration/qqmlintegration.h>

namespace NativeExtras {

// Opens a Menu of Qt Quick Controls as the system's menu (NSMenu on macOS) or as the Menu
// itself, in the app's style. The entries are the Menu's own: they are read each time it
// opens, after its aboutToShow.
class PopupMenu : public QObject
{
    Q_OBJECT
    QML_ELEMENT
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

    explicit PopupMenu(QObject *parent = nullptr) : QObject(parent) { }

    QObject *menu() const { return m_menu; }
    void setMenu(QObject *menu);
    Backend backend() const { return m_backend; }
    void setBackend(Backend backend);
    Backend activeBackend() const;
    static bool nativeAvailable();

    // Opens the menu below `item` (or at the mouse without one), as Menu.popup(item, 0,
    // item.height) does: the menu's place does not follow the item while it is open.
    Q_INVOKABLE void popup(QQuickItem *item = nullptr);

signals:
    void menuChanged();
    void backendChanged();
    void activeBackendChanged();

private:
    QPointer<QObject> m_menu;
    Backend m_backend = Automatic;
    // the menu's popupType before this object first changed it: the QtQuick backend's
    int m_quickPopupType = -1;
};

} // namespace NativeExtras
