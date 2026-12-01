// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QString>

namespace NativeExtras {

class BouncingScroller;

// runs a scroll physics scenario (or "all", or "live-fling" or "clamping-live-fling", which
// quit the app when they are done) on the scroller and writes CSV to outPath (a directory
// for "all"); see physicstest.cpp
bool runPhysicsTest(BouncingScroller *scroller, const QString &scenario, const QString &outPath);

} // namespace NativeExtras
