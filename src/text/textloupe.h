// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

namespace NativeExtras {

class TextLoupeBackend;

// The system's loupe, the magnifier over the text while a handle or the caret is dragged or
// while a long press moves, for text that the app draws itself in a Qt Quick item:
// UITextLoupeSession on iOS 17 or later. Elsewhere `supported` is false.
class TextLoupe : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool supported READ isSupported CONSTANT FINAL)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged FINAL)

public:
    explicit TextLoupe(QObject *parent = nullptr);
    ~TextLoupe() override;

    static bool isSupported();
    bool isActive() const { return m_backendInUse != nullptr; }

    // Shows the loupe at `point`, the finger, in `item`'s coordinates; `caretRect` is the
    // caret's or the dragged handle's rectangle there, snapped to the text, empty for none.
    // With `tracksCaret` (and a caret rect) the loupe stays on the caret's line, as over the
    // system's text. A loupe that is shown ends first. False when nothing is shown: not supported,
    // no item in a window, or the system declines.
    Q_INVOKABLE bool begin(QQuickItem *item, const QPointF &point,
                           const QRectF &caretRect = QRectF(), bool tracksCaret = false);
    // Moves it with the finger, in the coordinates of the item given to begin(). With
    // `tracksCaret` (and a caret rect) it follows the caret instead of the finger: it stays on
    // the caret's line and moves from line to line with it.
    Q_INVOKABLE void move(const QPointF &point, const QRectF &caretRect = QRectF(),
                          bool tracksCaret = false);
    // hides it
    Q_INVOKABLE void end();

signals:
    void activeChanged();

private:
    friend class TestTextLoupeBackend; // tests/auto/testtextloupebackend.h

    std::unique_ptr<TextLoupeBackend> m_backendInUse; // while shown
    QPointer<QQuickItem> m_item;
    std::unique_ptr<TextLoupeBackend> m_testBackend; // used by the next begin() instead
};

} // namespace NativeExtras
