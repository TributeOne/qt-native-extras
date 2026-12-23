// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what a backend of Alert implements. An Alert makes a backend for each open() and
// drops it when the alert has closed.

#include "alert.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>

class QQuickItem;

namespace NativeExtras {

class AlertBackend
{
public:
    struct Button
    {
        QString text;
        AlertButton::Role role = AlertButton::Default;
    };
    struct Request
    {
        QString title;
        QString message;
        Alert::Style style = Alert::Dialog;
        QList<Button> buttons; // in the app's order; at most one has the role Cancel
        QPointer<QQuickItem> anchor; // in the window to show it in; null: none known
        // the object of the app that asks: the Qt Quick backend makes its items with that
        // object's QML engine and context (the anchor may be an item made in C++, without one)
        QPointer<QObject> owner;
    };

    virtual ~AlertBackend() = default;

    // Shows the alert. `finished` is called once, when it closes by the user's hand: with
    // the index of the button in request.buttons, or -1 for none. Not after hide().
    virtual void show(const Request &request, std::function<void(int)> finished) = 0;
    // closes it without a button
    virtual void hide() = 0;
};

// Qt Quick Controls in the app's style (quickalertbackend.cpp)
std::unique_ptr<AlertBackend> createQuickAlertBackend();
// the system's (alert_ios.mm, alert_macos.mm; null elsewhere, alert_stub.cpp)
bool platformAlertAvailable();
std::unique_ptr<AlertBackend> createPlatformAlertBackend();

} // namespace NativeExtras
