// SPDX-License-Identifier: BSD-3-Clause
// Derived from the Flutter engine (https://github.com/flutter/flutter): a C++ port of how
// Flutter 3.47.9 follows the iOS software keyboard (FlutterKeyboardInsetManager.mm) and of
// the spring it evaluates for it (third_party/spring_animation).
// Copyright 2013 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License. spring_animation: Copyright (c) Meta Platforms, Inc. and affiliates, used under
// the MIT License. See THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part
// of this project (BSD-3-Clause, see LICENSE).
#pragma once

#include <QRectF>
#include <QSizeF>
#include <QtGlobal>

#include <optional>

namespace NativeExtras {

// The parameters of the CASpringAnimation UIKit gives a view animated along with the
// keyboard (on iPhone mass 3, stiffness 1000, damping 500, initial velocity 0)
struct KeyboardSpring
{
    double stiffness = 0;
    double damping = 0;
    double mass = 0;
    double initialVelocity = 0;
};

// spring_animation.mm: SpringAnimation, curveFunction:
class KeyboardSpringCurve
{
public:
    KeyboardSpringCurve(const KeyboardSpring &spring, double fromValue, double toValue);

    double valueAt(double seconds) const;
    double toValue() const { return m_to; }
    void setToValue(double to) { m_to = to; }

private:
    double m_from;
    double m_to;
    double m_zeta;
    double m_omega0;
    double m_omega1;
    double m_v0;
};

enum class KeyboardNotification { WillShow, WillHide, WillChangeFrame };
enum class KeyboardMode { Docked, Floating, Hidden };

// shouldIgnoreKeyboardNotification: a frame change with an all-zero frame (the keyboard is
// being dragged). The checks for another app's or another view's keyboard are the caller's.
bool keyboardNotificationIgnored(KeyboardNotification notification, const QRectF &endFrame);
// calculateKeyboardAttachMode, from the end frame in screen coordinates. The adjustment for
// Slide Over on iPad is not ported.
KeyboardMode keyboardMode(KeyboardNotification notification, const QRectF &endFrame,
                          const QSizeF &screen);
// calculateKeyboardInset: the height of the part of the view the keyboard covers; only a
// docked keyboard has one. Both rectangles in the same coordinates (points).
qreal keyboardInset(const QRectF &endFrame, const QRectF &view, KeyboardMode mode);

// Not from Flutter: whose keyboard it is (keyboard.h). None: nothing that takes text has
// the focus. OwnWindow: a window of the app's own on the screen. HostedWindow: a window in a
// native container, which keeps it above the keyboard. SystemView: a view of the system,
// which the system keeps above it.
enum class KeyboardOwner { None, OwnWindow, HostedWindow, SystemView };
// The inset a keyboard is to its owner: keyboardInset() of the owner's window `view` for a
// window of the app's own, 0 for every other owner.
qreal keyboardInsetOf(KeyboardOwner owner, const QRectF &endFrame, const QRectF &view,
                      KeyboardMode mode);
// The focus went elsewhere while the keyboard stays, without a notification: the inset for
// the new owner, by the same rule. Nothing while no keyboard is shown, and nothing while
// nothing that takes text has the focus: the keyboard is about to go then, and its
// notification moves the inset along with it.
std::optional<qreal> keyboardInsetAfterFocusChange(KeyboardOwner owner, const QRectF &endFrame,
                                                   const QRectF &view, KeyboardMode mode);

// handleKeyboardNotification's decisions and the inset per frame
// (handleKeyboardAnimationCallbackWithTargetTime). The platform animates a hidden view along
// with the keyboard: if UIKit gives that animation as a spring, the inset is the spring's
// value at the frame's time; otherwise the platform samples the view's presentation layer.
class KeyboardInsetAnimation
{
public:
    enum class Action {
        None, // nothing to do (same target, or a running sampled animation goes on)
        Jump, // the inset is at its target at once (the keyboard went away without animation)
        Start, // start the platform's animation; then setSpring() or sampled values
        Retarget, // the running spring got a new end value
    };

    // a started animation takes its start time from its first tick
    Action change(qreal target, KeyboardMode mode, double durationSeconds, bool showing);
    // the running animation is a spring (setUpKeyboardSpringAnimationIfNeeded)
    void setSpring(const KeyboardSpring &spring);
    // the inset at a frame's time; `sampled` is the platform's value when there is no spring
    qreal tick(double timeMs, std::optional<qreal> sampled = std::nullopt);
    // the platform's animation ended without being replaced by another one: the inset is
    // its target (ensureViewportMetricsIsCorrect)
    void finish(quint64 generation);

    bool isRunning() const { return m_running; }
    bool hasSpring() const { return m_spring.has_value(); }
    quint64 generation() const { return m_generation; }
    qreal value() const { return m_value; }
    qreal target() const { return m_target; }

private:
    std::optional<KeyboardSpringCurve> m_spring;
    qreal m_value = 0;
    qreal m_target = 0;
    qreal m_from = 0;
    double m_startMs = 0;
    bool m_startPending = false;
    quint64 m_generation = 0;
    bool m_showing = false;
    bool m_running = false;
};

} // namespace NativeExtras
