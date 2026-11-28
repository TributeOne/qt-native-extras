// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private (iOS): VoiceOver fixes on the Qt side while the native bars are shown, see
// shellaccessibility_ios.mm.

namespace NativeExtras {

class AppShell;

// Installs the fixes on Qt's accessibility classes (once per process; they stay) and names
// the shell whose insets bound the visible part of a list; null when its bars are gone.
void setAccessibilityShell(AppShell *shell);

} // namespace NativeExtras
