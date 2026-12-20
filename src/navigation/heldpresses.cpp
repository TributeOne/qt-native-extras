// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter, see heldpresses_p.h.
#include "heldpresses_p.h"

#include "platformscroller.h"
#include "touchprecision_p.h"

#include <QCoreApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTouchEvent>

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
    // Not a filter on the window: Qt Quick Controls' overlay has one, too, which is installed later
    // and so asked first. While the window has a Drawer or an open popup it delivers touches and
    // presses itself and keeps them (QQuickOverlay::eventFilter, Qt 6.11.3).
    QCoreApplication::instance()->installEventFilter(this);
    // the exact positions go into the touch before this filter sees it
    TouchPrecision::instance()->start();
    connect(area, &QQuickItem::windowChanged, this, &HeldPresses::watch);
    watch(area->window());
}

void HeldPresses::watch(QQuickWindow *window)
{
    m_window = window;
    m_fingers.clear();
    m_mouse = nullptr;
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
    // The finger that lifts has changed the page with its tap, and is over. If others lift with the
    // same event, what they press has not heard of it yet.
    if (!m_device || (m_fingers.isEmpty() && m_lifting.size() < 2))
        return;
    QList<QEventPoint> points;
    for (int id : m_fingers + m_lifting)
        points.append(QEventPoint(id, QEventPoint::Released, kNowhere, kNowhere));
    m_fingers.clear();
    m_lifting.clear();
    QTouchEvent release(QEvent::TouchEnd, m_device, Qt::NoModifier, points);
    releaseListeners(&release, m_area);
    // without points: all that are down, as when the system takes them
    QTouchEvent cancel(QEvent::TouchCancel, m_device);
    QCoreApplication::sendEvent(m_window, &cancel);
}

bool HeldPresses::eventFilter(QObject *watched, QEvent *event)
{
    // A press that a PlatformScroller held back and sends again was seen when it came. The finger
    // may be up by now: the scroller sends it from a filter of its own, when it hears of the lift.
    if (!m_window || watched != m_window || PlatformScroller::replaying())
        return false;
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
        // the same for a touch event that another item sends again (a style's row that held
        // the press back; TouchPrecision::isReplay): only real fingers count, also those that
        // a host forwards (QQuickWidget)
        if (TouchPrecision::instance()->isReplay(static_cast<QTouchEvent *>(event)))
            return false;
        break;
    default:
        break;
    }
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd: {
        const auto *touch = static_cast<QTouchEvent *>(event);
        m_device = touch->pointingDevice();
        m_lifting.clear();
        for (const QEventPoint &point : touch->points()) {
            if (point.state() == QEventPoint::Released) {
                if (m_fingers.remove(point.id()))
                    m_lifting.insert(point.id());
            } else if (point.state() == QEventPoint::Pressed && m_area->isVisible()
                     && m_area->contains(m_area->mapFromScene(point.position()))) {
                m_fingers.insert(point.id());
            }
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
