// SPDX-License-Identifier: BSD-3-Clause
#include "keyboard.h"

#include "frameclock.h"
#include "keyboardfirst_p.h"
#include "keyboard_p.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>

namespace NativeExtras {

bool keyboardWindowIsHosted(const QWindow *window)
{
    return window && window->property("_nativeextras_hosted").toBool();
}

Keyboard::Keyboard(QObject *parent)
    : QObject(parent)
{
    KeyboardBackend::attach(this);
}

Keyboard::~Keyboard()
{
    FrameClock::instance()->unsubscribe(this);
    KeyboardBackend::detach(this);
}

void Keyboard::setFollowsCursor(bool follows)
{
    if (m_followsCursor == follows)
        return;
    m_followsCursor = follows;
    KeyboardBackend::setFollowsCursor(follows);
    emit followsCursorChanged();
}

void Keyboard::hide()
{
    const auto *window = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow());
    QQuickItem *field = window ? window->activeFocusItem() : nullptr;
    if (field && field->flags().testFlag(QQuickItem::ItemAcceptsInputMethod)) {
        const KeyboardFirst keyboard(field);
        field->setFocus(false);
    }
    QGuiApplication::inputMethod()->hide();
}

KeyboardInsetAnimation::Action Keyboard::change(qreal target, KeyboardMode mode,
                                                double durationSeconds, bool showing,
                                                bool visible)
{
    const qreal oldTarget = m_animation.target();
    const auto action = m_animation.change(target, mode, durationSeconds, showing);
    if (action == KeyboardInsetAnimation::Action::Start)
        m_sampler = nullptr;
    const int duration = qRound(durationSeconds * 1000);
    if (duration > 0 && duration != m_animationDuration) {
        m_animationDuration = duration;
        emit animationDurationChanged();
    }
    if (m_animation.target() != oldTarget)
        emit targetInsetChanged();
    if (visible != m_visible) {
        m_visible = visible;
        emit visibleChanged();
    }
    setInset(m_animation.value());
    updateTicking();
    return action;
}

void Keyboard::setSpring(const KeyboardSpring &spring)
{
    m_animation.setSpring(spring);
}

void Keyboard::setSampler(std::function<std::optional<qreal>()> sampler)
{
    m_sampler = std::move(sampler);
}

void Keyboard::finish(quint64 generation)
{
    m_animation.finish(generation);
    if (!m_animation.isRunning())
        m_sampler = nullptr;
    setInset(m_animation.value());
    updateTicking();
}

void Keyboard::tick(double frameTimeMs)
{
    // The tick prepares a frame that is shown about one display period later; the keyboard,
    // animated by the system, is at that frame's time by then (Flutter projects its vsync's
    // target time one period ahead for the same reason, FlutterKeyboardInsetManager.mm:392-394)
    const QScreen *screen = QGuiApplication::primaryScreen();
    const double rate = screen && screen->refreshRate() > 0 ? screen->refreshRate() : 60.0;
    const std::optional<qreal> sampled = m_sampler ? m_sampler() : std::nullopt;
    setInset(m_animation.tick(frameTimeMs + 1000.0 / rate, sampled));
}

void Keyboard::setInset(qreal inset)
{
    if (qFuzzyCompare(inset + 1, m_inset + 1))
        return;
    m_inset = inset;
    emit insetChanged();
}

void Keyboard::updateTicking()
{
    FrameClock *clock = FrameClock::instance();
    if (m_animation.isRunning() && !clock->isSubscribed(this))
        clock->subscribe(this, [this](double t) { tick(t); });
    else if (!m_animation.isRunning() && clock->isSubscribed(this))
        clock->unsubscribe(this);
}

} // namespace NativeExtras
