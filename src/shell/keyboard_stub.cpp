// SPDX-License-Identifier: BSD-3-Clause
// Keyboard where the toolkit has no backend of its own: the inset follows
// QInputMethod::keyboardRectangle (in the focus window's coordinates) without animation.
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

} // namespace

void KeyboardBackend::attach(Keyboard *keyboard)
{
    s_keyboard = keyboard;
    QInputMethod *im = QGuiApplication::inputMethod();
    // a lambda of this friend's member has its access to Keyboard
    const auto update = [im] {
        if (!s_keyboard)
            return;
        const QWindow *window = QGuiApplication::focusWindow();
        const bool visible = im->isVisible();
        const QRectF rect = im->keyboardRectangle();
        const qreal inset = visible && window
                ? (rect & QRectF(QPointF(0, 0), window->size())).height() : 0;
        const KeyboardMode mode = inset > 0 ? KeyboardMode::Docked : KeyboardMode::Hidden;
        s_keyboard->change(inset, mode, 0, inset > 0, visible);
        s_keyboard->finish(s_keyboard->generation());
    };
    if (!s_rectConnection) {
        s_rectConnection = QObject::connect(im, &QInputMethod::keyboardRectangleChanged, update);
        s_visibleConnection = QObject::connect(im, &QInputMethod::visibleChanged, update);
    }
    update();
}

void KeyboardBackend::detach(Keyboard *keyboard)
{
    if (s_keyboard == keyboard)
        s_keyboard = nullptr;
}

void KeyboardBackend::setFollowsCursor(bool) { }

} // namespace NativeExtras
