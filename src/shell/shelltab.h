// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "shellicon.h"

#include <QList>
#include <QPointer>
#include <QQuickItem>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

class AppShell;
class NavigationBarAttached;
class PageNavigator;
class ScrollEdgeTracker;
class ShellAction;

// One tab of an AppShell: its entry in the tab bar and its content. The content are the
// tab's child items; the shell sizes the tab to itself and shows only the current one.
//
// A PageNavigator among the children is the tab's page stack (it is sized to the tab): the
// tab's navigation bar follows it, i.e. shows the title and the actions of its top page
// (NavigationBar attached properties), a back button above the first page, and with the
// native backend moves its titles with the pages during a push, pop or back swipe. A tap on
// the back button pops the navigator. Without a navigator the bar shows the tab's title.
//
// role Search makes the tab the shell's search tab: selecting it brings up a search field
// (the system's with the native backend), whose text is `searchText`.
class ShellTab : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_MOC_INCLUDE("pagenavigator.h")
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged FINAL)
    Q_PROPERTY(NativeExtras::ShellIcon *icon READ icon NOTIFY iconChanged FINAL)
    Q_PROPERTY(Role role READ role WRITE setRole NOTIFY roleChanged FINAL)
    // the search field's text while this tab has role Search, live; "" when the search ends
    Q_PROPERTY(QString searchText READ searchText NOTIFY searchTextChanged FINAL)
    // the page stack the navigation bar follows: the first PageNavigator child unless set
    Q_PROPERTY(NativeExtras::PageNavigator *navigator READ navigator WRITE setNavigator NOTIFY
                       navigatorChanged FINAL)
    // how much of this tab the bars cover at the top and at the bottom (see AppShell)
    Q_PROPERTY(qreal topInset READ topInset NOTIFY insetsChanged FINAL)
    Q_PROPERTY(qreal bottomInset READ bottomInset NOTIFY insetsChanged FINAL)

public:
    enum Role { Standard, Search };
    Q_ENUM(Role)

    explicit ShellTab(QQuickItem *parent = nullptr);
    ~ShellTab() override;

    QString title() const { return m_title; }
    void setTitle(const QString &title);
    ShellIcon *icon() const { return m_icon; }
    Role role() const { return m_role; }
    void setRole(Role role);
    QString searchText() const { return m_searchText; }
    PageNavigator *navigator() const;
    void setNavigator(PageNavigator *navigator);
    qreal topInset() const { return m_topInset; }
    qreal bottomInset() const { return m_bottomInset; }

signals:
    void titleChanged();
    void iconChanged(); // the icon's name or source changed
    void roleChanged();
    void searchTextChanged();
    void navigatorChanged();
    void insetsChanged();

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    friend class AppShell;
    friend class NavigationBar;
    friend class ShellBackend;

    // One entry of the tab's navigation bar: the page it stands for (the tab itself without
    // a navigator) and what the bar shows for it.
    struct BarPage
    {
        QQuickItem *item = nullptr;
        QString title;
        QList<ShellAction *> trailingActions;
    };
    // the bar's entries for the navigator's present pages, first page first; never empty
    QList<BarPage> barPages() const;

    PageNavigator *childNavigator(const QQuickItem *except) const;
    void attachNavigator(PageNavigator *navigator);
    void syncPages();
    // follows the NavigationBar object of a page of this tab
    void followBar(NavigationBarAttached *bar);
    // A NavigationBar object was created for `page`. If that is a page some tab has taken
    // over already, i.e. the page sets its first NavigationBar property after its push, the
    // tab follows the object from now on.
    static void barCreated(QObject *page, NavigationBarAttached *bar);
    void barContentChanged();
    void notifyTabChanged();
    // the bar's back button: pops the navigator, after a running back swipe has ended
    void requestBack();
    void gesturePopped();
    void gestureChanged();
    void setSearchText(const QString &text);
    void setInsets(qreal top, qreal bottom);
    // the item whose scrolling the scroll edge effect follows at rest: the navigator's top
    // page, the tab's own content without one
    QQuickItem *scrollEdgePage();

    QString m_title;
    ShellIcon *m_icon;
    Role m_role = Standard;
    QString m_searchText;
    QPointer<PageNavigator> m_navigator;
    bool m_navigatorSet = false; // by the app, not found among the children
    QPointer<AppShell> m_shell;
    // the navigator's pages as last seen and their NavigationBar objects being followed
    QList<QPointer<QQuickItem>> m_pages;
    QList<QPointer<NavigationBarAttached>> m_bars;
    // taps on the bar's back button during a back swipe, waiting for its end
    int m_pendingBacks = 0;
    qreal m_topInset = 0;
    qreal m_bottomInset = 0;
    bool m_insetsReported = false; // by the backend for this very tab
    ScrollEdgeTracker *m_scrollEdges;
};

} // namespace NativeExtras
