// SPDX-License-Identifier: BSD-3-Clause
#include "glassbox.h"
#include "glassboxbackend_p.h"
#include "declared_p.h"
#include "hostedcontent_p.h"

#include <QCoreApplication>
#include <QQuickWindow>

#include <utility>

namespace NativeExtras {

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
    return declaredAnchorOf(this);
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
    // in a box or in another container of the module
    if (const QObject *other = HostedItems::holderOf(item); other && other != this) {
        qWarning("GlassBox: contentItem is in another container, not shown");
        return;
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
    // A box that is still on its way out goes at once: its item may be this one. Only now
    // that there is a backend for the new one; without one it goes on as it was.
    const bool wasClosing = m_backendInUse != nullptr;
    if (const std::unique_ptr<GlassBoxBackend> closing = std::move(m_backendInUse)) {
        drop();
        closing->hide(true);
    }
    GlassBoxBackend::Request request;
    request.content = item;
    request.anchor = anchor();
    request.owner = this;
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
    HostedItems::add(item, this);
    m_showing = true;
    m_closeAsked = false;
    const bool there = shown->show(request, std::move(listener));
    if (!self)
        return;
    m_showing = false;
    if (m_backendInUse.get() != shown || !there) {
        // gone inside show() (the item was deleted there), or not shown after all
        if (m_backendInUse.get() == shown) {
            drop();
            m_backendInUse.reset();
        }
        // the one that was on its way out has gone for this, and nothing is open
        if (wasClosing && self && !m_opened && !m_backendInUse)
            emit closed();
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
    // a handler opened it again: the box that closes is not told any further
    if (!self || m_opened || m_backendInUse.get() != backend)
        return;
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
        // not after an open() from a handler of that: the box is open again
        if (self && !m_opened && !m_showing && !m_backendInUse)
            emit dismissed(Withdrawn);
    }
    // not after an open() from one of those handlers: the box is open again
    if (self && !m_opened && !m_showing && !m_backendInUse)
        emit closed();
}

// the item is in no box of this object any more
void GlassBox::drop()
{
    HostedItems::remove(m_shownItem, this);
    m_shownItem = nullptr;
}

} // namespace NativeExtras
