// SPDX-License-Identifier: BSD-3-Clause
// Platforms other than Apple's: nothing to raise. Qt's QThread::setServiceLevel() does nothing
// on Linux and Android, but on Windows its High turns off the power throttling of the thread,
// which is not what decision 0046 is about.
#include "renderthread_p.h"

namespace NativeExtras {

RenderThreadRaiser::Raise platformRaise() { return {}; }

int currentThreadClass() { return -1; }

} // namespace NativeExtras
