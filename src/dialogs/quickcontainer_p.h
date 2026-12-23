// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what the Qt Quick backends of the module's containers are made of:
// QtQuickContainer.qml, a dim and a pane in the overlay of the window the container belongs
// to, in the application's style. It takes the app's item, follows its size and gives it
// back as a native container does, so that an app can test on a desktop what it does with a
// native one.

#include "hostedcontent_p.h"

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QVariantMap>

#include <functional>
#include <memory>

namespace NativeExtras {

class QuickContainer : public QObject
{
    Q_OBJECT

public:
    ~QuickContainer() override { hide(true); }

    // a press beside the pane, while the container is not on its way out
    std::function<void()> outsidePressed;
    // The container has gone and the content is back (or deleted): after hide(), or without
    // it when it cannot stay (the content or the window was deleted)
    std::function<void()> closed;

    // Shows `content` in a pane over the window of `anchor`, made in the QML context of
    // `owner` (declaredContextOf), with `look` as the properties of QtQuickContainer.qml, and
    // gives it the keyboard focus; false, after a warning in the name of `type`, when it
    // cannot be shown
    bool show(QQuickItem *content, QQuickItem *anchor, QObject *owner, const QVariantMap &look,
              const char *type);
    // Gives the keyboard focus back; `closed` follows when the call has returned to the
    // event loop (a native container goes later too), or before hide() returns with `now`.
    // A second call without `now` does nothing.
    void hide(bool now);

private slots:
    void pressedOutside();

private:
    void followHeight();
    void finish();

    QPointer<QQuickItem> m_box;
    std::unique_ptr<HostedContent> m_content;
    bool m_hiding = false;
};

} // namespace NativeExtras
