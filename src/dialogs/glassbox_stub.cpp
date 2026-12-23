// SPDX-License-Identifier: BSD-3-Clause
// Platforms without the system's glass: GlassBox.nativeAvailable is false, and only the
// Qt Quick backend shows a box.
#include "glassboxbackend_p.h"

namespace NativeExtras {

bool platformGlassBoxAvailable()
{
    return false;
}

std::unique_ptr<GlassBoxBackend> createPlatformGlassBoxBackend()
{
    return nullptr;
}

} // namespace NativeExtras
