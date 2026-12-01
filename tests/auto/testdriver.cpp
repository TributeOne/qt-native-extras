// SPDX-License-Identifier: BSD-3-Clause
#include "testdriver.h"

#include "physicstest.h"
#include "routetest.h"
#include "testshellbackend.h"

#include "platformscroller.h"
#include "pagenavigator.h"

#include <QQuickWindow>

namespace NativeExtras {

bool TestDriver::runPhysicsTest(QQuickItem *scroller, const QString &scenario,
                                const QString &outPath)
{
    // without the host's bars (testshellbackend.h); they stay away, the host quits after
    // the test
    if (scroller && scroller->window()) {
        if (auto *shell = scroller->window()->findChild<AppShell *>())
            TestShellBackend::install(shell);
    }
    return NativeExtras::runPhysicsTest(qobject_cast<PlatformScroller *>(scroller), scenario,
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
