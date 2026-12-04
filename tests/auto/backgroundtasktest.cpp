// SPDX-License-Identifier: BSD-3-Clause
// Tests of BackgroundTask where nothing suspends an app: a task is granted, a second
// begin() keeps it, end() without one does nothing, and the time never runs out.
#include "backgroundtask.h"

#include <QSignalSpy>
#include <QTest>

#include <cmath>

using namespace NativeExtras;

class BackgroundTaskTest : public QObject
{
    Q_OBJECT

private slots:
    void beginAndEnd();
    void secondBeginKeepsTheTask();
    void endWithoutTaskDoesNothing();
    void timeIsInfinite();
};

void BackgroundTaskTest::beginAndEnd()
{
    BackgroundTask task;
    QSignalSpy activeChanged(&task, &BackgroundTask::activeChanged);
    QVERIFY(!task.isActive());
    QVERIFY(task.begin(QStringLiteral("test")));
    QVERIFY(task.isActive());
    QCOMPARE(activeChanged.count(), 1);
    task.end();
    QVERIFY(!task.isActive());
    QCOMPARE(activeChanged.count(), 2);
}

void BackgroundTaskTest::secondBeginKeepsTheTask()
{
    BackgroundTask task;
    QVERIFY(task.begin());
    QSignalSpy activeChanged(&task, &BackgroundTask::activeChanged);
    QVERIFY(task.begin());
    QVERIFY(task.isActive());
    QCOMPARE(activeChanged.count(), 0);
}

void BackgroundTaskTest::endWithoutTaskDoesNothing()
{
    BackgroundTask task;
    QSignalSpy activeChanged(&task, &BackgroundTask::activeChanged);
    task.end();
    QVERIFY(!task.isActive());
    QCOMPARE(activeChanged.count(), 0);
}

void BackgroundTaskTest::timeIsInfinite()
{
    QVERIFY(std::isinf(BackgroundTask::remainingSeconds()));
}

QTEST_GUILESS_MAIN(BackgroundTaskTest)
#include "backgroundtasktest.moc"
