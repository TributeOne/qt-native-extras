// SPDX-License-Identifier: BSD-3-Clause
#include "sheet.h"
#include "declared_p.h"
#include "hostedcontent_p.h"
#include "sheetbackend_p.h"

#include <QCoreApplication>

#include <utility>

namespace NativeExtras {

Sheet::Sheet(QObject *parent) : QObject(parent)
{
    preparePlatformSheet();
}

// a sheet that is still there goes at once, and its item goes back, without telling anyone
Sheet::~Sheet()
{
    const std::unique_ptr<SheetBackend> backend = std::move(m_backendInUse);
    drop();
    if (backend)
        backend->hide(true);
}

void Sheet::setContentItem(QQuickItem *item)
{
    if (m_contentItem == item)
        return;
    if (m_contentItem)
        disconnect(m_contentItem, &QObject::destroyed, this, &Sheet::contentItemChanged);
    m_contentItem = item;
    // the property is null from then on
    if (item)
        connect(item, &QObject::destroyed, this, &Sheet::contentItemChanged);
    emit contentItemChanged();
}

void Sheet::setBackend(Backend backend)
{
    if (m_backend == backend)
        return;
    const Backend before = activeBackend();
    m_backend = backend;
    emit backendChanged();
    if (activeBackend() != before)
        emit activeBackendChanged();
}

bool Sheet::nativeAvailable()
{
    return platformSheetAvailable();
}

void Sheet::setDismissible(bool dismissible)
{
    if (m_dismissible == dismissible)
        return;
    m_dismissible = dismissible;
    // not a sheet on its way out: nobody sends that one away any more
    if (m_backendInUse && (m_opened || m_showing))
        m_backendInUse->setDismissible(dismissible);
    emit dismissibleChanged();
}

void Sheet::setColorScheme(Qt::ColorScheme scheme)
{
    if (m_colorScheme == scheme)
        return;
    m_colorScheme = scheme;
    emit colorSchemeChanged();
}

void Sheet::open()
{
    // also from a handler that runs while the backend shows the sheet: it is as good as open
    if (m_opened || m_showing)
        return;
    QQuickItem *item = m_contentItem;
    if (!item) {
        qWarning("Sheet: no contentItem, not shown");
        return;
    }
    if (const QObject *other = HostedItems::holderOf(item); other && other != this) {
        qWarning("Sheet: contentItem is in another container, not shown");
        return;
    }
    std::unique_ptr<SheetBackend> backend;
    if (m_testBackend)
        backend = std::move(m_testBackend);
    else if (m_backend == QtQuick)
        backend = createQuickSheetBackend();
    else
        backend = createPlatformSheetBackend();
    if (!backend) {
        qWarning("Sheet: the system has no sheet here, not shown");
        return;
    }
    // A sheet that is still on its way out goes at once: its item may be this one. Only now
    // that there is a backend for the new one; without one it goes on as it was.
    const bool wasClosing = m_backendInUse != nullptr;
    if (const std::unique_ptr<SheetBackend> closing = std::move(m_backendInUse)) {
        drop();
        closing->hide(true);
    }
    SheetBackend::Request request;
    request.content = item;
    request.anchor = declaredAnchorOf(this);
    request.owner = this;
    request.colorScheme = m_colorScheme;
    request.dismissible = m_dismissible;
    QPointer<Sheet> self(this);
    SheetBackend *shown = backend.get();
    SheetBackend::Listener listener;
    listener.dismissed = [self, shown](SheetBackend::Way way) {
        if (self && self->m_backendInUse.get() == shown)
            self->gone(way == SheetBackend::Way::Swipe ? Swipe : OutsidePress);
    };
    listener.closed = [self, shown] {
        if (self && self->m_backendInUse.get() == shown)
            self->gone(Withdrawn);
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
        end();
}

void Sheet::close()
{
    if (m_showing)
        m_closeAsked = true;
    else if (m_opened)
        end();
}

void Sheet::end()
{
    SheetBackend *backend = m_backendInUse.get();
    m_opened = false;
    QPointer<Sheet> self(this);
    emit openedChanged();
    // a handler opened it again: the sheet that closes is not told any further
    if (!self || m_opened || m_backendInUse.get() != backend)
        return;
    emit dismissed(Closed);
    // not a sheet the app opened again in the meantime
    if (self && m_backendInUse.get() == backend && !m_opened)
        backend->hide(false);
}

// The backend's sheet has gone from the screen. `reason` counts for a sheet that was open
// until now: a person sent it away, or it could not stay.
void Sheet::gone(DismissReason reason)
{
    // The backend may be the caller: it goes when the call has returned to the event loop
    QMetaObject::invokeMethod(
            qApp, [owned = std::shared_ptr<SheetBackend>(std::move(m_backendInUse))] { },
            Qt::QueuedConnection);
    drop();
    QPointer<Sheet> self(this);
    if (std::exchange(m_opened, false)) {
        emit openedChanged();
        // not after an open() from a handler of that: the sheet is open again
        if (self && !m_opened && !m_showing && !m_backendInUse)
            emit dismissed(reason);
    }
    // not after an open() from one of those handlers: the sheet is open again
    if (self && !m_opened && !m_showing && !m_backendInUse)
        emit closed();
}

// the item is in no sheet of this object any more
void Sheet::drop()
{
    HostedItems::remove(m_shownItem, this);
    m_shownItem = nullptr;
}

} // namespace NativeExtras
