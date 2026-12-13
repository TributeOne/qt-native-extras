// SPDX-License-Identifier: BSD-3-Clause
#include "composedlayers_p.h"

#include <QGuiApplication>
#include <QMutex>
#include <QPlatformSurfaceEvent>
#include <QQuickWindow>

namespace NativeExtras {

// The lock covers the layers' calls as well: a frame that began before the end of the phase
// must not have the last word after it.
struct ComposedLayers::Phase
{
    QMutex lock;
    bool composed = true;
};

ComposedLayers::ComposedLayers(std::function<SetOpaque(QWindow *)> layerOf,
                               std::chrono::milliseconds hold, QObject *parent)
    : QObject(parent), m_layerOf(std::move(layerOf)), m_phase(std::make_shared<Phase>()),
      m_hold(hold), m_active(QGuiApplication::applicationState() == Qt::ApplicationActive)
{
    m_end.setSingleShot(true);
    connect(&m_end, &QTimer::timeout, this, [this] { setComposed(false); });
    qGuiApp->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
            &ComposedLayers::followState);
}

ComposedLayers::~ComposedLayers()
{
    for (const Layer &layer : std::as_const(m_layers))
        disconnect(layer.connection);
}

bool ComposedLayers::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::PlatformSurface:
        if (static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType()
            == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
            remove(watched);
        } else if (auto *window = qobject_cast<QQuickWindow *>(watched)) {
            add(window);
        }
        break;
    case QEvent::Expose:
        // The first window may come long after the activation, when a page takes its time
        // to load: the time counts from there.
        if (!m_shown && qobject_cast<QQuickWindow *>(watched)) {
            m_shown = true;
            if (m_active)
                m_end.start(m_hold);
        }
        break;
    default:
        break;
    }
    return false;
}

void ComposedLayers::followState(Qt::ApplicationState state)
{
    m_active = state == Qt::ApplicationActive;
    if (!m_active) {
        // Already on the way out: Qt draws the first frame of a return before anyone hears
        // of the new state, or while they do.
        m_end.stop();
        setComposed(true);
    } else if (m_shown) {
        m_end.start(m_hold);
    }
}

void ComposedLayers::compose(std::chrono::milliseconds time)
{
    // otherwise they are so already, until after the activation
    if (!m_active || !m_shown || m_end.remainingTimeAsDuration() >= time)
        return;
    setComposed(true);
    m_end.start(time);
}

void ComposedLayers::setComposed(bool composed)
{
    const QMutexLocker locker(&m_phase->lock);
    if (composed == m_phase->composed)
        return;
    m_phase->composed = composed;
    for (const Layer &layer : std::as_const(m_layers)) {
        // Qt itself keeps the layer of a window with an alpha channel not opaque
        if (composed || (layer.window && layer.window->requestedFormat().alphaBufferSize() <= 0))
            layer.setOpaque(!composed);
    }
}

void ComposedLayers::add(QQuickWindow *window)
{
    SetOpaque setOpaque = m_layerOf(window);
    if (!setOpaque)
        return;
    // Qt makes the layer opaque whenever it sets up its swap chain: for the first frame, for
    // the first one of a return and for a new size (QMetalSwapChain::createOrResize, Qt
    // 6.11.3). It does so on the render thread, right before this signal.
    const auto frameBegins = [phase = m_phase, setOpaque] {
        const QMutexLocker locker(&phase->lock);
        if (phase->composed)
            setOpaque(false);
    };
    m_layers.append({ window, setOpaque,
                      connect(window, &QQuickWindow::beforeFrameBegin, window, frameBegins,
                              Qt::DirectConnection) });
    frameBegins();
}

void ComposedLayers::remove(QObject *window)
{
    m_layers.removeIf([window](const Layer &layer) {
        if (layer.window && layer.window != window)
            return false;
        disconnect(layer.connection);
        return true;
    });
}

} // namespace NativeExtras
