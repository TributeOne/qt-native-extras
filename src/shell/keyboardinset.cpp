// SPDX-License-Identifier: BSD-3-Clause
// Derived from the Flutter engine (https://github.com/flutter/flutter): a C++ port of how
// Flutter 3.47.9 follows the iOS software keyboard (FlutterKeyboardInsetManager.mm) and of
// the spring it evaluates for it (third_party/spring_animation).
// Copyright 2013 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License. spring_animation: Copyright (c) Meta Platforms, Inc. and affiliates, used under
// the MIT License. See THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part
// of this project (BSD-3-Clause, see LICENSE).
// Reference: tools/keyboard_ref.py, compared in tests/auto/keyboardtest.cpp.
#include "keyboardinset_p.h"

#include <cmath>

namespace NativeExtras {

// spring_animation.mm:26-44
KeyboardSpringCurve::KeyboardSpringCurve(const KeyboardSpring &spring, double fromValue,
                                         double toValue)
    : m_from(fromValue)
    , m_to(toValue)
    , m_zeta(spring.damping / (2 * std::sqrt(spring.stiffness * spring.mass)))
    , m_omega0(std::sqrt(spring.stiffness / spring.mass))
    , m_omega1(m_omega0 * std::sqrt(1.0 - m_zeta * m_zeta)) // NaN when overdamped, unused
    , m_v0(-spring.initialVelocity)
{
}

// spring_animation.mm:46-62
double KeyboardSpringCurve::valueAt(double t) const
{
    const double x0 = m_to - m_from;
    if (m_zeta < 1) {
        const double envelope = std::exp(-m_zeta * m_omega0 * t);
        const double sine = (m_v0 + m_zeta * m_omega0 * x0) / m_omega1;
        return m_to - envelope * (sine * std::sin(m_omega1 * t) + x0 * std::cos(m_omega1 * t));
    }
    // the original's "critically damped" solution; UIKit's keyboard spring is overdamped
    // (damping ratio 4.6) and takes this branch too, as in Flutter
    const double envelope = std::exp(-m_omega0 * t);
    return m_to - envelope * (x0 + (m_v0 + m_omega0 * x0) * t);
}

// FlutterKeyboardInsetManager.mm:91-123 (the frame part)
bool keyboardNotificationIgnored(KeyboardNotification notification, const QRectF &endFrame)
{
    if (notification == KeyboardNotification::WillHide)
        return false;
    return notification == KeyboardNotification::WillChangeFrame && endFrame == QRectF();
}

// FlutterKeyboardInsetManager.mm:139-188
KeyboardMode keyboardMode(KeyboardNotification notification, const QRectF &endFrame,
                          const QSizeF &screen)
{
    if (notification == KeyboardNotification::WillHide)
        return KeyboardMode::Hidden;
    // an all-zero frame is a shortcuts bar dropped after a drag
    if (endFrame == QRectF())
        return KeyboardMode::Floating;
    if (endFrame.isEmpty())
        return KeyboardMode::Hidden;
    const QRectF intersection = endFrame & QRectF(QPointF(0, 0), screen);
    if (std::round(intersection.height()) > 0 && intersection.width() > 0) {
        // custom keyboards may be off by a fraction of a point
        if (std::round(endFrame.bottom()) < screen.height())
            return KeyboardMode::Floating;
        return KeyboardMode::Docked;
    }
    return KeyboardMode::Hidden;
}

// FlutterKeyboardInsetManager.mm:226-247
qreal keyboardInset(const QRectF &endFrame, const QRectF &view, KeyboardMode mode)
{
    if (mode != KeyboardMode::Docked)
        return 0;
    return (endFrame & view).height();
}

// FlutterKeyboardInsetManager.mm:41-89 with startKeyBoardAnimation (:249-315) and
// hideKeyboardImmediately (:317-329)
qreal keyboardInsetOf(KeyboardOwner owner, const QRectF &endFrame, const QRectF &view,
                      KeyboardMode mode)
{
    return owner == KeyboardOwner::OwnWindow ? keyboardInset(endFrame, view, mode) : 0;
}

std::optional<qreal> keyboardInsetAfterFocusChange(KeyboardOwner owner, const QRectF &endFrame,
                                                   const QRectF &view, KeyboardMode mode)
{
    if (mode == KeyboardMode::Hidden || owner == KeyboardOwner::None)
        return std::nullopt;
    return keyboardInsetOf(owner, endFrame, view, mode);
}

KeyboardInsetAnimation::Action KeyboardInsetAnimation::change(qreal target, KeyboardMode mode,
                                                              double durationSeconds,
                                                              bool showing)
{
    // A keyboard shown before a password manager's prompt hides at once with duration 0
    if (mode == KeyboardMode::Hidden && target == 0 && durationSeconds == 0) {
        m_running = false;
        m_spring.reset();
        ++m_generation;
        m_target = 0;
        m_value = 0;
        return Action::Jump;
    }
    if (m_target == target)
        return Action::None;
    m_target = target;

    // a change in the direction of the running animation lets it go on to the new target
    const bool compounding = m_showing == showing && m_running;
    m_showing = showing;
    if (!compounding) {
        m_spring.reset();
        m_from = m_value;
        // Flutter takes the notification's time; the first tick is the first frame the
        // animation can show, and its time is on the frame clock whatever that clock's
        // source is
        m_startPending = true;
        m_running = true;
        ++m_generation;
        return Action::Start;
    }
    if (m_spring) {
        m_spring->setToValue(m_target);
        return Action::Retarget;
    }
    return Action::None;
}

void KeyboardInsetAnimation::setSpring(const KeyboardSpring &spring)
{
    m_spring.emplace(spring, m_from, m_target);
}

// FlutterKeyboardInsetManager.mm:349-383
qreal KeyboardInsetAnimation::tick(double timeMs, std::optional<qreal> sampled)
{
    if (!m_running)
        return m_value;
    if (m_startPending) {
        m_startPending = false;
        m_startMs = timeMs;
    }
    if (m_spring)
        m_value = m_spring->valueAt((timeMs - m_startMs) / 1000.0);
    else if (sampled)
        m_value = *sampled;
    return m_value;
}

// startKeyBoardAnimation's completion (:303-314)
void KeyboardInsetAnimation::finish(quint64 generation)
{
    if (!m_running || generation != m_generation)
        return;
    m_running = false;
    m_value = m_target;
}

} // namespace NativeExtras
