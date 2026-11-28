// SPDX-License-Identifier: BSD-3-Clause
#include "scrolledgetracker_p.h"

#include "shelltab.h"

#include <QVariant>

#include <algorithm>

namespace NativeExtras {

namespace {

// Flickable is not a public C++ class: found by its name, read through its properties
bool isFlickable(const QQuickItem *item)
{
    return item->inherits("QQuickFlickable");
}

qreal read(const QQuickItem *flickable, const char *property)
{
    return flickable->property(property).toReal();
}

// half a logical pixel: a position that was computed from the same numbers
bool near(qreal a, qreal b)
{
    return qAbs(a - b) < 0.5;
}

// The item itself or the first Flickable among its descendants that is not hidden. Inside
// a hidden item (a tab that is not shown, a covered page) nothing is visible and nothing
// can be told apart, so every child counts there; refresh() looks again when the tab is
// shown.
QQuickItem *findFlickable(QQuickItem *item, int depth = 0)
{
    if (isFlickable(item))
        return item;
    if (depth >= 8)
        return nullptr;
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children) {
        if (!child->isVisible() && item->isVisible())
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
    for (Rest &rest : m_stack)
        followRest(rest);
    update();
}

void ScrollEdgeTracker::setStack(const QList<QQuickItem *> &pages)
{
    QList<Rest> stack;
    for (QQuickItem *page : pages) {
        if (!page)
            continue;
        Rest rest;
        rest.page = page;
        // a page that stays keeps what is known of it
        for (const Rest &old : std::as_const(m_stack)) {
            if (old.page == page)
                rest = old;
        }
        stack.append(rest);
    }
    for (const Rest &old : std::as_const(m_stack)) {
        const bool kept = std::any_of(stack.cbegin(), stack.cend(), [&](const Rest &rest) {
            return rest.flickable == old.flickable;
        });
        if (old.flickable && !kept)
            disconnect(old.flickable, nullptr, this, SLOT(marginsChanged()));
    }
    m_stack = stack;
    for (Rest &rest : m_stack)
        followRest(rest);
}

void ScrollEdgeTracker::followRest(Rest &rest)
{
    QQuickItem *flickable = rest.page ? findFlickable(rest.page) : nullptr;
    if (flickable == rest.flickable)
        return;
    if (rest.flickable)
        disconnect(rest.flickable, nullptr, this, SLOT(marginsChanged()));
    rest.flickable = flickable;
    if (!flickable)
        return;
    connect(flickable, SIGNAL(topMarginChanged()), this, SLOT(marginsChanged()));
    connect(flickable, SIGNAL(bottomMarginChanged()), this, SLOT(marginsChanged()));
    // A page is created first and put into its tab afterwards, where it learns the insets:
    // by the time the shell sees it, its top margin has grown from nothing already. So a
    // list that is seen for the first time counts as last seen without margins, and one
    // that rests where its top would be without a top margin is moved to its top.
    rest.topMargin = 0;
    rest.bottomMargin = read(flickable, "bottomMargin");
    keepAtRest(rest);
}

void ScrollEdgeTracker::marginsChanged()
{
    for (Rest &rest : m_stack) {
        if (rest.flickable == sender())
            keepAtRest(rest);
    }
}

// The margins of `rest` are not the ones it was last seen with: a list that rested at its
// top with the old ones goes to its top with the new ones, likewise at its end. A list
// anywhere else was scrolled there and keeps its place, and a list that is moving belongs
// to the finger or to its own animation. Flickable itself brings a list back in range when
// a margin shrinks, and BouncingScroller keeps the place relative to the content's start;
// both have happened already when this runs, and then there is nothing left to do.
void ScrollEdgeTracker::keepAtRest(Rest &rest)
{
    const QQuickItem *flickable = rest.flickable;
    const qreal oldTop = rest.topMargin;
    const qreal oldBottom = rest.bottomMargin;
    rest.topMargin = read(flickable, "topMargin");
    rest.bottomMargin = read(flickable, "bottomMargin");
    if (flickable->property("moving").toBool() || flickable->property("dragging").toBool())
        return;
    const qreal y = read(flickable, "contentY");
    const qreal origin = read(flickable, "originY");
    const qreal extent = origin + read(flickable, "contentHeight") - flickable->height();
    const qreal oldStart = origin - oldTop;
    const qreal oldEnd = extent + oldBottom;
    const qreal start = origin - rest.topMargin;
    qreal target;
    if (near(y, oldStart))
        target = start;
    else if (oldEnd > oldStart && near(y, oldEnd))
        target = qMax(start, extent + rest.bottomMargin);
    else
        return;
    if (!near(y, target))
        rest.flickable->setProperty("contentY", target);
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
