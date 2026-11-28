// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QString>
#include <QtGlobal>

namespace NativeExtras {

class PageNavigator;

// runs a page transition scenario (or "all") on the window of `navigator` and writes CSV to
// outPath (a directory for "all"); see routetest.cpp for what the window has to offer
bool runRouteTest(PageNavigator *navigator, const QString &scenario, const QString &outPath);

// a back swipe on the navigator's top page through real QTouchEvents in real time: down at
// x = 5, moves every 8 ms over `distance` lp in `durationMs`, then up. Returns at once.
void sendBackSwipe(PageNavigator *navigator, qreal distance, int durationMs);

} // namespace NativeExtras
