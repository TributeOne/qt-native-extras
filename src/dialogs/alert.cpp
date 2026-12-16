// SPDX-License-Identifier: BSD-3-Clause
#include "alert.h"
#include "alertbackend_p.h"

#include <QCoreApplication>
#include <QQuickItem>

#include <utility>

namespace NativeExtras {

void AlertButton::setText(const QString &text)
{
    if (m_text == text)
        return;
    m_text = text;
    emit textChanged();
}

void AlertButton::setRole(Role role)
{
    if (m_role == role)
        return;
    m_role = role;
    emit roleChanged();
}

Alert::Alert(QObject *parent) : QObject(parent) { }

// a backend that is still open closes without telling anyone
Alert::~Alert()
{
    if (m_backendInUse)
        m_backendInUse->hide();
}

void Alert::setTitle(const QString &title)
{
    if (m_title == title)
        return;
    m_title = title;
    emit titleChanged();
}

void Alert::setMessage(const QString &message)
{
    if (m_message == message)
        return;
    m_message = message;
    emit messageChanged();
}

void Alert::setStyle(Style style)
{
    if (m_style == style)
        return;
    m_style = style;
    emit styleChanged();
}

QQmlListProperty<AlertButton> Alert::buttons()
{
    using List = QQmlListProperty<AlertButton>;
    return List(
            this, &m_buttons,
            [](List *list, AlertButton *button) {
                static_cast<QList<QPointer<AlertButton>> *>(list->data)->append(button);
            },
            [](List *list) {
                return static_cast<QList<QPointer<AlertButton>> *>(list->data)->size();
            },
            [](List *list, qsizetype index) -> AlertButton * {
                return static_cast<QList<QPointer<AlertButton>> *>(list->data)->at(index);
            },
            [](List *list) { static_cast<QList<QPointer<AlertButton>> *>(list->data)->clear(); });
}

// without the buttons that were deleted since they were added
QList<AlertButton *> Alert::buttonList() const
{
    QList<AlertButton *> list;
    for (const QPointer<AlertButton> &button : m_buttons) {
        if (button)
            list.append(button);
    }
    return list;
}

void Alert::setBackend(Backend backend)
{
    if (m_backend == backend)
        return;
    const Backend before = activeBackend();
    m_backend = backend;
    emit backendChanged();
    if (activeBackend() != before)
        emit activeBackendChanged();
}

Alert::Backend Alert::activeBackend() const
{
    return m_backend != QtQuick && nativeAvailable() ? Native : QtQuick;
}

bool Alert::nativeAvailable()
{
    return platformAlertAvailable();
}

QQuickItem *Alert::anchor() const
{
    for (QObject *object = parent(); object; object = object->parent()) {
        if (auto *item = qobject_cast<QQuickItem *>(object))
            return item;
    }
    return nullptr;
}

void Alert::open()
{
    if (m_backendInUse)
        return;
    const QList<AlertButton *> list = buttonList();
    if (list.isEmpty()) {
        qWarning("Alert: no buttons, not shown");
        return;
    }
    AlertBackend::Request request;
    request.title = m_title;
    request.message = m_message;
    request.style = m_style;
    request.anchor = anchor();
    bool cancel = false;
    m_shownButtons.clear();
    for (AlertButton *button : list) {
        AlertButton::Role role = button->role();
        if (role == AlertButton::Cancel && std::exchange(cancel, true))
            role = AlertButton::Default;
        request.buttons.append({ button->text(), role });
        m_shownButtons.append(button);
    }
    if (m_testBackend)
        m_backendInUse = std::move(m_testBackend);
    else if (activeBackend() == Native)
        m_backendInUse = createPlatformAlertBackend();
    if (!m_backendInUse)
        m_backendInUse = createQuickAlertBackend();
    AlertBackend *backend = m_backendInUse.get();
    emit openedChanged();
    QPointer<Alert> self(this);
    backend->show(request, [self, backend](int index) {
        if (self && self->m_backendInUse.get() == backend)
            self->done(index);
    });
}

void Alert::close()
{
    if (!m_backendInUse)
        return;
    m_backendInUse->hide();
    done(-1);
}

void Alert::done(int index)
{
    // The backend may be the caller: it goes when the call has returned to the event loop
    std::unique_ptr<AlertBackend> backend = std::move(m_backendInUse);
    QPointer<AlertButton> button = m_shownButtons.value(index);
    m_shownButtons.clear();
    QPointer<Alert> self(this);
    emit openedChanged();
    if (button)
        emit button->clicked();
    if (self)
        emit finished(index);
    QMetaObject::invokeMethod(
            qApp, [owned = std::shared_ptr<AlertBackend>(std::move(backend))] { },
            Qt::QueuedConnection);
}

} // namespace NativeExtras
