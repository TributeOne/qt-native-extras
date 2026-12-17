// SPDX-License-Identifier: BSD-3-Clause
// Platforms without a loupe of the system for text drawn by Qt: TextLoupe.supported is false.
#include "textloupe_p.h"

namespace NativeExtras {

bool platformTextLoupeAvailable()
{
    return false;
}

std::unique_ptr<TextLoupeBackend> createPlatformTextLoupeBackend()
{
    return nullptr;
}

} // namespace NativeExtras
