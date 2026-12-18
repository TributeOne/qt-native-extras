// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: the system's edit menu of a platform that has one for text drawn by Qt
// (texteditmenu_ios.mm; none elsewhere, texteditmenu_stub.cpp)

#include <QList>
#include <QPointer>
#include <QRectF>
#include <QString>

#include <functional>
#include <memory>

class QQuickItem;

namespace NativeExtras {

class TextEditMenuBackend
{
public:
    struct Action
    {
        // the system's own actions, and the app's (Custom)
        enum Kind { Cut, Copy, Paste, Select, SelectAll, LookUp, Share, Custom };
        Kind kind = Custom;
        QString id; // what TextEditMenu::triggered reports
        QString title; // LookUp, Share, Custom: the label; the system's own have their own
    };
    struct Request
    {
        QPointer<QQuickItem> item;
        QRectF rect; // the menu points at it, in the item's coordinates
        QList<Action> actions; // in the app's order
        QString selectedText; // for LookUp and Share
    };
    // What the backend calls: chosen with the index of the action in Request::actions (with
    // the pasteboard's text for Paste, read through the system's own paste command), at most
    // once; closed once when the menu has gone. Nothing after hide().
    struct Listener
    {
        std::function<void(int, const QString &)> chosen;
        std::function<void()> closed;
    };

    virtual ~TextEditMenuBackend() = default;

    virtual void show(const Request &request, Listener listener) = 0;
    // closes the menu without a word to the listener
    virtual void hide() = 0;
};

bool platformTextEditMenuAvailable();
// null where the platform has no edit menu for text drawn by Qt
std::unique_ptr<TextEditMenuBackend> createPlatformTextEditMenuBackend();

} // namespace NativeExtras
