// SPDX-License-Identifier: BSD-3-Clause
#include "declared_p.h"

#include <QQmlEngine>

namespace NativeExtras {

QQuickItem *declaredAnchorOf(const QObject *object)
{
    for (QObject *above = object->parent(); above; above = above->parent()) {
        if (auto *item = qobject_cast<QQuickItem *>(above); item && item->window())
            return item;
    }
    return nullptr;
}

QQmlContext *declaredContextOf(const QObject *owner, const QQuickItem *anchor)
{
    if (QQmlContext *context = owner ? qmlContext(owner) : nullptr)
        return context;
    return anchor ? qmlContext(anchor) : nullptr;
}

} // namespace NativeExtras
