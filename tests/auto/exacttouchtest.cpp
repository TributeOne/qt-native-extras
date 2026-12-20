// SPDX-License-Identifier: BSD-3-Clause
// Tests of the exact finger positions: TouchPrecision finds what Qt's iOS plugin rounded away,
// and PlatformScroller moves and flings by it. The touches go in as that plugin sends them, at
// whole points and whole milliseconds, while the record holds the finger's real way. Runs
// offscreen; that iOS records the touches shows only on a device.
#include "flutterphysics.h"
#include "platformscroller.h"
#include "touchprecision_p.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QTest>
#include <qpa/qwindowsysteminterface.h>

#include <cmath>
#include <memory>

using namespace flutter;

namespace NativeExtras {

static const char *const kScene = R"(
import QtQuick

ListView {
    width: 400
    height: 600
    model: 200
    delegate: Item { width: 400; height: 60 }
}
)";

class ExactTouchTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void findsTheFinger();
    void tellsFingersApart();
    void findsNothingElse();
    void findsTheCorrectedFinger();
    void keepsTheNewest();

    void scrollerGetsTheCorrectedTouch();
    void evenSteps_data();
    void evenSteps();
    void flingSpeed_data();
    void flingSpeed();

private:
    struct Sample {
        QPointF position; // in the window
        double timestamp; // ms
    };
    // a finger going up at a constant speed (points per second), 120 samples a second
    static QList<Sample> way(double speed, int n)
    {
        // a new stretch of time for every run, so that no record of another run fits
        static double start = 1000.4;
        start += 5000;
        QList<Sample> samples;
        for (int i = 0; i < n; ++i) {
            const double ms = i * 1000.0 / 120.0;
            samples.append({ QPointF(200.3, 500.2 - speed * ms / 1000.0), start + ms });
        }
        return samples;
    }
    // as Qt's iOS plugin sends it; `record`: the system's own numbers are known
    void send(const Sample &sample, QEventPoint::State state, bool record)
    {
        const auto ms = ulong(sample.timestamp);
        if (record)
            TouchPrecision::instance()->record(ms, sample.position, sample.timestamp);
        QWindowSystemInterface::TouchPoint point;
        point.id = 0;
        point.state = state;
        point.area = QRectF(m_view->mapToGlobal(sample.position.toPoint()), QSize(0, 0));
        QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                m_view.get(), ms, m_device, { point });
    }
    double contentY() const { return m_list->property("contentY").toDouble(); }

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_list = nullptr;
    PlatformScroller *m_s = nullptr;
};

void ExactTouchTest::initTestCase()
{
    m_device = QTest::createTouchDevice();
}

void ExactTouchTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_view->setPosition(70, 40);
    QQmlComponent component(m_view->engine());
    component.setData(kScene, QUrl("exacttouchtest.qml"));
    m_list = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_list, qPrintable(component.errorString()));
    m_list->setParentItem(m_view->contentItem());
    m_s = new PlatformScroller;
    m_s->setParent(m_list);
    m_s->setPhysics(PlatformScroller::Bouncing);
    m_s->setTarget(m_list);
    m_s->setPressThrough(true);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void ExactTouchTest::cleanup()
{
    delete m_list;
    m_list = nullptr;
    m_view.reset();
}

void ExactTouchTest::findsTheFinger()
{
    TouchPrecision precision;
    precision.record(1008, QPointF(100.33, 250.67), 1008.7);
    const auto exact = precision.find(1008, QPointF(100, 251));
    QVERIFY(exact);
    QVERIFY(std::abs(exact->offset.x() - 0.33) < 1e-9);
    QVERIFY(std::abs(exact->offset.y() + 0.33) < 1e-9);
    QCOMPARE(exact->timestamp, 1008.7);
}

void ExactTouchTest::tellsFingersApart()
{
    TouchPrecision precision;
    precision.record(1008, QPointF(100.33, 250.67), 1008.7);
    precision.record(1008, QPointF(300.5, 90.1), 1008.2);
    QCOMPARE(precision.find(1008, QPointF(100, 251))->timestamp, 1008.7);
    QCOMPARE(precision.find(1008, QPointF(301, 90))->timestamp, 1008.2);
}

void ExactTouchTest::findsNothingElse()
{
    TouchPrecision precision;
    QVERIFY(!precision.find(1008, QPointF(100, 251)));
    precision.record(1008, QPointF(100.33, 250.67), 1008.7);
    QVERIFY(!precision.find(1009, QPointF(100, 251)));
    QVERIFY(!precision.find(1008, QPointF(101, 251)));
    QVERIFY(!precision.find(1008, QPointF(100.5, 250.5))); // neither rounded nor exact
}

// A point that the touch correction has put at its exact position: no offset left, so
// nothing is added twice, and the exact time, which a point cannot hold (whole ms)
void ExactTouchTest::findsTheCorrectedFinger()
{
    TouchPrecision precision;
    precision.record(1008, QPointF(100.33, 250.67), 1008.7);
    precision.record(1008, QPointF(300.5, 90.1), 1008.2);
    const auto exact = precision.find(1008, QPointF(100.33, 250.67));
    QVERIFY(exact);
    QVERIFY(std::abs(exact->offset.x()) < 1e-9);
    QVERIFY(std::abs(exact->offset.y()) < 1e-9);
    QCOMPARE(exact->timestamp, 1008.7);
    QCOMPARE(precision.find(1008, QPointF(300.5, 90.1))->timestamp, 1008.2);
}

void ExactTouchTest::keepsTheNewest()
{
    TouchPrecision precision;
    for (int i = 0; i < 200; ++i)
        precision.record(1000 + i, QPointF(10.2, 20.2), 1000.5 + i);
    QVERIFY(!precision.find(1000, QPointF(10, 20)));
    QCOMPARE(precision.find(1199, QPointF(10, 20))->timestamp, 1199.5);
}

// The touch correction puts the exact position into the event before the scroller sees it
// (TouchPrecision's filter runs ahead of the scroller's window filter): the scroller finds
// the corrected point with no offset left and its exact time, so its slops, offsets and
// samples are all on the exact position, the one the content's items get too
void ExactTouchTest::scrollerGetsTheCorrectedTouch()
{
    const QList<Sample> samples = way(300, 3);
    send(samples[0], QEventPoint::State::Pressed, true);
    send(samples[1], QEventPoint::State::Updated, true);
    const QPointF scene = m_view->contentItem()->mapToScene(samples[1].position);
    QVERIFY(QLineF(m_s->m_touch.lastScene, scene).length() < 1e-6);
    QCOMPARE(m_s->m_touch.lastTimestamp, samples[1].timestamp);
    QVERIFY(QLineF(m_s->m_touch.downScene, samples[0].position).length() < 1e-6);
    send(samples[1], QEventPoint::State::Released, true);
}

void ExactTouchTest::evenSteps_data()
{
    QTest::addColumn<double>("speed");
    for (int speed : { 100, 250, 640, 1480 }) // steps that are no whole points
        QTest::addRow("%d pt/s", speed) << double(speed);
}

// a finger at a constant speed moves the list by the same step every time
void ExactTouchTest::evenSteps()
{
    QFETCH(double, speed);
    const double expected = speed / 120.0;
    const auto worst = [&](bool record) {
        m_s->cancelTouch();
        m_list->setProperty("contentY", 0.0);
        const QList<Sample> samples = way(speed, 24);
        send(samples[0], QEventPoint::State::Pressed, record);
        double largest = 0;
        for (int i = 1; i < samples.size(); ++i) {
            const double before = contentY();
            send(samples[i], QEventPoint::State::Updated, record);
            if (i > 2 && i * expected > 10) // past iOS's own start threshold
                largest = std::max(largest, std::abs(contentY() - before - expected));
        }
        send(samples.last(), QEventPoint::State::Released, record);
        return largest;
    };
    const double rounded = worst(false);
    const double exact = worst(true);
    qInfo("step %.2f pt: worst step off by %.3f pt rounded, %.6f pt exact", expected, rounded,
          exact);
    QVERIFY(rounded > 0.1);
    QVERIFY(exact < 1e-6);
}

void ExactTouchTest::flingSpeed_data()
{
    QTest::addColumn<double>("speed");
    for (int speed : { 300, 900, 2000, 3500 })
        QTest::addRow("%d pt/s", speed) << double(speed);
}

// the speed of the fling is the one Flutter's tracker gets from the finger's real way
void ExactTouchTest::flingSpeed()
{
    QFETCH(double, speed);
    const auto fling = [&](bool record) {
        m_s->cancelTouch();
        m_list->setProperty("contentY", 1000.0);
        const QList<Sample> samples = way(speed, 14);
        send(samples[0], QEventPoint::State::Pressed, record);
        for (int i = 1; i < samples.size(); ++i)
            send(samples[i], QEventPoint::State::Updated, record);
        send(samples.last(), QEventPoint::State::Released, record);
        return m_s->m_sim ? m_s->m_sim->dx(0) : 0.0;
    };
    const double rounded = fling(false);
    const double exact = fling(true);
    IOSVelocityTracker tracker;
    const QList<Sample> samples = way(speed, 14);
    for (const Sample &s : samples)
        tracker.addPosition(s.timestamp, s.position.x(), s.position.y());
    const double reference = -verticalFlingVelocity(tracker.estimate(samples.last().timestamp),
                                                    kBouncingMinFlingVelocity);
    qInfo("%.0f pt/s: rounded %.1f, exact %.1f, reference %.1f", speed, rounded, exact, reference);
    QVERIFY(std::abs(exact - reference) < 1e-3 * reference);
    QVERIFY(std::abs(rounded - reference) > 1e-3 * reference);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::ExactTouchTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "exacttouchtest.moc"
