// SPDX-License-Identifier: BSD-3-Clause
#include "glassbox.h"
#include "glassboxbackend_p.h"

#include <QCoreApplication>
#include <QHash>
#include <QQuickWindow>

#include <utility>

namespace NativeExtras {

namespace {

// the items that are in a box, open or on its way out: one item is in one box at a time
using ShownItems = QHash<QQuickItem *, GlassBox *>;
Q_GLOBAL_STATIC(ShownItems, s_shownItems)

} // namespace

GlassBox::GlassBox(QObject *parent) : QObject(parent) { }

// a box that is still there goes at once, and its item goes back, without telling anyone
GlassBox::~GlassBox()
{
    const std::unique_ptr<GlassBoxBackend> backend = std::move(m_backendInUse);
    drop();
    if (backend)
        backend->hide(true);
}

void GlassBox::setContentItem(QQuickItem *item)
{
    if (m_contentItem == item)
        return;
    if (m_contentItem)
        disconnect(m_contentItem, &QObject::destroyed, this, &GlassBox::contentItemChanged);
    m_contentItem = item;
    // the property is null from then on
    if (item)
        connect(item, &QObject::destroyed, this, &GlassBox::contentItemChanged);
    emit contentItemChanged();
}

void GlassBox::setBackend(Backend backend)
{
    if (m_backend == backend)
        return;
    const Backend before = activeBackend();
    m_backend = backend;
    emit backendChanged();
    if (activeBackend() != before)
        emit activeBackendChanged();
}

bool GlassBox::nativeAvailable()
{
    return platformGlassBoxAvailable();
}

void GlassBox::setDismissOnOutsidePress(bool dismiss)
{
    if (m_dismissOnOutsidePress == dismiss)
        return;
    m_dismissOnOutsidePress = dismiss;
    emit dismissOnOutsidePressChanged();
}

void GlassBox::setColorScheme(Qt::ColorScheme scheme)
{
    if (m_colorScheme == scheme)
        return;
    m_colorScheme = scheme;
    emit colorSchemeChanged();
}

QQuickItem *GlassBox::anchor() const
{
    // An ancestor may be in no window: a box declared in its own content, or in a popup
    // that is closed, belongs to the window further up.
    for (QObject *object = parent(); object; object = object->parent()) {
        if (auto *item = qobject_cast<QQuickItem *>(object); item && item->window())
            return item;
    }
    return nullptr;
}

void GlassBox::open()
{
    // also from a handler that runs while the backend shows the box (the item gets the focus
    // there): the box is as good as open
    if (m_opened || m_showing)
        return;
    QQuickItem *item = m_contentItem;
    if (!item) {
        qWarning("GlassBox: no contentItem, not shown");
        return;
    }
    if (const GlassBox *other = s_shownItems->value(item); other && other != this) {
        qWarning("GlassBox: contentItem is in another box, not shown");
        return;
    }
    // a box that is still on its way out goes at once: its item may be this one
    if (const std::unique_ptr<GlassBoxBackend> closing = std::move(m_backendInUse)) {
        drop();
        closing->hide(true);
    }
    std::unique_ptr<GlassBoxBackend> backend;
    if (m_testBackend)
        backend = std::move(m_testBackend);
    else if (m_backend == QtQuick)
        backend = createQuickGlassBoxBackend();
    else
        backend = createPlatformGlassBoxBackend();
    if (!backend) {
        qWarning("GlassBox: the system has no glass box here, not shown");
        return;
    }
    GlassBoxBackend::Request request;
    request.content = item;
    request.anchor = anchor();
    request.colorScheme = m_colorScheme;
    QPointer<GlassBox> self(this);
    GlassBoxBackend *shown = backend.get();
    GlassBoxBackend::Listener listener;
    listener.outsidePressed = [self, shown] {
        if (!self || self->m_backendInUse.get() != shown || !self->m_opened)
            return;
        emit self->outsidePressed();
        if (self && self->m_backendInUse.get() == shown && self->m_opened
            && self->m_dismissOnOutsidePress) {
            self->end(OutsidePress);
        }
    };
    listener.closed = [self, shown] {
        if (self && self->m_backendInUse.get() == shown)
            self->gone();
    };
    m_backendInUse = std::move(backend);
    m_shownItem = item;
    s_shownItems->insert(item, this);
    m_showing = true;
    m_closeAsked = false;
    const bool there = shown->show(request, std::move(listener));
    if (!self)
        return;
    m_showing = false;
    if (m_backendInUse.get() != shown)
        return; // gone inside show(): the item was deleted there
    if (!there) {
        drop();
        m_backendInUse.reset();
        return;
    }
    m_opened = true;
    emit openedChanged();
    if (self && m_closeAsked && m_opened && m_backendInUse.get() == shown)
        end(Closed);
}

void GlassBox::close()
{
    if (m_showing)
        m_closeAsked = true;
    else if (m_opened)
        end(Closed);
}

void GlassBox::end(DismissReason reason)
{
    GlassBoxBackend *backend = m_backendInUse.get();
    m_opened = false;
    QPointer<GlassBox> self(this);
    emit openedChanged();
    if (self)
        emit dismissed(reason);
    // not a box the app opened again in the meantime
    if (self && m_backendInUse.get() == backend && !m_opened)
        backend->hide(false);
}

void GlassBox::gone()
{
    // The backend may be the caller: it goes when the call has returned to the event loop
    QMetaObject::invokeMethod(
            qApp, [owned = std::shared_ptr<GlassBoxBackend>(std::move(m_backendInUse))] { },
            Qt::QueuedConnection);
    drop();
    QPointer<GlassBox> self(this);
    // without close() or a press: the box could not stay
    if (std::exchange(m_opened, false)) {
        emit openedChanged();
        if (self)
            emit dismissed(Withdrawn);
    }
    // not after an open() from one of those handlers: the box is open again
    if (self && !m_opened && !m_showing && !m_backendInUse)
        emit closed();
}

// the item is in no box of this object any more
void GlassBox::drop()
{
    if (m_shownItem && s_shownItems->value(m_shownItem) == this)
        s_shownItems->remove(m_shownItem);
    else
        s_shownItems->removeIf([this](ShownItems::iterator it) { return it.value() == this; });
    m_shownItem = nullptr;
}

} // namespace NativeExtras
