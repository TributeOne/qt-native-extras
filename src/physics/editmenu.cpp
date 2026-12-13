// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter, see editmenu_p.h.
#include "editmenu_p.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodQueryEvent>
#include <QQuickItem>
#include <QQuickWindow>

namespace NativeExtras {

bool editMenuOffers(EditMenuEntry entry, QObject *field)
{
    if (!field)
        return true;
    if (entry == EditMenuEntry::Copy || entry == EditMenuEntry::Cut) {
        // not the input method hints: an app may give ImhSensitiveData to a text one can read
        const QVariant echoMode = field->property("echoMode");
        return !echoMode.isValid() || echoMode.toInt() == 0; // TextInput.Normal
    }
    // the surrounding text of a TextEdit is the cursor's paragraph only
    QInputMethodQueryEvent query(Qt::ImSurroundingText | Qt::ImTextBeforeCursor
                                 | Qt::ImTextAfterCursor);
    QCoreApplication::sendEvent(field, &query);
    bool known = false;
    for (Qt::InputMethodQuery part : { Qt::ImSurroundingText, Qt::ImTextBeforeCursor,
                                       Qt::ImTextAfterCursor }) {
        const QVariant text = query.value(part);
        if (!text.toString().isEmpty())
            return true;
        known = known || text.isValid();
    }
    return !known;
}

bool editMenuTapGoesOn(const QPointF &point)
{
    // the rectangle by which Qt tells the same (QIOSTapRecognizer)
    return !QGuiApplication::inputMethod()->inputItemClipRectangle().contains(point);
}

FieldText FieldText::of(const QQuickItem *field)
{
    return { field->inputMethodQuery(Qt::ImSurroundingText).toString(),
             field->inputMethodQuery(Qt::ImCursorPosition).toInt(),
             field->inputMethodQuery(Qt::ImAnchorPosition).toInt() };
}

QRectF EditMenuAtField::target(const QQuickItem *field)
{
    return field->mapRectToScene(field->inputMethodQuery(Qt::ImCursorRectangle).toRectF().united(
            field->inputMethodQuery(Qt::ImAnchorRectangle).toRectF()));
}

void EditMenuAtField::show(QQuickItem *field)
{
    m_field = field;
    m_text = FieldText::of(field);
    m_watching = true;
    m_menu->show(field->window(), target(field));
    const QInputMethod *inputMethod = QGuiApplication::inputMethod();
    connect(qGuiApp, &QGuiApplication::focusObjectChanged, this,
            &EditMenuAtField::closeIfChanged, Qt::UniqueConnection);
    connect(inputMethod, &QInputMethod::cursorRectangleChanged, this,
            &EditMenuAtField::closeIfChanged, Qt::UniqueConnection);
    connect(inputMethod, &QInputMethod::anchorRectangleChanged, this,
            &EditMenuAtField::closeIfChanged, Qt::UniqueConnection);
}

void EditMenuAtField::closeIfChanged()
{
    if (!m_watching)
        return;
    if (m_field && m_field->hasActiveFocus() && FieldText::of(m_field) == m_text)
        return;
    m_watching = false;
    if (m_menu->isOpen())
        m_menu->hide();
}

void EditMenuWhileScrolling::scrolled(const QQuickItem *list)
{
    if (m_scrolling)
        return;
    m_scrolling = true;
    if (!m_menu || m_field || !m_menu->isOpen())
        return;
    const QQuickWindow *window = list->window();
    QQuickItem *field = window ? window->activeFocusItem() : nullptr;
    if (!field || !list->isAncestorOf(field))
        return;
    m_field = field;
    m_text = FieldText::of(field);
    m_menuAtField.leave();
    m_menu->hide();
}

void EditMenuWhileScrolling::scrollEnded(const QQuickItem *list)
{
    m_scrolling = false;
    m_list = list;
    if (!list)
        m_field = nullptr;
    if (m_field)
        m_menu->whenClosed(this, [this] { comeBack(); });
}

void EditMenuWhileScrolling::comeBack()
{
    const QQuickItem *list = m_list;
    if (!m_field || !list || m_scrolling)
        return;
    QQuickWindow *window = list->window();
    if (!window || window->activeFocusItem() != m_field || !(FieldText::of(m_field) == m_text)
        || m_menu->isOpen()) {
        m_field = nullptr;
        return;
    }
    QRectF visible = list->mapRectToScene(QRectF(QPointF(), list->size()))
            & QRectF(QPointF(), window->size());
    const QRectF keyboard = QGuiApplication::inputMethod()->keyboardRectangle();
    if (!keyboard.isEmpty())
        visible.setBottom(std::min(visible.bottom(), keyboard.top()));
    // a caret has no width to speak of: a point in the middle decides
    if (!visible.contains(EditMenuAtField::target(m_field).center()))
        return;
    QQuickItem *field = m_field;
    m_field = nullptr;
    m_menuAtField.show(field);
}

} // namespace NativeExtras
