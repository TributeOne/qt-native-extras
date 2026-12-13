// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): the rule by which Flutter 3.47.9
// takes a text field's menu away while the page scrolls (widgets/editable_text.dart,
// _handleContextMenuOnScroll).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).
#pragma once

#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QString>

#include <functional>

class QQuickItem;
class QWindow;

namespace NativeExtras {

// The menu with Paste, Select and so on that the system shows at the focused text field
class EditMenu
{
public:
    virtual ~EditMenu() = default;
    virtual bool isOpen() const = 0;
    virtual void hide() = 0;
    // at `target`, in the window's coordinates
    virtual void show(QWindow *window, const QRectF &target) = 0;
    // Calls `then` when the menu has finished closing, at once if it is not closing: one that is
    // shown while the last still closes is lost with it. Only the last call counts, and none
    // once `context` is gone.
    virtual void whenClosed(QObject *context, std::function<void()> then) = 0;

    // the platform's; null where Qt shows no menu of the system (editmenu_stub.cpp)
    static EditMenu *platform();
};

// Whether an entry that Qt would offer makes sense at `field`, the focus object. Qt's iOS plugin
// (6.11.3) looks only at whether something is selected: it offers Select and Select All in an
// empty field, and Copy and Cut for a password, where they do nothing. Flutter 3.47.9 offers none
// of these there (widgets/editable_text.dart, selectAllEnabled, copyEnabled, cutEnabled). It has no
// Select on iOS at all, as a double tap selects a word; Qt's fields do that for a mouse only, so
// Select stays where there is text.
enum class EditMenuEntry { Select, SelectAll, Copy, Cut };
bool editMenuOffers(EditMenuEntry entry, QObject *field);

// Whether a tap at `point` of the focus window, which closes the open menu, also goes on to what
// lies there: outside the focused field, as in Flutter. In the field Qt keeps it, so that it only
// closes the menu and leaves the cursor where it is.
bool editMenuTapGoesOn(const QPointF &point);

// What a field's menu belongs to
struct FieldText
{
    QString text;
    int cursor = 0;
    int anchor = 0;
    static FieldText of(const QQuickItem *field);
    bool operator==(const FieldText &other) const
    {
        return text == other.text && cursor == other.cursor && anchor == other.anchor;
    }
};

// Shows the menu at a field and closes it once the text, the selection or the focus changes: Qt
// does that only for a menu it showed itself.
class EditMenuAtField : public QObject
{
public:
    explicit EditMenuAtField(EditMenu *menu) : m_menu(menu) { }

    static QRectF target(const QQuickItem *field); // the cursor or the selection, in the window
    void show(QQuickItem *field);
    void leave() { m_watching = false; } // it is hidden by someone else

private:
    void closeIfChanged();

    EditMenu *m_menu;
    QPointer<QQuickItem> m_field;
    FieldText m_text;
    bool m_watching = false;
};

// Qt places the system's menu once, when it opens: the field scrolls away under it. While a list
// scrolls, the menu of a field in it is hidden. Once the list is at rest it comes back at the
// field's new place, if text, selection and focus are the same and the field is in sight; out of
// sight, it waits for the next time the list comes to rest.
class EditMenuWhileScrolling : public QObject
{
public:
    explicit EditMenuWhileScrolling(EditMenu *menu = EditMenu::platform())
        : m_menu(menu), m_menuAtField(menu) { }

    // The list moved. Not when a touch begins: one that only taps beside the menu closes it, and
    // it has to stay closed.
    void scrolled(const QQuickItem *list);
    void scrollEnded(const QQuickItem *list); // null: it is gone

private:
    void comeBack();

    EditMenu *m_menu;
    EditMenuAtField m_menuAtField;
    bool m_scrolling = false;
    QPointer<const QQuickItem> m_list; // that came to rest last
    QPointer<QQuickItem> m_field; // whose menu waits
    FieldText m_text;
};

} // namespace NativeExtras
