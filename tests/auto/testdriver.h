// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QQuickItem>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

// What Main.qml of the test host calls to start the tests (physicstest.cpp, routetest.cpp).
// The items are passed as QQuickItem so that this module's QML types do not depend on the
// other modules' type information.
class TestDriver : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // scroller: a BouncingScroller; false if it is none or a scenario could not be written
    Q_INVOKABLE bool runPhysicsTest(QQuickItem *scroller, const QString &scenario,
                                    const QString &outPath);
    // navigator: a PageNavigator of the window under test
    Q_INVOKABLE bool runRouteTest(QQuickItem *navigator, const QString &scenario,
                                  const QString &outPath);
    // a back swipe on the navigator's top page in real time, through real touch events
    Q_INVOKABLE void backSwipe(QQuickItem *navigator, qreal distance = 260, int durationMs = 250);
};

} // namespace NativeExtras
