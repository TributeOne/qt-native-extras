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

EditMenuWhileScrolling::Text EditMenuWhileScrolling::textOf(const QQuickItem *field)
{
    return { field->inputMethodQuery(Qt::ImSurroundingText).toString(),
             field->inputMethodQuery(Qt::ImCursorPosition).toInt(),
             field->inputMethodQuery(Qt::ImAnchorPosition).toInt() };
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
    m_text = textOf(field);
    m_watching = false;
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
    if (!window || window->activeFocusItem() != m_field || !(textOf(m_field) == m_text)
        || m_menu->isOpen()) {
        m_field = nullptr;
        return;
    }
    const QRectF target = m_field->mapRectToScene(
            m_field->inputMethodQuery(Qt::ImCursorRectangle).toRectF().united(
                    m_field->inputMethodQuery(Qt::ImAnchorRectangle).toRectF()));
    QRectF visible = list->mapRectToScene(QRectF(QPointF(), list->size()))
            & QRectF(QPointF(), window->size());
    const QRectF keyboard = QGuiApplication::inputMethod()->keyboardRectangle();
    if (!keyboard.isEmpty())
        visible.setBottom(std::min(visible.bottom(), keyboard.top()));
    // a caret has no width to speak of: a point in the middle decides
    if (!visible.contains(target.center()))
        return;
    m_shownFor = m_field;
    m_watching = true;
    m_field = nullptr;
    m_menu->show(window, target);
    connect(qGuiApp, &QGuiApplication::focusObjectChanged, this,
            &EditMenuWhileScrolling::closeIfChanged, Qt::UniqueConnection);
    connect(QGuiApplication::inputMethod(), &QInputMethod::cursorRectangleChanged, this,
            &EditMenuWhileScrolling::closeIfChanged, Qt::UniqueConnection);
    connect(QGuiApplication::inputMethod(), &QInputMethod::anchorRectangleChanged, this,
            &EditMenuWhileScrolling::closeIfChanged, Qt::UniqueConnection);
}

void EditMenuWhileScrolling::closeIfChanged()
{
    if (!m_watching)
        return;
    if (m_shownFor && m_shownFor->hasActiveFocus() && textOf(m_shownFor) == m_text)
        return;
    m_watching = false;
    if (m_menu->isOpen())
        m_menu->hide();
}

} // namespace NativeExtras
