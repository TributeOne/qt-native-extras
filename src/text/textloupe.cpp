// SPDX-License-Identifier: BSD-3-Clause
#include "textloupe.h"
#include "textloupe_p.h"

#include <QQuickWindow>

#include <utility>

namespace NativeExtras {

TextLoupe::TextLoupe(QObject *parent) : QObject(parent) { }

// a loupe still shown goes with this object
TextLoupe::~TextLoupe()
{
    if (m_backendInUse)
        m_backendInUse->end();
}

bool TextLoupe::isSupported()
{
    return platformTextLoupeAvailable();
}

bool TextLoupe::begin(QQuickItem *item, const QPointF &point, const QRectF &caretRect,
                      bool tracksCaret)
{
    std::unique_ptr<TextLoupeBackend> backend = std::move(m_testBackend);
    if (!backend)
        backend = createPlatformTextLoupeBackend();
    if (!backend) {
        qWarning("TextLoupe: the system has no loupe here, nothing shown");
        return false;
    }
    if (!item || !item->window() || !item->window()->isVisible()) {
        qWarning("TextLoupe: no item in a window, nothing shown");
        return false;
    }
    const bool wasActive = isActive();
    if (wasActive)
        std::exchange(m_backendInUse, nullptr)->end();
    const QRectF caret = caretRect.isEmpty() ? QRectF() : item->mapRectToScene(caretRect);
    if (!backend->begin(item, item->mapToScene(point), caret, tracksCaret && !caret.isEmpty())) {
        m_item = nullptr;
        if (wasActive)
            emit activeChanged();
        return false;
    }
    m_backendInUse = std::move(backend);
    m_item = item;
    if (!wasActive)
        emit activeChanged();
    return true;
}

void TextLoupe::move(const QPointF &point, const QRectF &caretRect, bool tracksCaret)
{
    if (!m_backendInUse)
        return;
    if (!m_item) { // the item went
        end();
        return;
    }
    const QRectF caret = caretRect.isEmpty() ? QRectF() : m_item->mapRectToScene(caretRect);
    // UIKit wants a caret rect to track (UITextLoupeSession.h)
    m_backendInUse->move(m_item->mapToScene(point), caret, tracksCaret && !caret.isEmpty());
}

void TextLoupe::end()
{
    if (!m_backendInUse)
        return;
    std::exchange(m_backendInUse, nullptr)->end();
    m_item = nullptr;
    emit activeChanged();
}

} // namespace NativeExtras
