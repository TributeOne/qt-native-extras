// SPDX-License-Identifier: BSD-3-Clause
#include "keyboardfirst_p.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QOperatingSystemVersion>
#include <QQuickItem>
#include <QQuickWindow>

namespace NativeExtras {

bool KeyboardFirst::s_enabled
        = QOperatingSystemVersion::currentType() == QOperatingSystemVersion::IOS;

KeyboardFirst::KeyboardFirst(const QQuickItem *area)
{
    QQuickWindow *window = area->window();
    const QQuickItem *field = window ? window->activeFocusItem() : nullptr;
    QInputMethod *keyboard = QGuiApplication::inputMethod();
    if (!s_enabled || !field || !keyboard->isVisible()
        || !field->flags().testFlag(QQuickItem::ItemAcceptsInputMethod)
        || (field != area && !area->isAncestorOf(field))) {
        return;
    }
    // Japanese, say: what is being composed is not in the text yet
    if (field->property("inputMethodComposing").toBool())
        keyboard->commit();
    m_root = window->contentItem();
    m_outermost = m_root->scopedFocusItem();
    keyboard->hide();
}

KeyboardFirst::~KeyboardFirst()
{
    if (m_root && m_outermost && m_outermost->isFocusScope() && !m_root->scopedFocusItem())
        m_outermost->setFocus(true);
}

} // namespace NativeExtras
