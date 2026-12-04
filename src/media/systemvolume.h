// SPDX-License-Identifier: BSD-3-Clause
#pragma once

namespace NativeExtras {

// Sets the system's output volume, for an app that another device controls and whose
// volume the hardware buttons have to move as well. Reading and observing the volume is
// AudioSession's (outputVolume(), outputVolumeChanged()). See docs/media.md.
//
// iOS has no interface for this. The call moves the slider inside an MPVolumeView that the
// module keeps in the app's window, out of sight. That is not documented by Apple and has
// changed between iOS versions: it can stop working with any of them. Use it knowing that,
// and take the result from AudioSession::outputVolumeChanged(), not from the call.
//
// Everywhere else the call does nothing and answers false.
//
// Call from the main thread.
class SystemVolume
{
public:
    // volume: 0 to 1. False: there was nothing to move (no window yet, no slider in the
    // system's view, or a platform without this).
    static bool set(double volume);
};

} // namespace NativeExtras
