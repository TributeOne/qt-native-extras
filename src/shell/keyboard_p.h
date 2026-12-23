// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: the platform part of Keyboard (keyboard_ios.mm; elsewhere keyboard_stub.cpp,
// which follows QInputMethod).

class QWindow;

namespace NativeExtras {

class Keyboard;

// A window in a native container, which keeps it above the keyboard: its keyboard is no inset
// (keyboard.h). Such a window says so itself, with the dynamic property
// "_nativeextras_hosted" set to true (NativeExtras.Dialogs' hosted content does; the modules
// do not link each other). Not every child of a foreign window is one: an app's main Qt
// window may lie in a native UI.
bool keyboardWindowIsHosted(const QWindow *window);

class KeyboardBackend
{
public:
    // the Keyboard that gets the platform's changes; one at a time (the last attached),
    // nullptr when it goes
    static void attach(Keyboard *keyboard);
    static void detach(Keyboard *keyboard);
    // Qt's window scroll on iOS on or off
    static void setFollowsCursor(bool follows);

private:
    class Platform; // the backend file's own part, with this class's access to Keyboard
};

} // namespace NativeExtras
