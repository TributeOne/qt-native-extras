// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what the shell does with the scrolling items (Flickables) of a tab's pages.
//
// - How far the content of the tab's top page lies under the bars. The two distances go
//   to the scroll edge effect (AppShell::scrollEdgeEffect), the system's in a native
//   backend or the one the shell draws (ScrollEdgeBlur.qml), which blurs and fades what is
//   under a bar only while something is. Only while a backend has the effect (setActive).
// - A list that rests at its top or at its end stays there when its margins change, which
//   they do when the bars' insets change (topMargin: AppShell.topInset). Flickable keeps
//   its contentY when a margin grows, so a list at its top would end up with its first
//   rows under the bars: the insets arrive after a page's first layout. For every page of
//   the tab, with every backend (setStack).

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickItem>

namespace NativeExtras {

class ShellTab;

class ScrollEdgeTracker : public QObject
{
    Q_OBJECT

public:
    explicit ScrollEdgeTracker(ShellTab *tab);

    // Inactive (the default) it follows nothing and reports 0.
    void setActive(bool active);
    // The item whose scrolling counts: the tab's top page, a popping one included, and the
    // page below it while a transition shows both. The scrolling item is the page itself
    // if it is a Flickable, else the first visible Flickable among its descendants.
    void setPages(QQuickItem *top, QQuickItem *below);
    // All pages of the tab, the covered ones too (the tab itself without a navigator):
    // their scrolling items are kept at rest at their ends when their margins change.
    void setStack(const QList<QQuickItem *> &pages);
    // x of the top page as a fraction of the width and whether a transition or back swipe
    // runs (PageNavigator::transitionChanged)
    void setTransition(qreal top, bool running);
    // looks for the scrolling items again, after the pages' children changed
    void refresh();

    // How far content reaches under the top bars and under the bottom bars, in logical
    // pixels, at most `limit` each: beyond it the effect does not change, and no change is
    // reported while a long list scrolls. 0 when nothing scrolls under that edge.
    static constexpr qreal limit = 64;
    qreal top() const { return m_topDistance; }
    qreal bottom() const { return m_bottomDistance; }

signals:
    void changed();

private slots:
    void update();
    void marginsChanged();

private:
    struct Edges
    {
        qreal top = 0;
        qreal bottom = 0;
    };
    struct Source
    {
        QPointer<QQuickItem> page;
        QPointer<QQuickItem> flickable;
        QList<QMetaObject::Connection> connections;
    };

    // a page's scrolling item and the margins it was last seen with
    struct Rest
    {
        QPointer<QQuickItem> page;
        QPointer<QQuickItem> flickable;
        qreal topMargin = 0;
        qreal bottomMargin = 0;
    };

    void follow(Source &source, QQuickItem *page);
    Edges edges(const Source &source) const;
    void followRest(Rest &rest);
    void keepAtRest(Rest &rest);

    ShellTab *m_tab;
    bool m_active = false;
    Source m_top;
    Source m_below;
    QList<Rest> m_stack;
    qreal m_topX = 0;
    bool m_running = false;
    qreal m_topDistance = 0;
    qreal m_bottomDistance = 0;
};

} // namespace NativeExtras
