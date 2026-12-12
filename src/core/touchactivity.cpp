// SPDX-License-Identifier: BSD-3-Clause
#include "touchactivity_p.h"

#include <QEvent>
#include <QGuiApplication>

namespace NativeExtras {

TouchActivity::TouchActivity(std::function<void(bool)> changed, QObject *parent)
    : QObject(parent), m_changed(std::move(changed))
{
    qGuiApp->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
                if (state != Qt::ApplicationActive)
                    setActive(false);
            });
}

bool TouchActivity::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate: // other fingers may come and go; also a touch from before
        if (watched->isWindowType())
            setActive(true);
        break;
    case QEvent::TouchEnd: // the last finger
    case QEvent::TouchCancel:
        if (watched->isWindowType())
            setActive(false);
        break;
    default:
        break;
    }
    return false;
}

void TouchActivity::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    m_changed(active);
}

} // namespace NativeExtras
