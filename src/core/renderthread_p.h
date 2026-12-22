// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

#include <functional>

class QQuickWindow;

namespace NativeExtras {

// Raises the render thread of every QQuickWindow of the application once (renderthread.h,
// decision 0046). Platform-free, so that the rule can be tested: what raising means is
// `raise`, called on the render thread itself.
//
// It hooks the windows there are at its construction and every window whose platform surface
// is created afterwards (one event filter on the application), with a direct connection to
// QQuickWindow::beforeRendering, which runs on the thread that renders the window. A window
// without a platform surface (one rendered through QQuickRenderControl, on a thread its owner
// picks) is left alone.
class RenderThreadRaiser : public QObject
{
public:
    using Raise = std::function<void()>;

    RenderThreadRaiser(Raise raise, QObject *parent);

    // The step at each frame, on the thread that renders: `raise` the first time on this
    // thread, unless it is the main thread (the basic render loop). Any thread.
    static void rendering(const Raise &raise);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void add(QQuickWindow *window);

    Raise m_raise;
    QList<QPointer<QQuickWindow>> m_windows;
};

// The platform part (renderthread_apple.cpp; elsewhere renderthread_stub.cpp).

// The calling thread to user-interactive; empty where there is nothing to raise.
RenderThreadRaiser::Raise platformRaise();

// The calling thread's scheduling class (qos_class_self(), e.g. 21 default, 33
// user-interactive); -1 where there is none. For tests.
int currentThreadClass();

} // namespace NativeExtras
