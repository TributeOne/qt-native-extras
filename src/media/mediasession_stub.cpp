// SPDX-License-Identifier: BSD-3-Clause
// Platforms without a backend of the media session: MediaSession.available is false and a
// session does nothing.
#include "mediasessionbackend_p.h"

namespace NativeExtras {

std::unique_ptr<MediaSessionBackend> createPlatformMediaSessionBackend()
{
    return nullptr;
}

} // namespace NativeExtras
