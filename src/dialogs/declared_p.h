// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: where an object of the module that an app declares (an Alert, a GlassBox)
// belongs, by its place in the object tree.

#include <QObject>
#include <QQmlContext>
#include <QQuickItem>

namespace NativeExtras {

// The item `object` belongs to: its first ancestor that is an item in a window. An ancestor
// may be in no window: an object declared in a container's own content, or in a popup that
// is closed, belongs to the window further up.
QQuickItem *declaredAnchorOf(const QObject *object);

// The QML context a Qt Quick backend makes its items in: that of the object of the app that
// asks (one declared in QML has one), else that of the anchor. Not the anchor's first: an
// object declared in a Page of Qt Quick Controls has the page's content item above it,
// which is made in C++ and has no context. Null: neither has one.
QQmlContext *declaredContextOf(const QObject *owner, const QQuickItem *anchor);

} // namespace NativeExtras
