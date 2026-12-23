// SPDX-License-Identifier: BSD-3-Clause
// accessiblerows.h says what this is for. An item view and the attached Accessible object
// are told by their class names and read through their properties and methods, as a
// Flickable is in the other modules: Qt Quick has no public C++ type for them.
#include "accessiblerows.h"
#include "accessiblerows_p.h"

#include <QAccessible>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QPointer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <QVariant>

#include <utility>

namespace NativeExtras {

namespace AccessibleRows {

namespace {

// after a window has drawn, before its views are looked at: a view that is being scrolled
// draws every frame and is looked at ten times a second
const int rest = 100;

QObject *attachedOf(const QQuickItem *item, const char *className)
{
    // an attached object is made as a child of what it is attached to
    const QObjectList &children = item->children();
    for (QObject *child : children) {
        if (child->inherits(className))
            return child;
    }
    return nullptr;
}

int indexOf(const QObject *object)
{
    const QVariant index = object ? object->property("index") : QVariant();
    bool ok = false;
    const int row = index.toInt(&ok);
    return index.isValid() && ok ? row : -1;
}

QQuickItem *itemProperty(const QQuickItem *view, const char *name)
{
    return view->property(name).value<QQuickItem *>();
}

// an enumerator of a view's property by its name: the views' numbers are their own
// (BottomToTop is 3)
bool has(const QQuickItem *view, const char *property, QLatin1StringView key)
{
    return view->property(property).toString() == key;
}

// whether the view lays its rows out along y; a ListView says it by its orientation, a
// GridView by its flow (FlowLeftToRight fills rows and scrolls down)
bool scrollsDown(const QQuickItem *view)
{
    return view->property("orientation").isValid()
            ? has(view, "orientation", QLatin1StringView("Vertical"))
            : has(view, "flow", QLatin1StringView("FlowLeftToRight"));
}

// Follows the windows of the application while assistive technology is in use and looks at
// a window's views after it has drawn: whatever moves a view or lays it out draws a frame.
class Watcher : public QObject, public QAccessible::ActivationObserver
{
public:
    explicit Watcher(QObject *parent) : QObject(parent)
    {
        m_timer.setSingleShot(true);
        m_timer.callOnTimeout(this, &Watcher::look);
        QAccessible::installActivationObserver(this);
    }
    ~Watcher() override { QAccessible::removeActivationObserver(this); }

    void setEnabled(bool enabled)
    {
        m_enabled = enabled;
        follow(m_enabled && QAccessible::isActive());
    }
    bool isEnabled() const { return m_enabled; }

    void accessibilityActiveChanged(bool active) override { follow(m_enabled && active); }

    // a window made later: it is exposed before it draws
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Expose) {
            if (auto *window = qobject_cast<QQuickWindow *>(object))
                watch(window);
        }
        return false;
    }

private:
    void follow(bool on)
    {
        if (on == m_following)
            return;
        m_following = on;
        const QWindowList windows = QGuiApplication::allWindows();
        if (on) {
            QCoreApplication::instance()->installEventFilter(this);
            for (QWindow *window : windows) {
                if (auto *quick = qobject_cast<QQuickWindow *>(window)) {
                    watch(quick);
                    drawn(quick);
                }
            }
        } else {
            QCoreApplication::instance()->removeEventFilter(this);
            for (QWindow *window : windows)
                disconnect(window, nullptr, this, nullptr);
            m_due.clear();
            m_timer.stop();
        }
    }

    void watch(QQuickWindow *window)
    {
        // once per window: a window is exposed many times
        disconnect(window, &QQuickWindow::frameSwapped, this, nullptr);
        // The signal comes from the render thread, so the call is queued and may arrive
        // when the window has gone (a popup's, a native container's): a guarded pointer
        const QPointer<QQuickWindow> drawing(window);
        connect(window, &QQuickWindow::frameSwapped, this, [this, drawing] {
            if (drawing)
                drawn(drawing);
        });
    }

    void drawn(QQuickWindow *window)
    {
        // a call queued before the windows were let go of
        if (!m_following)
            return;
        if (!m_due.contains(window))
            m_due.append(window);
        if (!m_timer.isActive())
            m_timer.start(rest);
    }

    void look()
    {
        const QList<QPointer<QQuickWindow>> due = std::exchange(m_due, {});
        for (const QPointer<QQuickWindow> &window : due) {
            if (window && putRightIn(window) > 0)
                forgetElements(window);
        }
    }

    bool m_enabled = false;
    bool m_following = false;
    QList<QPointer<QQuickWindow>> m_due;
    QTimer m_timer;
};

// made with the first call that finds an application, and ends with it
Watcher *watcher()
{
    static QPointer<Watcher> instance;
    if (!instance && QCoreApplication::instance())
        instance = new Watcher(QCoreApplication::instance());
    return instance;
}

int putRightBelow(QQuickItem *item)
{
    if (!item->isVisible())
        return 0;
    int changed = isItemView(item) ? putRight(item) : 0;
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children)
        changed += putRightBelow(child);
    return changed;
}

} // namespace

bool isItemView(const QQuickItem *item)
{
    return item->inherits("QQuickItemView");
}

int rowIndex(const QQuickItem *row)
{
    const int own = indexOf(row);
    if (own >= 0)
        return own;
    // a delegate without required properties reads `index` from its context, whose object
    // is the model's entry for the row
    const QQmlContext *context = qmlContext(row);
    return context ? indexOf(context->contextObject()) : -1;
}

int indexIn(const QQuickItem *view, const QQuickItem *row)
{
    const QMetaObject *meta = view->metaObject();
    if (meta->indexOfMethod("indexAt(double,double)") < 0
        || meta->indexOfMethod("itemAtIndex(int)") < 0) {
        return -1;
    }
    // the view's own account: the index of the item it shows at the row's place, and the
    // item it shows for that index
    auto *asked = const_cast<QQuickItem *>(view);
    int index = -1;
    QMetaObject::invokeMethod(asked, "indexAt", Q_RETURN_ARG(int, index),
                              Q_ARG(double, row->x() + row->width() / 2),
                              Q_ARG(double, row->y() + row->height() / 2));
    QQuickItem *shown = nullptr;
    if (index >= 0) {
        QMetaObject::invokeMethod(asked, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, shown),
                                  Q_ARG(int, index));
    }
    return shown == row ? index : -1;
}

QList<Row> rowsOf(const QQuickItem *view)
{
    QList<Row> rows;
    const QQuickItem *content = itemProperty(view, "contentItem");
    const QList<QQuickItem *> children = content ? content->childItems() : QList<QQuickItem *>();
    for (QQuickItem *child : children) {
        const int index = indexIn(view, child);
        if (index >= 0)
            rows.append({ child, index });
    }
    return rows;
}

namespace {

// What of a view's content counts as in view, along the way it scrolls
struct Viewport
{
    bool down;
    qreal from;
    qreal to;
    // a grid's cell along that way; 0: the row's own extent
    qreal cell;
};

Viewport viewportOf(const QQuickItem *view)
{
    const bool down = scrollsDown(view);
    const bool reversed = down
            ? has(view, "verticalLayoutDirection", QLatin1StringView("BottomToTop"))
            : has(view, "effectiveLayoutDirection", QLatin1StringView("RightToLeft"));
    const qreal before = view->property("displayMarginBeginning").toReal();
    const qreal after = view->property("displayMarginEnd").toReal();
    const qreal position = view->property(down ? "contentY" : "contentX").toReal();
    return { down, position - (reversed ? after : before),
             position + (down ? view->height() : view->width()) + (reversed ? before : after),
             view->property(down ? "cellHeight" : "cellWidth").toReal() };
}

// QQuickListViewPrivate::layoutVisibleItems(), endPosition() >= from && position() <= to,
// on the row's own rectangle; QQuickGridViewPrivate's, rowPos() + rowSize() >= from &&
// rowPos() <= to, on the cell, at whose corner a grid puts its delegate
bool isIn(const Viewport &viewport, const QQuickItem *row)
{
    const qreal begin = viewport.down ? row->y() : row->x();
    const qreal extent = viewport.cell > 0 ? viewport.cell
            : viewport.down                ? row->height()
                                           : row->width();
    return begin + extent >= viewport.from && begin <= viewport.to;
}

} // namespace

bool inViewport(const QQuickItem *view, const QQuickItem *row)
{
    return isIn(viewportOf(view), row);
}

int putRight(QQuickItem *view)
{
    int changed = 0;
    // Only a root that has Accessible properties: the flag of any other was never the
    // app's, and making the attached object would make an element of the item. Through the
    // meta object: a binding on the property stays, as it does under the view's own write,
    // and Qt tells the platform that an element came or went. Where the attached object
    // has no such property any more, nothing is written: setProperty() would make one.
    const auto tell = [&changed](QQuickItem *row, bool told) {
        QObject *accessible = attachedOf(row, "QQuickAccessibleAttached");
        if (!accessible || accessible->metaObject()->indexOfProperty("ignored") < 0)
            return;
        if (accessible->property("ignored").toBool() == told
            && accessible->setProperty("ignored", !told)) {
            ++changed;
        }
    };
    const Viewport viewport = viewportOf(view);
    const QList<Row> rows = rowsOf(view);
    QQuickItem *current = itemProperty(view, "currentItem");
    for (const Row &row : rows) {
        tell(row.item, isIn(viewport, row.item));
        if (row.item == current)
            current = nullptr;
    }
    // The current item is kept when the view has let its row go, far outside the viewport.
    // One that is no row and lies in the viewport (a delegate without a size) is left as
    // it is.
    if (current && !isIn(viewport, current))
        tell(current, false);
    return changed;
}

int putRightIn(QQuickWindow *window)
{
    return putRightBelow(window->contentItem());
}

} // namespace AccessibleRows

void setAccessibleRowsEnabled(bool enabled)
{
    if (auto *watcher = AccessibleRows::watcher())
        watcher->setEnabled(enabled);
}

bool isAccessibleRowsEnabled()
{
    auto *watcher = AccessibleRows::watcher();
    return watcher && watcher->isEnabled();
}

} // namespace NativeExtras
