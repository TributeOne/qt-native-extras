// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

// Time to finish something after the app left the foreground. See docs/background.md.
//
// iOS: a background task of UIApplication. The system suspends an app shortly after it
// leaves the foreground; while a task is open it lets the app run on for a limited time,
// and tells it before that time is over.
// Everywhere else nothing suspends the app in this way: begin() answers true, the
// remaining time is infinite and expired() never comes.
//
// Use it on the main thread only.
class BackgroundTask : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged FINAL)

public:
    explicit BackgroundTask(QObject *parent = nullptr);
    ~BackgroundTask() override;

    // Asks the system for time. False: the system gives none. While a task is open the
    // call keeps it and answers true. `name` shows in the system's debugging tools.
    Q_INVOKABLE bool begin(const QString &name = QString());
    // Gives the time back. Does nothing without an open task.
    Q_INVOKABLE void end();
    bool isActive() const { return m_active; }

    // What is left of the app's time in the background, in seconds; infinite while the app
    // is in the foreground. It is the app's time, not this task's: every open task of the
    // process counts against the same time.
    Q_INVOKABLE static double remainingSeconds();

signals:
    void activeChanged();
    // The time is over. The task is ended when the signal's receivers have returned, so
    // they stop right there what they kept running; the system ends an app that goes on.
    void expired();

private:
    bool platformBegin(const QString &name);
    void platformEnd();
    void expire();

    bool m_active = false;
    quintptr m_identifier = 0; // the system's, while active
};

} // namespace NativeExtras
