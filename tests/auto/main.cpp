// SPDX-License-Identifier: BSD-3-Clause
#include "refreshrate.h"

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
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("NativeExtrasTestHost", "Main");
    const int code = app.exec();
    // an app's exit code cannot be read from an Android device; tools/android_host.py
    // takes it from this line in the device's log
    qInfo("NativeExtrasTestHost: exit code %d", code);
    return code;
}
