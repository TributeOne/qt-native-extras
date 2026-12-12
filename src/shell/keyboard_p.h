// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: the platform part of Keyboard (keyboard_ios.mm; elsewhere keyboard_stub.cpp,
// which follows QInputMethod).

namespace NativeExtras {

class Keyboard;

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
