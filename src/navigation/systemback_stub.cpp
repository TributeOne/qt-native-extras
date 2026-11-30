// SPDX-License-Identifier: BSD-3-Clause
#include "systemback_p.h"

namespace NativeExtras {

// no system back to listen to; the back key, where a platform has one, comes through Qt
bool systemBackCallbackAvailable()
{
    return false;
}

void setSystemBackCallbackEnabled(SystemBack *, bool) { }

void releaseSystemBackCallback() { }

} // namespace NativeExtras
