// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "shellaccessory.h"
#include "shelltab.h"

#include <QList>
#include <QPointer>
#include <QQmlListProperty>
#include <QQuickItem>
#include <QtQml/qqml.h>

#include <memory>

namespace NativeExtras {

class AppShellAttached;
class ShellBackend;

// The shell of an app: a tab bar, a navigation bar per tab, a search tab and an accessory
// bar above the tab bar, described in QML and shown by one of two backends:
//
// - Native: the system's own bars over the Qt content (iOS 26 or later: UITabBarController
//   with a UINavigationBar per tab, UISearchTab and a bottom accessory, see docs/shell.md);
// - QtQuick: plain Qt Quick Controls (TabBar, ToolBar, TextField) in the default style.
//
//     AppShell {
//         anchors.fill: parent
//         ShellTab {
//             title: qsTr("Home")
//             icon.name: "house"
//             PageNavigator { initialPage: homePage }
//         }
//         ShellTab { title: qsTr("Search"); role: ShellTab.Search }
//         accessory: ShellAccessory { title: "..."; onTapped: ... }
//     }
//
// The tabs are the ShellTab children in their order. The content of every tab fills the
// whole shell and the bars lie over it; `topInset` and `bottomInset` (also per tab, and as
// attached properties AppShell.topInset and AppShell.bottomInset of any item inside a tab)
// say how much of it they cover, so that a page can give its list those margins and let
// the content scroll under the bars. The insets come and change after a page's first
// layout; a list that rests at its top or at its end is kept there when its margins
// change (ScrollEdgeTracker). The shell is meant to fill its window, and the window to
// extend under the system's bars (Qt.ExpandedClientAreaHint).
class AppShell : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    QML_ATTACHED(NativeExtras::AppShellAttached)
    // the backend asked for; Automatic is Native where it is available
    Q_PROPERTY(Backend backend READ backend WRITE setBackend NOTIFY backendChanged FINAL)
    // the backend in use: Native or QtQuick
    Q_PROPERTY(Backend activeBackend READ activeBackend NOTIFY activeBackendChanged FINAL)
    Q_PROPERTY(bool nativeAvailable READ nativeAvailable CONSTANT FINAL)
    Q_PROPERTY(QQmlListProperty<NativeExtras::ShellTab> tabs READ tabs NOTIFY tabsChanged FINAL)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged
                       FINAL)
    Q_PROPERTY(NativeExtras::ShellAccessory *accessory READ accessory WRITE setAccessory NOTIFY
                       accessoryChanged FINAL)
    // what the bars cover of the current tab, in logical pixels from the shell's edges
    Q_PROPERTY(qreal topInset READ topInset NOTIFY insetsChanged FINAL)
    Q_PROPERTY(qreal bottomInset READ bottomInset NOTIFY insetsChanged FINAL)
    // How content that scrolls under the bars is treated there, so that the bars stay
    // readable. Only the native backend has the effect (its bars are transparent): the
    // system's own scroll edge effect on iOS 27 or later, one drawn by Qt Quick on iOS 26.
    // The Qt Quick backend's bars are opaque.
    Q_PROPERTY(ScrollEdgeEffect scrollEdgeEffect READ scrollEdgeEffect WRITE setScrollEdgeEffect
                       NOTIFY scrollEdgeEffectChanged FINAL)

public:
    enum Backend { Automatic, Native, QtQuick };
    Q_ENUM(Backend)
    // The looks of the system's scroll edge effect (UIScrollEdgeEffect.Style on iOS 27):
    // - SoftEdgeEffect: the content is blurred and faded towards the screen edge;
    // - HardEdgeEffect: the bars stand on a surface of their own with a uniform blur and a
    //   dividing line at its inner edge;
    // - AutomaticEdgeEffect: the one the running system's own apps show (soft on iOS 26,
    //   hard on iOS 27 or later);
    // - NoEdgeEffect: content under the bars stays as it is.
    // The effect under the bottom bars is the soft one in every case but NoEdgeEffect.
    enum ScrollEdgeEffect { AutomaticEdgeEffect, SoftEdgeEffect, HardEdgeEffect, NoEdgeEffect };
    Q_ENUM(ScrollEdgeEffect)

    explicit AppShell(QQuickItem *parent = nullptr);
    ~AppShell() override;

    Backend backend() const { return m_backend; }
    void setBackend(Backend backend);
    Backend activeBackend() const { return m_activeBackend; }
    bool nativeAvailable() const;
    QQmlListProperty<ShellTab> tabs();
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    ShellAccessory *accessory() const { return m_accessory; }
    void setAccessory(ShellAccessory *accessory);
    qreal topInset() const;
    qreal bottomInset() const;
    ScrollEdgeEffect scrollEdgeEffect() const { return m_scrollEdgeEffect; }
    void setScrollEdgeEffect(ScrollEdgeEffect effect);

    static AppShellAttached *qmlAttachedProperties(QObject *object);

signals:
    void backendChanged();
    void activeBackendChanged();
    void tabsChanged();
    void currentIndexChanged();
    void accessoryChanged();
    void insetsChanged();
    void scrollEdgeEffectChanged();

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    friend class ShellTab;
    friend class ShellBackend;
    friend class TestShellBackend; // tests/auto/testshellbackend.h; not part of the library

    void updateTabs();
    void layoutTabs();
    void updateBackend();
    void useBackend(std::unique_ptr<ShellBackend> backend, Backend kind);
    // everything a backend shows, after its creation or a change of the tab list
    void sendAll();
    int indexOf(const ShellTab *tab) const { return m_tabs.indexOf(const_cast<ShellTab *>(tab)); }

    // from the tabs
    void tabChanged(ShellTab *tab);
    void tabPagesChanged(ShellTab *tab);
    void tabTransitionChanged(ShellTab *tab, qreal top, qreal below, int routes, bool running);
    void tabScrollEdgesChanged(ShellTab *tab);
    // the tabs follow their pages' scrolling only for a backend with the effect
    void updateScrollEdges();
    // the effect drawn by the shell (ShellBackend::ScrollEdgeEffect::Drawn)
    void updateEdgeBlur();
    // from the backend
    void setInsets(int tab, qreal top, qreal bottom);

    Backend m_backend = Automatic;
    Backend m_activeBackend = QtQuick;
    std::unique_ptr<ShellBackend> m_shellBackend;
    bool m_backendFixed = false; // set by a test, updateBackend leaves it alone
    QList<ShellTab *> m_tabs;
    int m_currentIndex = 0;
    QPointer<ShellAccessory> m_accessory;
    ScrollEdgeEffect m_scrollEdgeEffect = AutomaticEdgeEffect;
    QQuickItem *m_edgeBlur = nullptr; // ScrollEdgeBlur.qml, only while it is needed
    bool m_complete = false;
    bool m_updatingTabs = false;
};

// AppShell.topInset and AppShell.bottomInset of an item: the insets of the ShellTab the
// item lies in (of the shell if it lies in none), 0 outside a shell. A page binds its list's
// margins to them without knowing the shell's id.
class AppShellAttached : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(qreal topInset READ topInset NOTIFY insetsChanged FINAL)
    Q_PROPERTY(qreal bottomInset READ bottomInset NOTIFY insetsChanged FINAL)

public:
    explicit AppShellAttached(QObject *parent = nullptr);

    qreal topInset() const { return m_topInset; }
    qreal bottomInset() const { return m_bottomInset; }

signals:
    void insetsChanged();

private:
    void resolve();
    void update();

    QQuickItem *m_item = nullptr;
    QList<QMetaObject::Connection> m_connections;
    QPointer<ShellTab> m_tab;
    QPointer<AppShell> m_shell;
    qreal m_topInset = 0;
    qreal m_bottomInset = 0;
};

} // namespace NativeExtras
