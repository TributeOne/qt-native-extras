// SPDX-License-Identifier: BSD-3-Clause
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    // Qt Quick merges touch moves until the next frame; BouncingScroller needs every
    // event's raw delta and timestamp (the overscroll friction is applied per event)
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("NativeExtrasTestHost", "Main");
    return app.exec();
}
