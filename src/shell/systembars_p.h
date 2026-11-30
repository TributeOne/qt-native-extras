// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what the shell asks of the system's own bars (systembars_android.cpp; nothing
// elsewhere, systembars_stub.cpp).

namespace NativeExtras {

// The status bar's icons and text over the app's window: light ones for a dark bar below
// them, dark ones for a light bar. Qt chooses them by the system's color scheme, which says
// nothing about the color of a bar the app draws there (the Material style's tool bar is
// dark in the light scheme).
void setStatusBarForegroundLight(bool light);

} // namespace NativeExtras
