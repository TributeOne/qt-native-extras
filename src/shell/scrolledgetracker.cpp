// SPDX-License-Identifier: BSD-3-Clause
#include "scrolledgetracker_p.h"

#include "shelltab.h"

#include <QVariant>

namespace NativeExtras {

namespace {

// Flickable is not a public C++ class: found by its name, read through its properties
bool isFlickable(const QQuickItem *item)
{
    return item->inherits("QQuickFlickable");
}

QQuickItem *findFlickable(QQuickItem *item, int depth = 0)
{
    if (isFlickable(item))
        return item;
    if (depth >= 8)
        return nullptr;
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children) {
        if (!child->isVisible())
            continue;
        if (QQuickItem *found = findFlickable(child, depth + 1))
            return found;
    }
    return nullptr;
}

} // namespace

ScrollEdgeTracker::ScrollEdgeTracker(ShellTab *tab) : QObject(tab), m_tab(tab)
{
    connect(tab, &ShellTab::insetsChanged, this, &ScrollEdgeTracker::update);
    connect(tab, &QQuickItem::heightChanged, this, &ScrollEdgeTracker::update);
    // the content of a hidden tab is not visible either: look again when the tab is shown
    connect(tab, &QQuickItem::visibleChanged, this, &ScrollEdgeTracker::refresh);
}

void ScrollEdgeTracker::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    refresh();
}

void ScrollEdgeTracker::setPages(QQuickItem *top, QQuickItem *below)
{
    if (top == m_top.page && below == m_below.page)
        return;
    follow(m_top, top);
    follow(m_below, below);
    update();
}

void ScrollEdgeTracker::setTransition(qreal top, bool running)
{
    if (top == m_topX && running == m_running)
        return;
    m_topX = top;
    m_running = running;
    update();
}

void ScrollEdgeTracker::refresh()
{
    follow(m_top, m_top.page);
    follow(m_below, m_below.page);
    update();
}

void ScrollEdgeTracker::follow(Source &source, QQuickItem *page)
{
    for (const QMetaObject::Connection &connection : std::as_const(source.connections))
        disconnect(connection);
    source.connections.clear();
    source.page = page;
    source.flickable = m_active && page ? findFlickable(page) : nullptr;
    if (QQuickItem *flickable = source.flickable) {
        source.connections
                << connect(flickable, SIGNAL(contentYChanged()), this, SLOT(update()))
                << connect(flickable, SIGNAL(originYChanged()), this, SLOT(update()))
                << connect(flickable, SIGNAL(contentHeightChanged()), this, SLOT(update()))
                << connect(flickable, &QQuickItem::heightChanged, this,
                           &ScrollEdgeTracker::update)
                << connect(flickable, &QQuickItem::yChanged, this, &ScrollEdgeTracker::update);
    }
}

// Where the content begins and ends in the tab, against the bars' inner edges. A Flickable
// that does not reach under a bar itself has nothing under it.
ScrollEdgeTracker::Edges ScrollEdgeTracker::edges(const Source &source) const
{
    const QQuickItem *flickable = source.flickable;
    if (!flickable)
        return {};
    const qreal y = flickable->mapToItem(m_tab, QPointF()).y();
    const qreal contentTop = y + flickable->property("originY").toReal()
            - flickable->property("contentY").toReal();
    const qreal contentBottom = contentTop + flickable->property("contentHeight").toReal();
    const qreal topBar = m_tab->topInset();
    const qreal bottomBar = m_tab->height() - m_tab->bottomInset();
    Edges out;
    if (y < topBar)
        out.top = qBound(0.0, topBar - contentTop, limit);
    if (y + flickable->height() > bottomBar)
        out.bottom = qBound(0.0, contentBottom - bottomBar, limit);
    return out;
}

void ScrollEdgeTracker::update()
{
    // a popped page that is gone already leaves the page below
    Edges now = edges(m_top.page ? m_top : m_below);
    if (m_running && m_top.page && m_below.page) {
        // One band serves both pages of a transition: it goes from the page below's
        // state to the top page's as the top page covers it, also under the finger of a
        // back swipe.
        const qreal covered = 1 - qBound(0.0, m_topX, 1.0);
        const Edges below = edges(m_below);
        now.top = below.top + (now.top - below.top) * covered;
        now.bottom = below.bottom + (now.bottom - below.bottom) * covered;
    }
    if (now.top == m_topDistance && now.bottom == m_bottomDistance)
        return;
    m_topDistance = now.top;
    m_bottomDistance = now.bottom;
    emit changed();
}

} // namespace NativeExtras
