// SPDX-License-Identifier: BSD-3-Clause
#include "hostedcontent_p.h"

#include <QGuiApplication>
#include <QHash>
#include <QMetaEnum>
#include <QMetaProperty>
#include <QSurfaceFormat>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace NativeExtras {

namespace {

using ShownItems = QHash<QQuickItem *, QObject *>;
Q_GLOBAL_STATIC(ShownItems, s_shownItems)

// the contents that lie in a window of their own, by that window
using HostedWindows = QHash<QWindow *, HostedContent *>;
Q_GLOBAL_STATIC(HostedWindows, s_hostedWindows)

// The window that was asked to take the keys last, until Qt says which window has them.
// Qt hears of a new focus window when the call has returned to the event loop: two
// containers that close in one handler would both judge by the window that had the keys
// before either closed.
Q_GLOBAL_STATIC(QPointer<QWindow>, s_askedFocus)

QWindow *focusNow()
{
    return *s_askedFocus ? s_askedFocus->data() : QGuiApplication::focusWindow();
}

void giveFocusTo(QWindow *window)
{
    static bool following = false;
    if (!std::exchange(following, true)) {
        QObject::connect(qApp, &QGuiApplication::focusWindowChanged, qApp,
                         [] { s_askedFocus->clear(); });
    }
    *s_askedFocus = window;
    window->requestActivate();
    // a window that is not given them after all is not waited for
    QTimer::singleShot(200, window, [window] {
        if (*s_askedFocus == window)
            s_askedFocus->clear();
    });
}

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
    // the window of a container the app's object lies in is not the app's
    m_base = over;
    for (int depth = 0; depth < 16; ++depth) {
        const HostedContent *below = s_hostedWindows->value(m_base);
        if (!below)
            break;
        m_base = below->m_base;
    }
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
        // A window that goes with the keys gives them on first: hidden with them, no window
        // would have them. (returnFocus() has done that, unless it found another window
        // with the keys that has given them to this one since.)
        m_leaving = true;
        if (focusNow() == m_window) {
            if (QWindow *target = focusTarget())
                giveFocusTo(target);
        }
        s_hostedWindows->remove(m_window);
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
    // What has the keys now, the window of a container below this one or the app's: a
    // window that shows may get them before takeFocus() is called
    m_formerFocusWindow = focusNow();
    m_window = new QQuickWindow;
    s_hostedWindows->insert(m_window, this);
    // for an app's tests, which look for the window among the application's
    m_window->setObjectName(QStringLiteral("nativeExtrasHostedContent"));
    QSurfaceFormat format = m_window->format();
    format.setAlphaBufferSize(8);
    m_window->setFormat(format);
    m_window->setColor(Qt::transparent);
    m_window->setProperty("_nativeextras_hosted", true);
    // Between the window and the app's item: it carries the scale a container shows the
    // window at (setShown), so that the item's own scale, and a binding on it, stay the app's
    auto *scaled = new QQuickItem(m_window->contentItem());
    scaled->setTransformOrigin(QQuickItem::TopLeft);
    m_holder = scaled;
    // as in moveInto(); and from the window, whose content item follows it only once it is
    // shown
    connect(scaled, &QQuickItem::widthChanged, this, &HostedContent::fill);
    connect(scaled, &QQuickItem::heightChanged, this, &HostedContent::fill);
    connect(m_window, &QWindow::widthChanged, this, &HostedContent::layOut);
    connect(m_window, &QWindow::heightChanged, this, &HostedContent::layOut);
    m_window->resize(qRound(width), qRound(implicitHeight()));
    layOut();
    take();
    // What the item asks for now that it is shown at its width: a hidden control leaves
    // out what it counts only while it shows (Qt Quick Controls: a header, a footer).
    m_window->resize(m_window->width(), qRound(implicitHeight()));
    layOut();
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
    m_item->setSize(m_holder->size());
}

// In a window of its own: what the item lies in has the window's size divided by the scale.
// The size a container said the window is getting counts until the window has it: Qt hears
// of a window's new size when the call has returned to the event loop.
void HostedContent::layOut()
{
    if (!m_window || !m_holder)
        return;
    if (!m_shownSize.isEmpty() && m_window->size() == m_shownSize.toSize())
        m_shownSize = QSizeF();
    const QSizeF size = m_shownSize.isEmpty() ? QSizeF(m_window->size()) : m_shownSize;
    m_holder->setScale(m_scale);
    m_holder->setSize(size / m_scale);
}

void HostedContent::setShown(QSizeF size, qreal scale)
{
    if (!m_window || size.isEmpty() || scale <= 0)
        return;
    m_shownSize = size;
    m_scale = scale;
    layOut();
}

namespace {

bool flicksSidewaysOnly(const QQuickItem *flickable)
{
    const QMetaObject *meta = flickable->metaObject();
    const QMetaProperty direction = meta->property(meta->indexOfProperty("flickableDirection"));
    const char *key = direction.enumerator().valueToKey(direction.read(flickable).toInt());
    return key && qstrcmp(key, "HorizontalFlick") == 0;
}

// What of `item` and of what it holds scrolls vertically at `point` (in the item's
// coordinates). Not by QQuickItem::childAt(), which takes the last child at the point
// whatever lies over what: a Page or a Pane of Qt Quick Controls holds its background
// after its content, a scroll bar lies beside its list as a later sibling, and an item
// without a size holds children that show. So: every child that shows, the topmost first
// (by z, then by its order), down to the first branch in which something scrolls. A
// Flickable counts where the point is in it, and what it holds is looked at only there;
// so does an item that clips.
int scrollIn(const QQuickItem *item, QPointF point, int depth)
{
    if (depth > 64)
        return HostedContent::ScrollsNothing;
    int scroll = HostedContent::ScrollsNothing;
    const bool flickable = item->inherits("QQuickFlickable");
    if ((flickable || item->clip()) && !item->contains(point))
        return scroll;
    // By its class name and its properties: QQuickFlickable has no public header.
    // `interactive` is not asked: a scroller of the app's own may have taken the list's
    // drags from Qt.
    if (flickable && !flicksSidewaysOnly(item)) {
        const bool atBeginning = item->property("atYBeginning").toBool();
        if (!(atBeginning && item->property("atYEnd").toBool())) {
            scroll |= HostedContent::Scrolls;
            if (!atBeginning)
                scroll |= HostedContent::ScrollsBack;
        }
    }
    QList<QQuickItem *> children = item->childItems();
    std::stable_sort(children.begin(), children.end(),
                     [](const QQuickItem *a, const QQuickItem *b) { return a->z() < b->z(); });
    for (auto it = children.crbegin(); it != children.crend(); ++it) {
        const QQuickItem *child = *it;
        if (!child->isVisible())
            continue;
        const int below = scrollIn(child, child->mapFromItem(item, point), depth + 1);
        if (below != HostedContent::ScrollsNothing)
            return scroll | below;
    }
    return scroll;
}

} // namespace

int HostedContent::scrollAt(QPointF position) const
{
    const QQuickItem *item = m_item;
    if (!item || !item->window())
        return ScrollsNothing;
    const QPointF point = item->mapFromScene(position);
    // beside the item nothing of it scrolls, whatever it holds reaches out there
    if (!item->contains(point))
        return ScrollsNothing;
    return scrollIn(item, point, 0);
}

void HostedContent::takeFocus()
{
    if (!m_item)
        return;
    if (m_window) {
        // what has them at this moment counts, unless this window has them already
        QWindow *focus = focusNow();
        if (focus && focus != m_window)
            m_formerFocusWindow = focus;
        giveFocusTo(m_window);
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

// Where the keys go when this window gives them up: to the window that had them before,
// through every window of a container that is on its way out or does not show any more,
// and at last to the app's.
QWindow *HostedContent::focusTarget() const
{
    QWindow *target = m_formerFocusWindow;
    for (int depth = 0; depth < 16 && target; ++depth) {
        const HostedContent *hosted = s_hostedWindows->value(target);
        if (!hosted || (!hosted->m_leaving && target->isVisible()))
            break;
        target = hosted->m_formerFocusWindow;
    }
    if (target && target->isVisible() && target != m_window)
        return target;
    return m_base;
}

void HostedContent::returnFocus()
{
    m_leaving = true;
    if (m_window) {
        // Not from a window that got the focus in the meantime, a second box's say. From
        // none: a container that the system took away has taken the focus with it.
        const QWindow *focus = focusNow();
        if (!focus || focus == m_window) {
            if (QWindow *target = focusTarget())
                giveFocusTo(target);
        }
    } else if (m_formerFocusItem && m_formerFocusItem->window() == m_over) {
        m_formerFocusItem->forceActiveFocus(Qt::PopupFocusReason);
    }
}

} // namespace NativeExtras
