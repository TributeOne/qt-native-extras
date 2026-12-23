// SPDX-License-Identifier: BSD-3-Clause
#include "hostedcontent_p.h"

#include <QGuiApplication>
#include <QHash>
#include <QSurfaceFormat>

namespace NativeExtras {

namespace {

using ShownItems = QHash<QQuickItem *, QObject *>;
Q_GLOBAL_STATIC(ShownItems, s_shownItems)

} // namespace

QObject *HostedItems::holderOf(QQuickItem *item)
{
    return s_shownItems->value(item);
}

void HostedItems::add(QQuickItem *item, QObject *holder)
{
    s_shownItems->insert(item, holder);
}

void HostedItems::remove(QQuickItem *item, QObject *holder)
{
    if (item && s_shownItems->value(item) == holder)
        s_shownItems->remove(item);
    else
        s_shownItems->removeIf([holder](ShownItems::iterator it) { return it.value() == holder; });
}

HostedContent::HostedContent(QQuickItem *item, QQuickWindow *over, QObject *parent)
    : QObject(parent), m_item(item), m_over(over)
{
    // after the item's own destructor: it has left its parent by then
    connect(item, &QObject::destroyed, this, &HostedContent::itemDestroyed);
}

HostedContent::~HostedContent()
{
    QQuickItem *item = m_item;
    // not an item the app moved elsewhere in the meantime; without its holder (the window
    // it was shown over is gone) it has no parent
    if (item && m_taken && item->parentItem() == m_holder) {
        disconnect(item, nullptr, this, nullptr);
        // Before it goes back: takeFocus() left it with `focus`, and an item that comes into
        // a focus scope with it becomes that scope's focus item where the scope has none. A
        // hidden form would have the keys of the window it came back to.
        item->setFocus(m_formerFocus);
        item->setParentItem(m_formerParent);
        if (m_formerParent && m_formerNext && m_formerNext->parentItem() == m_formerParent)
            item->stackBefore(m_formerNext);

        QBindable<qreal> bindables[4] = { item->bindableX(), item->bindableY(),
                                          item->bindableWidth(), item->bindableHeight() };
        const qreal values[4] = { m_formerPosition.x(), m_formerPosition.y(),
                                  m_formerSize.width(), m_formerSize.height() };
        for (int i = 0; i < 4; ++i) {
            if (!m_formerBindings[i].isNull())
                bindables[i].setBinding(m_formerBindings[i]);
            else if (i == 2 && m_formerImplicitWidth)
                item->resetWidth();
            else if (i == 3 && m_formerImplicitHeight)
                item->resetHeight();
            else
                bindables[i].setValue(values[i]);
        }
    }
    if (m_window) {
        m_window->hide();
        m_window->deleteLater();
    }
    // after its child: deferred deletions run in their order
    if (m_host)
        m_host->deleteLater();
}

qreal HostedContent::implicitHeight() const
{
    return m_item ? qMax(1.0, m_item->implicitHeight()) : 1.0;
}

void HostedContent::moveInto(QQuickItem *holder)
{
    if (!m_item || m_holder)
        return;
    m_holder = holder;
    // The rule before the first size is given. (Connected after it, a size that is right
    // at once never reaches the item: one shown a second time kept the height it asked for
    // while it was hidden.)
    connect(holder, &QQuickItem::widthChanged, this, &HostedContent::fill);
    connect(holder, &QQuickItem::heightChanged, this, &HostedContent::fill);
    take();
}

QQuickWindow *HostedContent::moveIntoWindow(qreal width)
{
    if (!m_item || m_holder)
        return m_window;
    m_window = new QQuickWindow;
    // for an app's tests, which look for the window among the application's
    m_window->setObjectName(QStringLiteral("nativeExtrasHostedContent"));
    QSurfaceFormat format = m_window->format();
    format.setAlphaBufferSize(8);
    m_window->setFormat(format);
    m_window->setColor(Qt::transparent);
    m_window->setProperty("_nativeextras_hosted", true);
    m_holder = m_window->contentItem();
    // as in moveInto(); from the window, whose content item follows it only once it is shown
    connect(m_window, &QWindow::widthChanged, this, &HostedContent::fill);
    connect(m_window, &QWindow::heightChanged, this, &HostedContent::fill);
    m_window->resize(qRound(width), qRound(implicitHeight()));
    take();
    // What the item asks for now that it is shown at its width: a hidden control leaves
    // out what it counts only while it shows (Qt Quick Controls: a header, a footer).
    m_window->resize(m_window->width(), qRound(implicitHeight()));
    return m_window;
}

void HostedContent::take()
{
    QQuickItem *item = m_item;
    m_formerParent = item->parentItem();
    if (m_formerParent) {
        const QList<QQuickItem *> siblings = m_formerParent->childItems();
        m_formerNext = siblings.value(siblings.indexOf(item) + 1);
    }
    m_formerFocus = item->hasFocus();
    m_formerPosition = item->position();
    m_formerSize = item->size();
    m_formerBindings[0] = item->bindableX().takeBinding();
    m_formerBindings[1] = item->bindableY().takeBinding();
    m_formerBindings[2] = item->bindableWidth().takeBinding();
    m_formerBindings[3] = item->bindableHeight().takeBinding();
    m_formerImplicitWidth = m_formerBindings[2].isNull()
            && qFuzzyCompare(item->width() + 1, item->implicitWidth() + 1);
    m_formerImplicitHeight = m_formerBindings[3].isNull()
            && qFuzzyCompare(item->height() + 1, item->implicitHeight() + 1);

    m_taken = true;
    item->setParentItem(m_holder);
    item->setPosition(QPointF(0, 0));
    fill();
    settle();
    connect(item, &QQuickItem::implicitHeightChanged, this,
            &HostedContent::implicitHeightChanged);
}

// Lays the item out now, at the width it has got. Layouts and positioners, and controls
// that count what they hold, say what they ask for only when they are polished, a frame
// later: the container would take a height that is not the item's yet, and another one or
// two right after it. A change may ask for another: a few rounds, while the height moves.
static void polish(QQuickItem *item)
{
    // what an item holds before the item
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children)
        polish(child);
    item->ensurePolished();
}

void HostedContent::settle()
{
    for (int round = 0; round < 3 && m_item; ++round) {
        const qreal before = m_item->implicitHeight();
        polish(m_item);
        if (round > 0 && qFuzzyCompare(m_item->implicitHeight() + 1, before + 1))
            break;
    }
}

void HostedContent::fill()
{
    // not before the item's own place and size are noted
    if (!m_item || !m_holder || !m_taken)
        return;
    m_item->setSize(m_window ? QSizeF(m_window->size()) : m_holder->size());
}

void HostedContent::takeFocus()
{
    if (!m_item)
        return;
    if (m_window) {
        m_window->requestActivate();
    } else if (m_over) {
        QQuickItem *focusItem = m_over->activeFocusItem();
        // not the window's own item, which has it when no item has, nor one that came along
        if (focusItem != m_over->contentItem() && !m_item->isAncestorOf(focusItem)
            && focusItem != m_item) {
            m_formerFocusItem = focusItem;
        }
    }
    m_item->forceActiveFocus(Qt::PopupFocusReason);
}

void HostedContent::returnFocus()
{
    if (m_window) {
        // Not from a window that got the focus in the meantime, a second box's say. From
        // none: a container that the system took away has taken the focus with it.
        const QWindow *focus = QGuiApplication::focusWindow();
        if (m_over && (!focus || focus == m_window))
            m_over->requestActivate();
    } else if (m_formerFocusItem && m_formerFocusItem->window() == m_over) {
        m_formerFocusItem->forceActiveFocus(Qt::PopupFocusReason);
    }
}

} // namespace NativeExtras
