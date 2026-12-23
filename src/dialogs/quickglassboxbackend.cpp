// SPDX-License-Identifier: BSD-3-Clause
// The GlassBox's backend made of Qt Quick Controls: QtQuickGlassBox.qml, a dim and a pane in
// the overlay of the window the box belongs to, in the application's style. It takes the
// app's item, follows its size and gives it back as the native backend does, so that an app
// can test on a desktop what it does with a native box.
#include "glassboxbackend_p.h"
#include "hostedcontent_p.h"

#include <QPointer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

#include <utility>

namespace NativeExtras {

namespace {

class QuickGlassBoxBackend : public QObject, public GlassBoxBackend
{
    Q_OBJECT

public:
    ~QuickGlassBoxBackend() override { hide(true); }

    bool show(const Request &request, Listener listener) override
    {
        QQuickItem *anchor = request.anchor;
        QQmlEngine *engine = anchor ? qmlEngine(anchor) : nullptr;
        QQuickWindow *window = anchor ? anchor->window() : nullptr;
        if (!engine || !window || !request.content) {
            qWarning("GlassBox: not in a window of a QML engine, not shown");
            return false;
        }
        QQmlComponent component(
                engine,
                QUrl(QStringLiteral("qrc:/qt/qml/NativeExtras/Dialogs/QtQuickGlassBox.qml")),
                QQmlComponent::PreferSynchronous);
        m_box = qobject_cast<QQuickItem *>(component.createWithInitialProperties(
                { { QStringLiteral("anchorItem"), QVariant::fromValue(anchor) },
                  { QStringLiteral("boxWidth"), glassBoxWidth },
                  { QStringLiteral("margin"), glassBoxMargin } },
                qmlContext(anchor)));
        auto *holder = m_box ? m_box->property("holder").value<QQuickItem *>() : nullptr;
        if (!holder || !m_box->parentItem()) {
            qWarning("GlassBox: QtQuickGlassBox: %s", qPrintable(component.errorString()));
            delete m_box;
            return false;
        }
        m_listener = std::move(listener);
        m_content = std::make_unique<HostedContent>(request.content, window);
        connect(m_content.get(), &HostedContent::implicitHeightChanged, this,
                &QuickGlassBoxBackend::followHeight);
        // The box cannot stay without its item or its window. Not from within their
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

    void hide(bool now) override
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
            // not from within close(): the box goes when the call has returned to the event
            // loop, as a native one goes later
            QMetaObject::invokeMethod(this, &QuickGlassBoxBackend::finish, Qt::QueuedConnection);
        }
    }

private slots:
    void pressedOutside()
    {
        // a copy: what it calls may delete this backend, or open the box again
        const std::function<void()> pressed = m_hiding ? nullptr : m_listener.outsidePressed;
        if (pressed)
            pressed();
    }

private:
    void followHeight()
    {
        if (m_box && m_content)
            m_box->setProperty("contentHeight", m_content->implicitHeight());
    }

    void finish()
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
        const Listener listener = std::exchange(m_listener, {});
        if (listener.closed)
            listener.closed();
    }

    QPointer<QQuickItem> m_box;
    std::unique_ptr<HostedContent> m_content;
    Listener m_listener;
    bool m_hiding = false;
};

} // namespace

std::unique_ptr<GlassBoxBackend> createQuickGlassBoxBackend()
{
    return std::make_unique<QuickGlassBoxBackend>();
}

} // namespace NativeExtras

#include "quickglassboxbackend.moc"
