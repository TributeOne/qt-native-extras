// SPDX-License-Identifier: BSD-3-Clause
// Tests of BackgroundTask where nothing suspends an app: a task is granted, a second
// begin() keeps it, end() without one does nothing, and the time never runs out. What
// follows an expiry is tested by calling the class's own handler of it.
#include "backgroundtask.h"

#include <QSignalSpy>
#include <QTest>

#include <cmath>

namespace NativeExtras {

class BackgroundTaskTest : public QObject
{
    Q_OBJECT

private slots:
    void beginAndEnd();
    void secondBeginKeepsTheTask();
    void endWithoutTaskDoesNothing();
    void timeIsInfinite();
    void expiryEndsTheTask();
    void expiryWithoutTaskIsIgnored();
    void graceKeepsTheTaskOpen();
    void endDuringGraceEndsAtOnce();
    void graceDoesNotEndALaterTask();
    void negativeGraceIsNone();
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

void BackgroundTaskTest::expiryEndsTheTask()
{
    BackgroundTask task;
    QVERIFY(task.begin());
    QSignalSpy expired(&task, &BackgroundTask::expired);
    bool activeInReceiver = false;
    connect(&task, &BackgroundTask::expired, this,
            [&] { activeInReceiver = task.isActive(); });
    task.expire();
    QCOMPARE(expired.count(), 1);
    QVERIFY(activeInReceiver);
    QVERIFY(!task.isActive());
}

void BackgroundTaskTest::expiryWithoutTaskIsIgnored()
{
    BackgroundTask task;
    QSignalSpy expired(&task, &BackgroundTask::expired);
    task.expire();
    QCOMPARE(expired.count(), 0);
}

void BackgroundTaskTest::graceKeepsTheTaskOpen()
{
    BackgroundTask task;
    QSignalSpy graceChanged(&task, &BackgroundTask::expiryGraceChanged);
    task.setExpiryGrace(150);
    QCOMPARE(task.expiryGrace(), 150);
    QCOMPARE(graceChanged.count(), 1);
    QVERIFY(task.begin());
    task.expire();
    QVERIFY(task.isActive());
    QTest::qWait(50);
    QVERIFY(task.isActive());
    QTRY_VERIFY_WITH_TIMEOUT(!task.isActive(), 1000);
}

void BackgroundTaskTest::endDuringGraceEndsAtOnce()
{
    BackgroundTask task;
    task.setExpiryGrace(10000);
    QVERIFY(task.begin());
    task.expire();
    QVERIFY(task.isActive());
    task.end();
    QVERIFY(!task.isActive());
}

void BackgroundTaskTest::graceDoesNotEndALaterTask()
{
    BackgroundTask task;
    task.setExpiryGrace(50);
    QVERIFY(task.begin());
    task.expire();
    task.end();
    QVERIFY(task.begin());
    QTest::qWait(200);
    QVERIFY(task.isActive());
}

void BackgroundTaskTest::negativeGraceIsNone()
{
    BackgroundTask task;
    task.setExpiryGrace(-5);
    QCOMPARE(task.expiryGrace(), 0);
}

} // namespace NativeExtras

QTEST_GUILESS_MAIN(NativeExtras::BackgroundTaskTest)
#include "backgroundtasktest.moc"
