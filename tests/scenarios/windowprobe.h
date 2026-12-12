// SPDX-License-Identifier: BSD-3-Clause
// What a scenario reads from the platform beside the Qt items: the QML singleton
// WindowProbe of the module NativeExtrasGalleryScenarios (windowprobe_ios.mm on an iPhone,
// windowprobe_stub.cpp elsewhere). Test code; not part of the shipped libraries.
#pragma once

#include <QObject>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

class WindowProbe : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // Whether Qt has moved the window for the text cursor: on iOS Qt moves the root view of
    // the window's UIWindow with a layer transform (QIOSInputContext::scroll); false where
    // there is no such move
    Q_INVOKABLE bool windowMoved(QWindow *window) const;
};
