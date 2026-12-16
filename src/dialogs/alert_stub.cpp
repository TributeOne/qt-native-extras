// SPDX-License-Identifier: BSD-3-Clause
// Platforms without the system's alerts: Alert.nativeAvailable is false, and every alert is
// shown by Qt Quick Controls.
#include "alertbackend_p.h"

namespace NativeExtras {

bool platformAlertAvailable()
{
    return false;
}

std::unique_ptr<AlertBackend> createPlatformAlertBackend()
{
    return nullptr;
}

} // namespace NativeExtras
