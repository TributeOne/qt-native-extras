// SPDX-License-Identifier: BSD-3-Clause
#pragma once

class QScreen;

namespace NativeExtras {

// The display's high refresh rate (120 Hz on ProMotion iPhones and iPads) for Qt's
// rendering. Off by default: an app asks for it, linking a module changes nothing.
//
//   int main(int argc, char *argv[])
//   {
//       NativeExtras::setHighRefreshRateEnabled(true); // before the application object
//       QGuiApplication app(argc, argv);
//
// iOS: Qt 6.11 drives its windows from a CADisplayLink without a preferredFrameRateRange,
// which iOS serves at 60 Hz. While enabled, every CADisplayLink of the process is asked
// for 80 to 120 Hz at the moment it is added to a run loop. Qt adds its link while the
// QGuiApplication is constructed, so call this before that; a later call does not reach
// Qt's link and only warns. On iPhone the app's Info.plist also needs
// CADisableMinimumFrameDurationOnPhone set to true, without which iOS caps every link at
// 60 Hz (a warning says so if it is missing).
//
// A finger's moves come at the display's rate, too: iOS delivers them at 60 Hz unless a
// display link runs at the higher one, and Qt pauses its own between the moves. While
// enabled, and only on displays faster than 60 Hz, an empty display link runs for as long as
// a finger is down. Without it a drag shows 60 pictures a second where a fling shows 120.
//
// The first pictures after the app became active come at the full rate, too: for 2.4 s from
// then, and before the first window is shown, the layers Qt Quick draws into are not opaque.
// iOS would otherwise show them in a way that leaves 80 pictures a second for the first half
// second. The same for 1.1 s from each time the keyboard comes or goes, as a page that moves with
// it dropped to that rate now and then. Again only on displays faster than 60 Hz. A window with
// an alpha channel keeps it.
//
// Enabled before the application object, the first display link added afterwards (Qt's) is
// also remembered for FrameClock (frameclock.h), which takes its frame time from it; enabled
// later, the clock follows the wall clock.
//
// Disabling stops the requests for display links added from then on. A link that was
// already asked keeps its range, and Qt's link lives as long as the app, so this is a
// choice made once at start, not a switch for run time.
//
// Other platforms: nothing to ask for (Qt renders at the display's rate there); the call
// does nothing and isHighRefreshRateEnabled() stays false.
//
// Call from the main thread.
void setHighRefreshRateEnabled(bool enabled);
bool isHighRefreshRateEnabled();

// The time from one frame of Qt to the next on this screen, in ms, as far as the settings
// say: iOS may still run the display slower, for instance in Low Power Mode.
double frameInterval(const QScreen *screen);

} // namespace NativeExtras
