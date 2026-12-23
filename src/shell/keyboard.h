// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "keyboardinset_p.h"

#include <QObject>
#include <QtQml/qqml.h>

#include <functional>

namespace NativeExtras {

class KeyboardBackend;

// The software keyboard as an inset of the window, for apps that keep their content above
// the keyboard themselves, as Flutter apps do with MediaQuery.viewInsets.bottom:
//
//     Window {
//         Component.onCompleted: Keyboard.followsCursor = false
//         ListView { anchors.fill: parent; bottomMargin: Keyboard.inset }
//     }
//
// `inset` is the height of the part of the window the keyboard covers, in logical pixels.
// On iOS it moves frame by frame with the keyboard's own animation (as Flutter's engine
// follows it), and only a docked keyboard has one (a floating or split keyboard on iPad does
// not). Elsewhere it follows QInputMethod::keyboardRectangle without animation.
//
// The inset counts for the window that has the keyboard, and only where that is a window of
// the app's own on the screen. A window in a native container (the content of
// NativeExtras.Dialogs' GlassBox) is kept above the keyboard by the container: while a field
// in it has the keyboard, `inset` is 0, so that the pages of the window behind stay where
// they are, and `visible` is still true. The same holds while a view of the system has the
// keyboard, the search field of a native AppShell say (whose keyboard is in
// AppShell.bottomInset). When the keyboard stays and the focus goes from one to the other,
// the inset follows, in both directions.
//
// `followsCursor` is Qt's own way: on iOS Qt moves the whole window up so that the text
// cursor stays above the keyboard. It cannot be turned off through Qt; with
// `followsCursor: false` the window stays where it is (and Qt's gesture that hides the
// keyboard by dragging into it goes away with it). Set it before the first text field gets
// focus; switched off while Qt has the window moved, it takes effect once the keyboard has
// hidden. It has no effect on other platforms.
class Keyboard : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(qreal inset READ inset NOTIFY insetChanged FINAL)
    // the value `inset` moves to
    Q_PROPERTY(qreal targetInset READ targetInset NOTIFY targetInsetChanged FINAL)
    Q_PROPERTY(bool visible READ isVisible NOTIFY visibleChanged FINAL)
    // the duration of the keyboard's last animation in ms, as the system reports it
    Q_PROPERTY(int animationDuration READ animationDuration NOTIFY animationDurationChanged
                       FINAL)
    Q_PROPERTY(bool followsCursor READ followsCursor WRITE setFollowsCursor NOTIFY
                       followsCursorChanged FINAL)

public:
    explicit Keyboard(QObject *parent = nullptr);
    ~Keyboard() override;

    qreal inset() const { return m_inset; }
    qreal targetInset() const { return m_animation.target(); }
    bool isVisible() const { return m_visible; }
    int animationDuration() const { return m_animationDuration; }
    bool followsCursor() const { return m_followsCursor; }
    void setFollowsCursor(bool follows);

    // Closes the keyboard and takes the focus from the text field, if one has it. For a tap beside
    // the field or a Done button: on an iPhone, taking the focus first, with `focus = false`,
    // holds the app up for twice as long. What is being composed goes into the text.
    Q_INVOKABLE void hide();

Q_SIGNALS:
    void insetChanged();
    void targetInsetChanged();
    void visibleChanged();
    void animationDurationChanged();
    void followsCursorChanged();

private:
    friend class KeyboardBackend; // keyboard_p.h
    friend class KeyboardTest; // tests/auto/keyboardtest.cpp; not part of the library

    // the backend's calls: a keyboard notification, the spring of the animation it started,
    // the end of that animation; `sampler` gives the inset of a running animation that is
    // not a spring
    KeyboardInsetAnimation::Action change(qreal target, KeyboardMode mode,
                                          double durationSeconds, bool showing, bool visible);
    void setSpring(const KeyboardSpring &spring);
    void setSampler(std::function<std::optional<qreal>()> sampler);
    void finish(quint64 generation);
    quint64 generation() const { return m_animation.generation(); }

    void tick(double frameTimeMs);
    void setInset(qreal inset);
    void updateTicking();

    KeyboardInsetAnimation m_animation;
    std::function<std::optional<qreal>()> m_sampler;
    qreal m_inset = 0;
    int m_animationDuration = 0;
    bool m_visible = false;
    bool m_followsCursor = true;
};

} // namespace NativeExtras
