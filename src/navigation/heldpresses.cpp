// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter, see heldpresses_p.h.
#include "heldpresses_p.h"

#include <QCoreApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTouchEvent>

#include <utility>

namespace NativeExtras {

namespace {

const QPointF kNowhere(-1e5, -1e5); // outside any window

// Pointer handlers that only listen, a TapHandler say. Qt's cancel of a touch takes their grab
// without a word: a TapHandler would stay pressed, and tap when the finger lifts. It ends the
// press without a tap when it loses the grab with a point that was released elsewhere.
void releaseListeners(QPointerEvent *event, const QQuickItem *area)
{
    for (const QEventPoint &point : event->points()) {
        const QList<QPointer<QObject>> listeners = event->passiveGrabbers(point);
        for (const QPointer<QObject> &listener : listeners) {
            const auto *item = listener ? qobject_cast<QQuickItem *>(listener->parent()) : nullptr;
            if (item && area->isAncestorOf(item))
                event->removePassiveGrabber(point, listener);
        }
    }
}

} // namespace

HeldPresses::HeldPresses(QQuickItem *area) : QObject(area), m_area(area)
{
    connect(area, &QQuickItem::windowChanged, this, &HeldPresses::watch);
    watch(area->window());
}

void HeldPresses::watch(QQuickWindow *window)
{
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = window;
    m_fingers.clear();
    m_mouse = nullptr;
    if (window)
        window->installEventFilter(this);
}

void HeldPresses::cancel()
{
    if (!m_window)
        return;
    QQuickItem *pressed = m_window->mouseGrabberItem();
    if (pressed && m_area->isAncestorOf(pressed))
        pressed->ungrabMouse();
    if (m_mouse) {
        QMouseEvent release(QEvent::MouseButtonRelease, kNowhere, kNowhere, kNowhere,
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier, m_mouse);
        releaseListeners(&release, m_area);
        m_mouse = nullptr;
    }
    if (m_fingers.isEmpty() || !m_device)
        return;
    QList<QEventPoint> points;
    for (int id : std::as_const(m_fingers))
        points.append(QEventPoint(id, QEventPoint::Released, kNowhere, kNowhere));
    m_fingers.clear();
    QTouchEvent release(QEvent::TouchEnd, m_device, Qt::NoModifier, points);
    releaseListeners(&release, m_area);
    // without points: all that are down, as when the system takes them
    QTouchEvent cancel(QEvent::TouchCancel, m_device);
    QCoreApplication::sendEvent(m_window, &cancel);
}

bool HeldPresses::eventFilter(QObject *, QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd: {
        const auto *touch = static_cast<QTouchEvent *>(event);
        m_device = touch->pointingDevice();
        for (const QEventPoint &point : touch->points()) {
            if (point.state() == QEventPoint::Released)
                m_fingers.remove(point.id());
            else if (point.state() == QEventPoint::Pressed && m_area->isVisible()
                     && m_area->contains(m_area->mapFromScene(point.position())))
                m_fingers.insert(point.id());
        }
        break;
    }
    case QEvent::TouchCancel:
        m_fingers.clear();
        break;
    case QEvent::MouseButtonPress:
        m_mouse = static_cast<QMouseEvent *>(event)->pointingDevice();
        break;
    case QEvent::MouseButtonRelease:
        m_mouse = nullptr;
        break;
    default:
        break;
    }
    return false;
}

} // namespace NativeExtras
