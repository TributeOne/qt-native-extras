// SPDX-License-Identifier: BSD-3-Clause
// Platforms without an audio session of the app: every call answers ok and does nothing,
// and there is no output volume to read.
#include "audiosession_p.h"

namespace NativeExtras::AudioSessionPlatform {

AudioSession::Result setCategory(AudioSession::Mixing)
{
    return {};
}

AudioSession::Result activate()
{
    return {};
}

bool isOtherAudioPlaying()
{
    return false;
}

std::optional<double> outputVolume()
{
    return std::nullopt;
}

void observeMediaServicesReset(std::function<void()>) { }

void observeOutputVolume(std::function<void(double)>) { }

} // namespace NativeExtras::AudioSessionPlatform
