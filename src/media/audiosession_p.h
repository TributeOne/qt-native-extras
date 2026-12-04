// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what a platform implements for AudioSession (audiosession_<platform>). Every
// function is safe from any thread.

#include "audiosession.h"

#include <functional>

namespace NativeExtras::AudioSessionPlatform {

AudioSession::Result setCategory(AudioSession::Mixing mixing);
AudioSession::Result activate();
bool isOtherAudioPlaying();
std::optional<double> outputVolume();

// Calls `handler` at each reset of the system's media services, on any thread, for as long
// as the process runs. Called once.
void observeMediaServicesReset(std::function<void()> handler);
// Calls `handler` with the output volume now and at each change, on any thread, for as
// long as the process runs. Called once.
void observeOutputVolume(std::function<void(double)> handler);

} // namespace NativeExtras::AudioSessionPlatform
