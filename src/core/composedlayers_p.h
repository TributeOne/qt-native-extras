// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>

class QQuickWindow;
class QWindow;

namespace NativeExtras {

// Keeps the layers Qt Quick draws into not opaque from the launch, and from the moment the
// application is no longer active, until `hold` after it became active (decision 0029): iOS
// shows an opaque one without its compositor, and right after an activation that costs
// a third of the pictures. Not for good, as a composed picture appears one refresh later.
//
// compose() does the same for a moment in use, as the keyboard's motions need it (decision 0031).
//
// Platform-free, so that the rule can be tested; what it knows of a layer is the function
// that `layerOf` returns for a window, or an empty one where there is no such layer. That
// function is called on the main thread and on the window's render thread, never on both at
// once.
class ComposedLayers : public QObject
{
public:
    using SetOpaque = std::function<void(bool)>;

    ComposedLayers(std::function<SetOpaque(QWindow *)> layerOf, std::chrono::milliseconds hold,
                   QObject *parent);
    ~ComposedLayers() override;

    // Not opaque for `time` from now, or longer if what runs already ends later
    void compose(std::chrono::milliseconds time);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Layer {
        QPointer<QQuickWindow> window;
        SetOpaque setOpaque;
        QMetaObject::Connection connection;
    };
    struct Phase;

    void followState(Qt::ApplicationState state);
    void setComposed(bool composed);
    void add(QQuickWindow *window);
    void remove(QObject *window);

    std::function<SetOpaque(QWindow *)> m_layerOf;
    std::shared_ptr<Phase> m_phase; // shared with the render threads
    std::chrono::milliseconds m_hold;
    bool m_active;
    QList<Layer> m_layers;
    QTimer m_end;
    bool m_shown = false; // a window was exposed
};

} // namespace NativeExtras
