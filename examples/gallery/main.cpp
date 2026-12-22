// SPDX-License-Identifier: BSD-3-Clause
#include "refreshrate.h"
#include "renderthread.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    // Qt Quick merges touch moves until the next frame; PlatformScroller needs every
    // event's raw delta and timestamp (the overscroll friction is applied per event)
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    // 120 Hz on ProMotion devices; has to come before the application object, and on
    // iPhone needs CADisableMinimumFrameDurationOnPhone in the Info.plist (ios/Info.plist.in)
    NativeExtras::setHighRefreshRateEnabled(true);
    // Qt Quick's render thread in the main thread's scheduling class (iOS and macOS)
    NativeExtras::setInteractiveRenderThreadEnabled(true);
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("NativeExtrasGallery", "Main");
    return app.exec();
}
