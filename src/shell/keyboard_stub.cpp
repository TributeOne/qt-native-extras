// SPDX-License-Identifier: BSD-3-Clause
// Keyboard where the toolkit has no backend of its own: the inset follows
// QInputMethod::keyboardRectangle (in the focus window's coordinates) without animation, by
// the rule of the iOS backend for whose keyboard it is (keyboardinset_p.h).
#include "keyboard.h"
#include "keyboard_p.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QPointer>
#include <QWindow>

namespace NativeExtras {

namespace {

QPointer<Keyboard> s_keyboard;
QMetaObject::Connection s_rectConnection;
QMetaObject::Connection s_visibleConnection;
QMetaObject::Connection s_focusConnection;

// Qt knows no view of the system: a keyboard without a focus window is one's
KeyboardOwner ownerOf(const QWindow *window, bool visible)
{
    if (!window)
        return visible ? KeyboardOwner::SystemView : KeyboardOwner::None;
    return keyboardWindowIsHosted(window) ? KeyboardOwner::HostedWindow
                                          : KeyboardOwner::OwnWindow;
}

} // namespace

void KeyboardBackend::attach(Keyboard *keyboard)
{
    s_keyboard = keyboard;
    QInputMethod *im = QGuiApplication::inputMethod();
    // a lambda of this friend's member has its access to Keyboard
    const auto update = [im](bool focusChange) {
        if (!s_keyboard)
            return;
        const QWindow *window = QGuiApplication::focusWindow();
        const bool visible = im->isVisible();
        const QRectF rect = im->keyboardRectangle();
        const QRectF view(QPointF(0, 0), window ? QSizeF(window->size()) : QSizeF());
        const KeyboardMode shown = visible ? KeyboardMode::Docked : KeyboardMode::Hidden;
        const KeyboardOwner owner = ownerOf(window, visible);
        qreal inset = 0;
        if (focusChange) {
            const std::optional<qreal> after =
                    keyboardInsetAfterFocusChange(owner, rect, view, shown);
            if (!after)
                return;
            inset = *after;
        } else {
            inset = keyboardInsetOf(owner, rect, view, shown);
        }
        const KeyboardMode mode = inset > 0 ? KeyboardMode::Docked : KeyboardMode::Hidden;
        s_keyboard->change(inset, mode, 0, inset > 0, visible);
        s_keyboard->finish(s_keyboard->generation());
    };
    if (!s_rectConnection) {
        s_rectConnection = QObject::connect(im, &QInputMethod::keyboardRectangleChanged,
                                            [update] { update(false); });
        s_visibleConnection = QObject::connect(im, &QInputMethod::visibleChanged,
                                               [update] { update(false); });
        // a keyboard that stays while the focus goes to another window
        s_focusConnection = QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged,
                                             [update] { update(true); });
    }
    update(false);
}

void KeyboardBackend::detach(Keyboard *keyboard)
{
    if (s_keyboard == keyboard)
        s_keyboard = nullptr;
}

void KeyboardBackend::setFollowsCursor(bool) { }

} // namespace NativeExtras
