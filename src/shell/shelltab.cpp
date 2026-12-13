// SPDX-License-Identifier: BSD-3-Clause
#include "shelltab.h"

#include "appshell.h"
#include "navigationbar.h"
#include "pagenavigator.h"
#include "scrolledgetracker_p.h"

#include <algorithm>

namespace NativeExtras {

namespace {

// every tab there is, for barCreated(); tabs live on the GUI thread
QList<ShellTab *> &allTabs()
{
    static QList<ShellTab *> tabs;
    return tabs;
}

} // namespace

ShellTab::ShellTab(QQuickItem *parent)
    : QQuickItem(parent), m_icon(new ShellIcon(this)), m_scrollEdges(new ScrollEdgeTracker(this))
{
    allTabs().append(this);
    // without a navigator the tab's own content is what scrolls
    m_scrollEdges->setStack({ this });
    connect(m_scrollEdges, &ScrollEdgeTracker::changed, this, [this] {
        if (m_shell)
            m_shell->tabScrollEdgesChanged(this);
    });
    connect(m_icon, &ShellIcon::nameChanged, this, &ShellTab::iconChanged);
    connect(m_icon, &ShellIcon::sourceChanged, this, &ShellTab::iconChanged);
    connect(this, &ShellTab::iconChanged, this, &ShellTab::notifyTabChanged);
}

ShellTab::~ShellTab()
{
    allTabs().removeOne(this);
}

void ShellTab::setTitle(const QString &title)
{
    if (title == m_title)
        return;
    m_title = title;
    emit titleChanged();
    notifyTabChanged();
}

void ShellTab::setRole(Role role)
{
    if (role == m_role)
        return;
    m_role = role;
    if (role != Search)
        setSearchText(QString());
    emit roleChanged();
    notifyTabChanged();
}

PageNavigator *ShellTab::navigator() const
{
    return m_navigator;
}

void ShellTab::setNavigator(PageNavigator *navigator)
{
    m_navigatorSet = navigator != nullptr;
    attachNavigator(navigator ? navigator : childNavigator(nullptr));
}

// the first PageNavigator among the children, `except` left out
PageNavigator *ShellTab::childNavigator(const QQuickItem *except) const
{
    for (QQuickItem *child : childItems()) {
        auto *navigator = qobject_cast<PageNavigator *>(child);
        if (navigator && navigator != except)
            return navigator;
    }
    return nullptr;
}

void ShellTab::attachNavigator(PageNavigator *navigator)
{
    if (navigator == m_navigator)
        return;
    if (m_navigator)
        m_navigator->disconnect(this);
    m_navigator = navigator;
    m_pendingBacks = 0;
    if (navigator) {
        // depth and current item change together on a push or pop; each call is cheap
        connect(navigator, &PageNavigator::depthChanged, this, &ShellTab::syncPages);
        connect(navigator, &PageNavigator::currentItemChanged, this, &ShellTab::syncPages);
        connect(navigator, &PageNavigator::gesturePopped, this, &ShellTab::gesturePopped);
        connect(navigator, &PageNavigator::userGestureInProgressChanged, this,
                &ShellTab::gestureChanged);
        connect(navigator, &PageNavigator::transitionChanged, this,
                [this](qreal top, qreal below, int routes, bool running) {
                    if (!running)
                        m_scrollEdges->setPages(scrollEdgePage(), nullptr);
                    m_scrollEdges->setTransition(top, running);
                    if (m_shell)
                        m_shell->tabTransitionChanged(this, top, below, routes, running);
                });
        connect(navigator, &QObject::destroyed, this, [this] { syncPages(); });
        if (navigator->parentItem() == this)
            navigator->setSize(size());
    }
    emit navigatorChanged();
    syncPages();
}

// The navigator pushed or popped: take over its pages and follow their NavigationBar
// objects. Runs inside the navigator's call, before it reports the transition's first
// values, so the bar already has the new page when those arrive.
void ShellTab::syncPages()
{
    QList<QPointer<QQuickItem>> pages;
    if (m_navigator) {
        for (QQuickItem *page : m_navigator->pages())
            pages.append(page);
    }
    if (pages == m_pages && !pages.isEmpty())
        return;
    // The scroll edge effect follows the top page; during the transition that starts now
    // also the page below it. A popped page is still the top one until it has left.
    QQuickItem *oldTop = m_pages.isEmpty() ? nullptr : m_pages.constLast().data();
    QQuickItem *newTop = pages.isEmpty() ? this : pages.constLast().data();
    if (pages.size() < m_pages.size() && !pages.isEmpty())
        m_scrollEdges->setPages(oldTop, newTop);
    else if (pages.size() > m_pages.size())
        m_scrollEdges->setPages(newTop, oldTop);
    else
        m_scrollEdges->setPages(newTop, nullptr);
    m_pages = pages;
    // every page's list rests at its top when the insets change, the covered ones' too
    QList<QQuickItem *> stack;
    for (const QPointer<QQuickItem> &page : std::as_const(m_pages))
        stack.append(page);
    if (stack.isEmpty())
        stack.append(this);
    m_scrollEdges->setStack(stack);
    for (const QPointer<NavigationBarAttached> &bar : std::as_const(m_bars)) {
        if (bar)
            bar->disconnect(this);
    }
    m_bars.clear();
    // a page without a NavigationBar object yet is followed once it gets one (barCreated)
    for (const QPointer<QQuickItem> &page : std::as_const(m_pages)) {
        if (NavigationBarAttached *bar = NavigationBar::of(page))
            followBar(bar);
    }
    barContentChanged();
}

void ShellTab::followBar(NavigationBarAttached *bar)
{
    connect(bar, &NavigationBarAttached::titleChanged, this, &ShellTab::barContentChanged);
    connect(bar, &NavigationBarAttached::trailingActionsChanged, this,
            &ShellTab::barContentChanged);
    m_bars.append(bar);
}

// The object is created right before its first property is set, so nothing has changed
// yet: following it is enough, the property's change signal comes next.
void ShellTab::barCreated(QObject *page, NavigationBarAttached *bar)
{
    for (ShellTab *tab : std::as_const(allTabs())) {
        const auto &pages = tab->m_pages;
        const bool taken = std::any_of(pages.cbegin(), pages.cend(), [page](const auto &known) {
            return known.data() == page;
        });
        if (taken)
            tab->followBar(bar);
    }
}

void ShellTab::barContentChanged()
{
    if (m_shell)
        m_shell->tabPagesChanged(this);
}

void ShellTab::notifyTabChanged()
{
    if (m_shell)
        m_shell->tabChanged(this);
}

QList<ShellTab::BarPage> ShellTab::barPages() const
{
    QList<BarPage> out;
    for (const QPointer<QQuickItem> &page : m_pages) {
        if (!page)
            continue;
        BarPage entry;
        entry.item = page;
        if (const NavigationBarAttached *bar = NavigationBar::of(page)) {
            entry.title = bar->title();
            entry.trailingActions = bar->trailingActionList();
            entry.trailingActions.removeAll(nullptr);
        }
        if (out.isEmpty() && entry.title.isEmpty())
            entry.title = m_title;
        out.append(entry);
    }
    if (out.isEmpty())
        out.append(BarPage{ const_cast<ShellTab *>(this), m_title, {} });
    return out;
}

// In Flutter's terms the back button belongs to the page, and a page ignores touches while
// a back swipe runs; the shell's button lies outside the page, so its tap waits for the
// swipe's end (gestureChanged) or is answered by the swipe's own pop (gesturePopped).
void ShellTab::requestBack()
{
    if (!m_navigator)
        return;
    if (m_navigator->userGestureInProgress()) {
        ++m_pendingBacks;
        return;
    }
    m_navigator->goBack();
}

void ShellTab::gesturePopped()
{
    if (m_pendingBacks > 0)
        --m_pendingBacks;
}

void ShellTab::gestureChanged()
{
    while (m_pendingBacks > 0 && m_navigator && !m_navigator->userGestureInProgress()) {
        --m_pendingBacks;
        if (!m_navigator->goBack())
            m_pendingBacks = 0;
    }
}

void ShellTab::setSearchText(const QString &text)
{
    if (text == m_searchText)
        return;
    m_searchText = text;
    emit searchTextChanged();
}

void ShellTab::setInsets(qreal top, qreal bottom)
{
    if (top == m_topInset && bottom == m_bottomInset)
        return;
    m_topInset = top;
    m_bottomInset = bottom;
    emit insetsChanged();
}

QQuickItem *ShellTab::scrollEdgePage()
{
    QQuickItem *page = m_navigator ? m_navigator->currentItem() : nullptr;
    return page ? page : this;
}

void ShellTab::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    // content without a navigator: the scrolling item may have come or gone
    if ((change == ItemChildAddedChange || change == ItemChildRemovedChange) && !m_navigator)
        m_scrollEdges->refresh();
    if (m_navigatorSet)
        return;
    if (change == ItemChildAddedChange && !m_navigator) {
        if (auto *navigator = qobject_cast<PageNavigator *>(value.item))
            attachNavigator(navigator);
    } else if (change == ItemChildRemovedChange && value.item == m_navigator) {
        attachNavigator(childNavigator(value.item));
    }
}

void ShellTab::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (m_navigator && m_navigator->parentItem() == this)
        m_navigator->setSize(newGeometry.size());
}

} // namespace NativeExtras
