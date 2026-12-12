// SPDX-License-Identifier: BSD-3-Clause
// Tests of TouchActivity, which says when a finger is down: on iOS the high refresh rate
// keeps the touches coming at the display's rate for that time (refreshrate_ios.mm; the rate
// itself shows only on a device). Runs offscreen.
#include "touchactivity_p.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QTest>
#include <QWindow>

namespace NativeExtras {

class TouchActivityTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init() { m_changes.clear(); }

    void firstDownToLastLift();
    void twoFingers();
    void cancel();
    void touchFromBefore();
    void mouseIsNoTouch();
    void applicationInactive();

private:
    QTest::QTouchEventSequence touch() { return QTest::touchEvent(&m_window, m_device); }

    QWindow m_window;
    QPointingDevice *m_device = nullptr;
    QList<bool> m_changes;
    TouchActivity m_activity { [this](bool active) { m_changes.append(active); }, nullptr };
};

void TouchActivityTest::initTestCase()
{
    m_device = QTest::createTouchDevice();
    m_window.resize(200, 200);
    m_window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&m_window));
}

void TouchActivityTest::firstDownToLastLift()
{
    touch().press(0, QPoint(10, 10));
    QCOMPARE(m_changes, QList<bool> { true });
    touch().move(0, QPoint(10, 30));
    touch().move(0, QPoint(10, 50));
    QCOMPARE(m_changes, QList<bool> { true });
    touch().release(0, QPoint(10, 50));
    QCOMPARE(m_changes, (QList<bool> { true, false }));
    QVERIFY(!m_activity.isActive());
}

void TouchActivityTest::twoFingers()
{
    touch().press(0, QPoint(10, 10));
    touch().stationary(0).press(1, QPoint(90, 10));
    touch().release(0, QPoint(10, 10)).stationary(1);
    QCOMPARE(m_changes, QList<bool> { true }); // one finger is still down
    touch().release(1, QPoint(90, 10));
    QCOMPARE(m_changes, (QList<bool> { true, false }));
}

void TouchActivityTest::cancel()
{
    touch().press(0, QPoint(10, 10));
    QTouchEvent event(QEvent::TouchCancel, m_device);
    QCoreApplication::sendEvent(&m_window, &event);
    QCOMPARE(m_changes, (QList<bool> { true, false }));
    touch().release(0, QPoint(10, 10));
    QCOMPARE(m_changes, (QList<bool> { true, false }));
}

// the filter came while the finger was down already
void TouchActivityTest::touchFromBefore()
{
    touch().press(0, QPoint(10, 10));
    QList<bool> changes;
    TouchActivity later([&changes](bool active) { changes.append(active); }, nullptr);
    touch().move(0, QPoint(10, 30));
    touch().release(0, QPoint(10, 30));
    QCOMPARE(changes, (QList<bool> { true, false }));
}

void TouchActivityTest::mouseIsNoTouch()
{
    QTest::mousePress(&m_window, Qt::LeftButton, {}, QPoint(10, 10));
    QTest::mouseMove(&m_window, QPoint(10, 30));
    QTest::mouseRelease(&m_window, Qt::LeftButton, {}, QPoint(10, 30));
    QVERIFY(m_changes.isEmpty());
}

// the system may take the touch away without a word when the app leaves the foreground
void TouchActivityTest::applicationInactive()
{
    touch().press(0, QPoint(10, 10));
    emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);
    QCOMPARE(m_changes, (QList<bool> { true, false }));
    touch().release(0, QPoint(10, 10));
    QCOMPARE(m_changes, (QList<bool> { true, false }));
}

} // namespace NativeExtras

QTEST_MAIN(NativeExtras::TouchActivityTest)
#include "touchactivitytest.moc"
