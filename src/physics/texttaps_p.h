// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): what two and three quick taps select
// in a text field, version 3.47.9 (rendering/editable.dart, getWordAtOffset on iOS;
// widgets/text_selection.dart, onDoubleTapDown and onTripleTapDown; gestures/tap_and_drag.dart,
// _TapStatusTrackerMixin).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).
#pragma once

#include "editmenu_p.h"

#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>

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
    void choose(const QPointF &at);
    void select();
    void openMenu();
    void reset();

    EditMenu *m_menu;
    EditMenuAtField m_menuAtField;
    QPointer<QQuickItem> m_field; // that was tapped last
    int m_taps = 0;
    QPointF m_at;                 // in the window
    qint64 m_lifted = -1;         // the event's time, -1 while the finger is down
    TextRange m_range;
    bool m_passingOn = false;
};

} // namespace NativeExtras
