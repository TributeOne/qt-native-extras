// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter), version 3.47.9: what two and three
// quick taps and a long press select in a text field (rendering/editable.dart, getWordAtOffset on
// iOS; widgets/text_selection.dart, onDoubleTapDown, onTripleTapDown and onSingleLongTapStart;
// gestures/tap_and_drag.dart, _TapStatusTrackerMixin).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).
#pragma once

#include "editmenu_p.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QTimer>

class QMouseEvent;
class QQuickItem;

namespace NativeExtras {

struct TextRange
{
    int start = 0;
    int end = 0;
    bool isEmpty() const { return start == end; }
    bool operator==(const TextRange &other) const
    {
        return start == other.start && end == other.end;
    }
};

// `position` is the place between two characters nearest to the finger, `character` the one
// under it. Behind the end of the text there is none, and nothing is selected.
TextRange wordAt(const QString &text, int position, int character);
// with its line break
TextRange paragraphAt(const QString &text, int position);

// Two quick taps of a finger select a word in a TextInput or TextEdit and three the whole line of
// the former, the paragraph of the latter; Qt 6.11 does that for a mouse only. In a hidden text
// either selects all of it, so that the selection tells nothing about the words. A field without
// selectByMouse is left alone. The system's handles appear by themselves, its menu is opened.
//
// A finger held in a field without the focus gives it the focus. In an editable field it puts the
// caret at the finger and, sliding on, moves it character by character, as UITextField and an
// editable UITextView do; in a read-only one it selects the word and, sliding on, word by word, as
// a UITextView that is not editable does. Where the field has the focus, Qt's plugin moves the
// cursor instead, as Flutter does. A field that asks for no handles of Qt's
// (Qt::ImhNoTextHandles: its style draws its own selection controls) is left alone at a long
// press.
//
// It listens to the presses Qt Quick delivers to the field, so it knows only of those that reach
// it: not of one that stops a list or that a drag takes away.
class TextTaps : public QObject
{
public:
    explicit TextTaps(EditMenu *menu, QObject *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void pressed(QQuickItem *field, const QMouseEvent *event);
    void released(const QMouseEvent *event);
    TextRange rangeAt(const QPointF &at, int taps) const;
    void select();
    void settle();
    void openMenu();
    void held();
    void slidTo(const QPointF &at);
    void liftedAfterHold();
    void reset();

    EditMenu *m_menu;
    EditMenuAtField m_menuAtField;
    QPointer<QQuickItem> m_field; // that was tapped last
    int m_taps = 0;
    QPointF m_at;                 // in the window
    qint64 m_lifted = -1;         // the event's time, -1 while the finger is down
    TextRange m_range;
    TextRange m_heldWord;
    bool m_isHeld = false;
    bool m_heldCaret = false; // held in an editable field: the caret follows the finger
    bool m_hasSlid = false;       // it trembled only, until then
    QTimer m_hold;
    QElapsedTimer m_touch;        // since the finger came down; the field may get it later
    quint64 m_touchTime = 0;      // the same touch, the event's time
    bool m_passingOn = false;
};

} // namespace NativeExtras
