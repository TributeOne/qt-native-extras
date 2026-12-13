// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QPointer>

class QQuickItem;

namespace NativeExtras {

// Closes the software keyboard before the focus leaves the text field, on iOS.
//
// As a field loses the focus, Qt first commits its input method and then resets it (Qt 6.11.3:
// QQuickDeliveryAgentPrivate::setFocusInScope and clearFocusInScope, QIOSInputContext::reset).
// Both tell UIKit that the text has changed, though it has not, and UIKit takes 36 and 25 ms for
// that on an iPhone 15 Pro Max, in which nothing moves. Once the keyboard is closed both take no
// time. But closing it makes Qt take the focus from the whole window, so this puts it back where
// it was, down to the items whose focus has changed meanwhile:
//
//     {
//         const KeyboardFirst keyboard(area);
//         page->setFocus(true);
//     }
//
// Does nothing if the keyboard is not shown, if the field is not in `area`, and on other systems.
class KeyboardFirst
{
public:
    explicit KeyboardFirst(const QQuickItem *area);
    ~KeyboardFirst();
    Q_DISABLE_COPY_MOVE(KeyboardFirst)

private:
    friend class KeyboardFirstTest; // tests/auto/keyboardfirsttest.cpp; not part of the library
    static bool s_enabled;
    QPointer<QQuickItem> m_root;
    QPointer<QQuickItem> m_outermost;
};

} // namespace NativeExtras
