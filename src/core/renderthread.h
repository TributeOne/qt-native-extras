// SPDX-License-Identifier: BSD-3-Clause
#pragma once

namespace NativeExtras {

// Qt Quick's render threads in the scheduling class of the main thread, user-interactive, on
// iOS and macOS. Off by default: an app asks for it, linking a module changes nothing.
//
//   int main(int argc, char *argv[])
//   {
//       NativeExtras::setInteractiveRenderThreadEnabled(true);
//       QGuiApplication app(argc, argv);
//
// Qt starts the render thread of its threaded render loop without a quality-of-service
// class, so it runs in the default one, below the main thread that prepares its frames. While
// enabled, each render thread raises itself to user-interactive
// (QThread::setServiceLevel(QThread::QualityOfService::High)) when it renders its first frame:
// every QQuickWindow of the application, also windows made later, and again on a render thread
// that Qt makes anew for a window that was hidden and shown. Nothing changes under the basic
// render loop, which renders on the main thread, and never the main thread itself. The class
// is never lowered, and user-interactive is the main thread's own, so a render thread never
// ranks above it (decision 0046).
//
// Callable before or after the application object, from the main thread. Disabling stops
// the raising of render threads from then on; a thread already raised keeps its class until it
// ends, so this is a choice made once at start, not a switch for run time.
//
// Other platforms: the call does nothing and isInteractiveRenderThreadEnabled() stays false.
void setInteractiveRenderThreadEnabled(bool enabled);
bool isInteractiveRenderThreadEnabled();

} // namespace NativeExtras
