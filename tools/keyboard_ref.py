#!/usr/bin/env python3
# Derived from the Flutter engine (https://github.com/flutter/flutter), Copyright 2013 The
# Flutter Authors. All rights reserved. Used under the BSD 3-Clause License, and from its
# third_party/spring_animation, Copyright (c) Meta Platforms, Inc. and affiliates, used under
# the MIT License; see THIRD_PARTY_NOTICES.md. The rest of this project is licensed under the
# BSD 3-Clause License (see LICENSE).
"""Reference port of how Flutter's iOS engine follows the software keyboard (standard library only).

Flutter 3.47.9, engine sources (engine/src/flutter/...):
  shell/platform/darwin/ios/framework/Source/FlutterKeyboardInsetManager.mm
      handleKeyboardNotification (:41-89), shouldIgnoreKeyboardNotification (:91-123),
      calculateKeyboardAttachMode (:139-188), calculateKeyboardInset (:226-247),
      handleKeyboardAnimationCallbackWithTargetTime (:349-383)
  third_party/spring_animation/spring_animation.mm
      SpringAnimation, itself derived from React Native's SpringAnimation.js

Not ported: the multitasking adjustment for Slide Over on iPad (:197-224) and the check for
another view controller's notification (:125-137); Flutter's inset is in physical pixels,
this one in points (logical pixels).

The C++ port (src/shell/keyboardinset.cpp) is checked against this file by
tests/auto/keyboardtest.cpp, whose tables come from the commands below.

Usage:
  python3 tools/keyboard_ref.py spring --from 0 --to 336 [--stiffness 1000 --damping 500
                                       --mass 3 --velocity 0] [--dt 8.333] [--duration 500]
      prints t_ms,value of the keyboard's spring
  python3 tools/keyboard_ref.py mode --frame X Y W H --screen W H [--hide] [--change]
      prints the keyboard mode (docked, floating, hidden) or "ignored"
  python3 tools/keyboard_ref.py inset --frame X Y W H --view X Y W H [--screen W H]
      prints the inset a docked keyboard gives the view
"""

import argparse
import math


class SpringAnimation:
    """spring_animation.mm: initWithStiffness:... and curveFunction:"""

    def __init__(self, stiffness, damping, mass, initial_velocity, from_value, to_value):
        self.from_value = from_value
        self.to_value = to_value
        self.zeta = damping / (2 * math.sqrt(stiffness * mass))  # damping ratio
        self.omega0 = math.sqrt(stiffness / mass)
        # NaN for zeta > 1, as in the original; only the branch for zeta < 1 uses it
        self.omega1 = self.omega0 * math.sqrt(1.0 - self.zeta * self.zeta) \
            if self.zeta <= 1 else float("nan")
        self.v0 = -initial_velocity

    def curve(self, t):
        x0 = self.to_value - self.from_value
        if self.zeta < 1:
            envelope = math.exp(-self.zeta * self.omega0 * t)
            return self.to_value - envelope * (
                ((self.v0 + self.zeta * self.omega0 * x0) / self.omega1) * math.sin(self.omega1 * t)
                + x0 * math.cos(self.omega1 * t))
        # the original's "critically damped" branch, also taken when overdamped
        envelope = math.exp(-self.omega0 * t)
        return self.to_value - envelope * (x0 + (self.v0 + self.omega0 * x0) * t)


def is_empty(r):
    return r[2] <= 0 or r[3] <= 0


def intersection(a, b):
    x0, y0 = max(a[0], b[0]), max(a[1], b[1])
    x1, y1 = min(a[0] + a[2], b[0] + b[2]), min(a[1] + a[3], b[1] + b[3])
    if x1 <= x0 or y1 <= y0:
        return (0.0, 0.0, 0.0, 0.0)
    return (x0, y0, x1 - x0, y1 - y0)


def ignored(frame, hide, change):
    """shouldIgnoreKeyboardNotification, without the other-app/other-view checks"""
    if hide:
        return False
    return change and tuple(frame) == (0, 0, 0, 0)


def mode(frame, screen_w, screen_h, hide):
    """calculateKeyboardAttachMode, without the multitasking adjustment"""
    if hide:
        return "hidden"
    if tuple(frame) == (0, 0, 0, 0):
        return "floating"
    if is_empty(frame):
        return "hidden"
    screen = (0.0, 0.0, screen_w, screen_h)
    inter = intersection(frame, screen)
    if round(inter[3]) > 0 and inter[2] > 0:
        if round(frame[1] + frame[3]) < screen_h:
            return "floating"
        return "docked"
    return "hidden"


def inset(frame, view, keyboard_mode="docked"):
    """calculateKeyboardInset, in points"""
    if keyboard_mode != "docked":
        return 0.0
    return intersection(frame, view)[3]


def _fmt(v):
    return ("%.9f" % v).rstrip("0").rstrip(".")


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("spring")
    s.add_argument("--from", dest="from_value", type=float, required=True)
    s.add_argument("--to", type=float, required=True)
    s.add_argument("--stiffness", type=float, default=1000.0)
    s.add_argument("--damping", type=float, default=500.0)
    s.add_argument("--mass", type=float, default=3.0)
    s.add_argument("--velocity", type=float, default=0.0)
    s.add_argument("--dt", type=float, default=1000.0 / 120.0, help="ms")
    s.add_argument("--duration", type=float, default=500.0, help="ms")
    m = sub.add_parser("mode")
    m.add_argument("--frame", type=float, nargs=4, required=True)
    m.add_argument("--screen", type=float, nargs=2, required=True)
    m.add_argument("--hide", action="store_true")
    m.add_argument("--change", action="store_true",
                   help="the notification is UIKeyboardWillChangeFrameNotification")
    i = sub.add_parser("inset")
    i.add_argument("--frame", type=float, nargs=4, required=True)
    i.add_argument("--view", type=float, nargs=4, required=True)
    i.add_argument("--screen", type=float, nargs=2)
    a = p.parse_args()

    if a.cmd == "spring":
        spring = SpringAnimation(a.stiffness, a.damping, a.mass, a.velocity, a.from_value, a.to)
        print("t_ms,value")
        k = 0
        while k * a.dt <= a.duration + 1e-9:
            t_ms = k * a.dt
            print("%s,%s" % (_fmt(t_ms), _fmt(spring.curve(t_ms / 1000.0))))
            k += 1
    elif a.cmd == "mode":
        if ignored(a.frame, a.hide, a.change):
            print("ignored")
        else:
            print(mode(a.frame, a.screen[0], a.screen[1], a.hide))
    else:
        km = mode(a.frame, a.screen[0], a.screen[1], False) if a.screen else "docked"
        print(_fmt(inset(a.frame, a.view, km)))


if __name__ == "__main__":
    main()
