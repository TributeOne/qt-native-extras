// SPDX-License-Identifier: BSD-3-Clause
// Platforms where an app cannot set the system's volume.
#include "systemvolume.h"

namespace NativeExtras {

bool SystemVolume::set(double)
{
    return false;
}

} // namespace NativeExtras
