# Third-party notices

This project is licensed under the BSD 3-Clause License (see `LICENSE`). The parts listed
here come from other projects and keep their own copyright.

## Flutter

Parts of this project are ports of the Flutter framework (https://github.com/flutter/flutter,
version 3.41.7): its iOS scroll physics, scroll gestures and `CupertinoPageRoute` page
transition, re-implemented in C++/QML and in a Python reference. The following files are
derived from Flutter and carry a header saying so:

- `src/physics/flutterphysics.h`, `src/physics/flutterphysics.cpp`
- `src/physics/platformscroller.h`, `src/physics/platformscroller.cpp`
- `src/physics/editmenu_p.h`, `src/physics/editmenu.cpp` (version 3.47.9)
- `src/physics/texttaps_p.h`, `src/physics/texttaps.cpp` (version 3.47.9)
- `src/navigation/flutterroute.h`, `src/navigation/flutterroute.cpp`
- `src/navigation/pagenavigator.h`, `src/navigation/pagenavigator.cpp`
- `src/navigation/heldpresses_p.h`, `src/navigation/heldpresses.cpp` (version 3.47.9)
- `src/navigation/RouteFrame.qml`
- `tools/flutter_ref.py`
- `docs/flutter-reference.md` (a description of Flutter's behavior with source references)

The physics files, the Python reference and the reference document also cover Flutter's
Android scroll behavior (`ClampingScrollPhysics`, `ClampingScrollSimulation`, the plain
`VelocityTracker` and the stretch of `StretchingOverscrollIndicator`). Flutter's source
states that the constants of that fling and of that stretch come from Android's
`OverScroller.java` and `EdgeEffect.java` (Android Open Source Project); they were taken
here from Flutter, not from Android.

The navigation files above also hold a port of Flutter's page transition on Android: the
transition of `MaterialPageRoute` (`FadeForwardsPageTransitionsBuilder`) and its predictive
back transition (`PredictiveBackPageTransitionsBuilder`).

The software keyboard's inset follows the Flutter engine (version 3.47.9): how its iOS
embedding animates the inset along with the keyboard
(`shell/platform/darwin/ios/framework/Source/FlutterKeyboardInsetManager.mm`). Derived from
it, with a header saying so:

- `src/shell/keyboardinset_p.h`, `src/shell/keyboardinset.cpp`
- `tools/keyboard_ref.py`

`src/core/refreshrate_ios.mm` follows the same engine in how it keeps touches at the
display's rate (`FlutterViewController.mm`, touch events rate correction).

The system's text size follows the engine at version 3.41.7: the factor its iOS embedding
derives from Dynamic Type (`FlutterViewController.mm`, `textScaleFactor`, lines 2288-2345) and
how it tells an app extension (`FlutterSharedApplication.mm`, lines 16-31). Derived from it,
with a header saying so:

- `src/text/textscale_p.h` (the table of body sizes)
- `src/text/textscale_ios.mm` (UIKit's steps and the app extension check)

The engine carries the same license with the copyright line "Copyright 2013 The Flutter
Authors. All rights reserved." The keyboard's files also hold a port of the engine's
`third_party/spring_animation`, see the next section.

Flutter is distributed under the following license:

```
Copyright 2014 The Flutter Authors. All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

    * Redistributions of source code must retain the above copyright
      notice, this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above
      copyright notice, this list of conditions and the following
      disclaimer in the documentation and/or other materials provided
      with the distribution.
    * Neither the name of Google Inc. nor the names of its
      contributors may be used to endorse or promote products derived
      from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## spring_animation (React Native)

`src/shell/keyboardinset_p.h`, `src/shell/keyboardinset.cpp` and `tools/keyboard_ref.py`
port the spring curve of the Flutter engine's `third_party/spring_animation`
(`spring_animation.mm`), which is derived from React Native's
`Libraries/Animated/animations/SpringAnimation.js`. It is distributed under the following
license:

```
MIT License

Copyright (c) Meta Platforms, Inc. and affiliates.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Qt

This project builds against Qt 6 (https://www.qt.io), which is not included in this
repository. Qt is available under commercial licenses and under open-source licenses
(LGPLv3, GPLv2/GPLv3 depending on the module); see https://www.qt.io/licensing/ and the
license files of your Qt installation. `tests/auto/ios/Info.plist.in` is based on the
`Info.plist.app.in` template shipped with Qt 6.11.

## Generated assets

The test tones of the test host are generated by `tools/make_tones.py` at configure time,
into the build directory. They are original to this project and covered by its license.
