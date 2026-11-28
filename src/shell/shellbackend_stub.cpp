// SPDX-License-Identifier: BSD-3-Clause
// Platforms without a native backend of the shell: AppShell uses the Qt Quick backend.
#include "shellbackend_p.h"

namespace NativeExtras {

bool platformShellBackendAvailable()
{
    return false;
}

std::unique_ptr<ShellBackend> createPlatformShellBackend(AppShell *shell)
{
    return createQuickShellBackend(shell);
}

} // namespace NativeExtras
