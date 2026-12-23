// SPDX-License-Identifier: BSD-3-Clause
#include "quickcontainer_p.h"
#include "declared_p.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>

#include <utility>

namespace NativeExtras {

bool QuickContainer::show(QQuickItem *content, QQuickItem *anchor, QObject *owner,
                          const QVariantMap &look, const char *type)
{
    QQmlContext *context = declaredContextOf(owner, anchor);
    QQmlEngine *engine = context ? context->engine() : nullptr;
    QQuickWindow *window = anchor ? anchor->window() : nullptr;
    if (!engine || !window || !content) {
        qWarning("%s: not in a window of a QML engine, not shown", type);
        return false;
    }
    QQmlComponent component(
            engine, QUrl(QStringLiteral("qrc:/qt/qml/NativeExtras/Dialogs/QtQuickContainer.qml")),
            QQmlComponent::PreferSynchronous);
    QVariantMap properties = look;
    properties.insert(QStringLiteral("anchorItem"), QVariant::fromValue(anchor));
    m_box = qobject_cast<QQuickItem *>(
            component.createWithInitialProperties(properties, context));
    auto *holder = m_box ? m_box->property("holder").value<QQuickItem *>() : nullptr;
    if (!holder || !m_box->parentItem()) {
        qWarning("%s: QtQuickContainer: %s", type, qPrintable(component.errorString()));
        delete m_box;
        return false;
    }
    m_content = std::make_unique<HostedContent>(content, window);
    connect(m_content.get(), &HostedContent::implicitHeightChanged, this,
            &QuickContainer::followHeight);
    // The container cannot stay without its item or its window. Not from within their
    // destructors: it goes when they have returned to the event loop.
    connect(m_content.get(), &HostedContent::itemDestroyed, this, [this] { hide(true); },
            Qt::QueuedConnection);
    connect(window, &QObject::destroyed, this, [this] { hide(true); }, Qt::QueuedConnection);
    connect(m_box, SIGNAL(outsidePressed()), this, SLOT(pressedOutside()));
    // what the item asks for while it is hidden first, so that it is not laid out for a
    // pane without a height
    followHeight();
    m_content->moveInto(holder);
    followHeight();
    m_content->takeFocus();
    return true;
}

void QuickContainer::hide(bool now)
{
    if (!m_content)
        return;
    const bool first = !std::exchange(m_hiding, true);
    if (first) {
        if (m_box)
            m_box->setProperty("releasing", true);
        m_content->returnFocus();
    }
    if (now) {
        finish();
    } else if (first) {
        // not from within close(): the container goes when the call has returned to the
        // event loop, as a native one goes later
        QMetaObject::invokeMethod(this, &QuickContainer::finish, Qt::QueuedConnection);
    }
}

void QuickContainer::pressedOutside()
{
    // a copy: what it calls may delete this object, or open the container again
    const std::function<void()> pressed = m_hiding ? nullptr : outsidePressed;
    if (pressed)
        pressed();
}

void QuickContainer::followHeight()
{
    if (m_box && m_content)
        m_box->setProperty("contentHeight", m_content->implicitHeight());
}

void QuickContainer::finish()
{
    if (!m_content)
        return;
    // the item back first
    m_content.reset();
    if (m_box) {
        // one of its items may be the caller
        m_box->setVisible(false);
        m_box->deleteLater();
    }
    const std::function<void()> told = std::exchange(closed, nullptr);
    outsidePressed = nullptr;
    if (told)
        told();
}

} // namespace NativeExtras
