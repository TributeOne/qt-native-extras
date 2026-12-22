// SPDX-License-Identifier: BSD-3-Clause
#include "renderthread.h"
#include "renderthread_p.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPlatformSurfaceEvent>
#include <QQuickWindow>
#include <QThread>

namespace NativeExtras {

RenderThreadRaiser::RenderThreadRaiser(Raise raise, QObject *parent)
    : QObject(parent), m_raise(std::move(raise))
{
    qGuiApp->installEventFilter(this);
    const QList<QWindow *> windows = QGuiApplication::allWindows();
    for (QWindow *window : windows) {
        auto *quickWindow = qobject_cast<QQuickWindow *>(window);
        if (quickWindow && quickWindow->handle())
            add(quickWindow);
    }
}

void RenderThreadRaiser::rendering(const Raise &raise)
{
    // Per thread, not per window: a new render thread starts without it. The first frame
    // also settles the main thread, so a basic render loop costs one look per frame as well.
    thread_local bool seen = false;
    if (seen)
        return;
    seen = true;
    if (QThread::isMainThread())
        return;
    raise();
}

bool RenderThreadRaiser::eventFilter(QObject *watched, QEvent *event)
{
    // before the window's first frame: Qt Quick renders only into a surface that exists
    if (event->type() == QEvent::PlatformSurface
        && static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType()
                == QPlatformSurfaceEvent::SurfaceCreated) {
        if (auto *window = qobject_cast<QQuickWindow *>(watched))
            add(window);
    }
    return false;
}

void RenderThreadRaiser::add(QQuickWindow *window)
{
    m_windows.removeIf([](const QPointer<QQuickWindow> &known) { return !known; });
    if (m_windows.contains(window)) // its surface made again
        return;
    m_windows.append(window);
    // on the thread that renders the window; the copy of `raise` outlives this object
    connect(window, &QQuickWindow::beforeRendering, this,
            [raise = m_raise] { rendering(raise); }, Qt::DirectConnection);
}

namespace {

bool g_enabled = false;
QPointer<RenderThreadRaiser> g_raiser; // while enabled and there is an application object

// when the application object exists (also a later one), or at once if it does already
void startRaising()
{
    if (g_enabled && qGuiApp && !g_raiser)
        g_raiser = new RenderThreadRaiser(platformRaise(), qGuiApp);
}

} // namespace

void setInteractiveRenderThreadEnabled(bool enabled)
{
    if (!platformRaise())
        return;
    g_enabled = enabled;
    if (!enabled) {
        delete g_raiser;
        return;
    }
    static bool routineAdded = false;
    if (!routineAdded) {
        routineAdded = true;
        qAddPreRoutine(startRaising);
    }
    startRaising();
}

bool isInteractiveRenderThreadEnabled()
{
    return g_enabled;
}

} // namespace NativeExtras
