// SPDX-License-Identifier: BSD-3-Clause
#include "testdriver.h"

#include "physicstest.h"
#include "routetest.h"

#include "bouncingscroller.h"
#include "pagenavigator.h"

namespace NativeExtras {

bool TestDriver::runPhysicsTest(QQuickItem *scroller, const QString &scenario,
                                const QString &outPath)
{
    return NativeExtras::runPhysicsTest(qobject_cast<BouncingScroller *>(scroller), scenario,
                                        outPath);
}

bool TestDriver::runRouteTest(QQuickItem *navigator, const QString &scenario,
                              const QString &outPath)
{
    return NativeExtras::runRouteTest(qobject_cast<PageNavigator *>(navigator), scenario, outPath);
}

void TestDriver::backSwipe(QQuickItem *navigator, qreal distance, int durationMs)
{
    sendBackSwipe(qobject_cast<PageNavigator *>(navigator), distance, durationMs);
}

} // namespace NativeExtras
