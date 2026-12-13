// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter), version 3.47.9: Navigator cancels
// the pointers that are down in it on every change of page (widgets/navigator.dart,
// _cancelActivePointers).
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).
#pragma once

#include <QObject>
#include <QPointer>
#include <QSet>

class QPointingDevice;
class QQuickItem;
class QQuickWindow;

namespace NativeExtras {

// Takes the fingers and the mouse button that went down in `area` away from what they press, so
// that nothing is clicked when they lift. What they press hears of it as of any canceled press.
//
// Qt has no public way to cancel a single finger. If one is down in the area, all that are down in
// the window are canceled.
class HeldPresses : public QObject
{
public:
    explicit HeldPresses(QQuickItem *area);

    void cancel();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void watch(QQuickWindow *window);

    QQuickItem *m_area;
    QPointer<QQuickWindow> m_window;
    QPointer<const QPointingDevice> m_device;
    QSet<int> m_fingers; // that went down in the area
    QSet<int> m_lifting; // of these, the ones that lift with the event being delivered
    QPointer<const QPointingDevice> m_mouse; // between a press and its release
};

} // namespace NativeExtras
