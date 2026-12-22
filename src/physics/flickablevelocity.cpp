// SPDX-License-Identifier: BSD-3-Clause
#include "flickablevelocity_p.h"

#include <QtQuick/private/qquickflickable_p_p.h>

namespace NativeExtras {

void setFlickableVelocity(QObject *target, Qt::Orientation axis, double velocity)
{
    auto *flickable = qobject_cast<QQuickFlickable *>(target);
    if (!flickable)
        return;
    QQuickFlickablePrivate *d = QQuickFlickablePrivate::get(flickable);
    QQuickFlickablePrivate::AxisData &data = axis == Qt::Vertical ? d->vData : d->hData;
    // as Qt sets it itself (QQuickFlickablePrivate::handleReleaseEvent): what the velocity's
    // timeline still holds for it would set it again
    d->velocityTimeline.reset(data.smoothVelocity);
    data.smoothVelocity.setValue(velocity); // tells verticalVelocity or horizontalVelocity
}

} // namespace NativeExtras
