// SPDX-License-Identifier: BSD-3-Clause
// Tests of the touch correction: TouchPrecision puts the finger's exact position, press
// position and a steady velocity into the points of every touch event that reaches a
// QQuickWindow, before Qt Quick delivers it. The touches go in as Qt's iOS plugin sends them,
// at whole points and whole milliseconds, while the record holds the finger's real way.
// Runs offscreen; that iOS records the touches shows only on a device.
#include "touchprecision_p.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQuickItem>
#include <QQuickView>
#include <QScopedValueRollback>
#include <QTest>
#include <QVector2D>
#include <private/qpointingdevice_p.h>
#include <qpa/qwindowsysteminterface.h>

#include <cmath>
#include <memory>

namespace NativeExtras {

// What an item gets of each point
struct Seen {
    int id = -1;
    QEventPoint::State state = QEventPoint::State::Unknown;
    QPointF position, scenePosition, globalPosition;
    QPointF pressPosition, scenePressPosition, sceneGrabPosition;
    QVector2D velocity;
    bool grabbed = false; // this item is the point's exclusive grabber
};

static Seen seen(const QPointerEvent *event, const QEventPoint &point, const QObject *item)
{
    return { point.id(),
             point.state(),
             point.position(),
             point.scenePosition(),
             point.globalPosition(),
             point.pressPosition(),
             point.scenePressPosition(),
             point.sceneGrabPosition(),
             point.velocity(),
             event->exclusiveGrabber(point) == item };
}

// An item that takes every touch, as a control does, and notes what it gets; not what it
// gets of a press that the test's Replayer sends again
class TouchRecorder : public QQuickItem
{
public:
    TouchRecorder() { setAcceptTouchEvents(true); }
    QList<Seen> points;
    int ungrabs = 0;
    int cancels = 0;
    static inline bool s_replaying = false;

protected:
    void touchEvent(QTouchEvent *event) override
    {
        if (event->type() == QEvent::TouchCancel)
            ++cancels;
        if (!s_replaying) {
            for (const QEventPoint &point : event->points())
                points.append(seen(event, point, this));
        }
        event->accept();
    }
    void touchUngrabEvent() override { ++ungrabs; }
};

// The points of the events to the window, before and after the correction: an application
// event filter installed before TouchPrecision's is called after it, one installed after it
// before it. They keep values: an event point shares its data with its copies.
class WindowProbe : public QObject
{
public:
    QList<Seen> points;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (qobject_cast<QQuickWindow *>(watched) && event->isPointerEvent()
            && event->type() != QEvent::TouchCancel) {
            const auto *pe = static_cast<QPointerEvent *>(event);
            if (pe->device()->type() == QInputDevice::DeviceType::TouchScreen) {
                for (const QEventPoint &point : pe->points())
                    points.append(seen(pe, point, nullptr));
            }
        }
        return false;
    }
};

// Sends the window's first touch press again, as an item that held it back does (the
// style's SwipeArea, PlatformScroller's own replay): a copy (QEvent::clone) of the press as
// it reached the window, already corrected, sent with QCoreApplication::sendEvent and so not
// spontaneous. A filter on the window: it runs after the application's filters, so the event
// in flight is the corrected one, as when the replay comes from an application filter after
// the correction. It sends the copy from inside the delivery of the `nestIn`-th event to the
// window after the press (0: never), or when replayNow() is called.
class Replayer : public QObject
{
public:
    int nestIn = 0;
    void replayNow()
    {
        QVERIFY(m_press && m_window);
        const QScopedValueRollback<bool> replaying(TouchRecorder::s_replaying, true);
        QCoreApplication::sendEvent(m_window, m_press.get());
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *window = qobject_cast<QQuickWindow *>(watched);
        if (!window || !event->spontaneous())
            return false;
        switch (event->type()) {
        case QEvent::TouchBegin:
            m_window = window;
            m_press.reset(static_cast<QTouchEvent *>(event)->clone());
            m_seen = 0;
            break;
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
            if (m_press && ++m_seen == nestIn)
                replayNow();
            break;
        default:
            break;
        }
        return false;
    }

private:
    std::unique_ptr<QTouchEvent> m_press;
    QQuickWindow *m_window = nullptr;
    int m_seen = 0;
};

// Hands every touch to the window again with QCoreApplication::sendEvent and drops the
// original, as QQuickWidget forwards the touches of its widget to its offscreen QQuickWindow
// (and an embedder on QQuickRenderControl does): the window gets only events that are not
// spontaneous, each with its own new timestamp. An application filter installed after
// TouchPrecision::start(), so it runs first.
class Forwarder : public QObject
{
protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
            if (event->spontaneous() && qobject_cast<QQuickWindow *>(watched)) {
                QCoreApplication::sendEvent(watched, event);
                return true;
            }
            break;
        default:
            break;
        }
        return false;
    }
};

// Counts the touch events that reach a window
class TouchCounter : public QObject
{
public:
    int count = 0;

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        count += event->isPointerEvent()
                && static_cast<QPointerEvent *>(event)->device()->type()
                        == QInputDevice::DeviceType::TouchScreen;
        return false;
    }
};

class TouchCorrectionTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void itemGetsTheExactPosition();
    void transformedItemGetsTheExactPosition();
    void velocityIsSteady();
    void pressAndGrabStayConsistent();
    void cancelledTouchStartsAfresh();
    void twoFingersEachTheirOwn();
    void stationaryFingerKeepsItsPlace();
    void nothingRecordedChangesNothing();
    void replayedPressChangesNothing_data();
    void replayedPressChangesNothing();
    void velocityAsQt_data();
    void velocityAsQt();
    void restThenLiftIsNoFling();
    void restingFingerBesideAMovingOne();
    void forwardedTouchIsCorrected();
    void popupCopyLeavesTheMainWindowAlone();

private:
    struct Touch {
        int id;
        QPointF position; // exact, in the window
        QEventPoint::State state;
        bool record = true;
    };
    // a fresh stretch of time, so that no record of another test fits
    void newClock() { m_ms += 100000.0; }
    // after `ms` more milliseconds, the touches as Qt's iOS plugin sends them
    void send(double ms, const QList<Touch> &touches)
    {
        m_ms += ms;
        const auto eventMs = ulong(m_ms);
        QList<QWindowSystemInterface::TouchPoint> points;
        for (const Touch &touch : touches) {
            if (touch.record) {
                TouchPrecision::instance()->record(eventMs, touch.position, m_ms);
            }
            QWindowSystemInterface::TouchPoint point;
            point.id = touch.id;
            point.state = touch.state;
            point.area = QRectF(m_view->mapToGlobal(touch.position.toPoint()), QSize(0, 0));
            points.append(point);
        }
        QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                m_view.get(), eventMs, m_device, points);
    }
    void send(double ms, QPointF position, QEventPoint::State state, bool record = true)
    {
        send(ms, { { 0, position, state, record } });
    }
    QPointF global(QPointF windowPosition) const
    {
        return windowPosition + QPointF(m_view->position());
    }
    static bool near(QPointF a, QPointF b) { return QLineF(a, b).length() < 1e-6; }
    static QString text(QPointF p) { return QStringLiteral("(%1, %2)").arg(p.x()).arg(p.y()); }

    QPointingDevice *m_device = nullptr;
    WindowProbe m_before, m_after;
    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_parent = nullptr;
    TouchRecorder *m_item = nullptr;
    double m_ms = 2'000'000'000.4; // far from the clocks of the other tests' touches

public:
    // a step of a touch sequence: after `ms`, these touches
    struct Step {
        double ms;
        QList<Touch> touches;
    };
    // sends the steps on a fresh clock; with `exact` false nothing is recorded, as off iOS
    // (stock Qt), else the touches marked `record`
    QList<Seen> play(const QList<Step> &steps, bool exact, bool wholeMs = false)
    {
        newClock();
        if (wholeMs)
            m_ms = std::floor(m_ms);
        m_item->points.clear();
        for (const Step &step : steps) {
            QList<Touch> touches = step.touches;
            for (Touch &t : touches)
                t.record = exact && t.record;
            send(step.ms, touches);
        }
        return m_item->points;
    }
};

void TouchCorrectionTest::initTestCase()
{
    m_device = QTest::createTouchDevice();
    qApp->installEventFilter(&m_after);
    TouchPrecision::instance()->start();
    qApp->installEventFilter(&m_before);
}

void TouchCorrectionTest::init()
{
    newClock();
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_view->setPosition(70, 40);
    m_parent = new QQuickItem(m_view->contentItem());
    m_parent->setPosition(QPointF(0, 0));
    m_parent->setSize(QSizeF(400, 600));
    m_item = new TouchRecorder;
    m_item->setParentItem(m_parent);
    m_item->setSize(QSizeF(400, 600));
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    m_before.points.clear();
    m_after.points.clear();
}

void TouchCorrectionTest::cleanup()
{
    // a failed test may leave a finger down
    m_ms += 8;
    QWindowSystemInterface::handleTouchCancelEvent<QWindowSystemInterface::SynchronousDelivery>(
            m_view.get(), ulong(m_ms), m_device);
    m_view.reset();
    m_parent = nullptr;
    m_item = nullptr;
}

// A plain item gets the finger's exact position, localized by Qt Quick from the exact scene
// position, where the rounded one is up to half a point off
void TouchCorrectionTest::itemGetsTheExactPosition()
{
    const QPointF exact(100.33, 250.67);
    send(8, exact, QEventPoint::State::Pressed);
    send(8, exact + QPointF(0.33, 0), QEventPoint::State::Updated);
    QCOMPARE(m_item->points.size(), 2);
    const Seen &press = m_item->points[0];
    QVERIFY2(near(press.scenePosition, exact), qPrintable(text(press.scenePosition)));
    QVERIFY2(near(press.position, exact), qPrintable(text(press.position)));
    QVERIFY2(near(press.globalPosition, global(exact)), qPrintable(text(press.globalPosition)));
    const Seen &move = m_item->points[1];
    QVERIFY2(near(move.position, exact + QPointF(0.33, 0)), qPrintable(text(move.position)));
    // as Qt delivered it: whole points
    QCOMPARE(m_before.points.size(), 2);
    QCOMPARE(m_before.points[0].globalPosition, global(QPointF(100, 251)));
    QCOMPARE(m_before.points[1].globalPosition, global(QPointF(101, 251)));
}

// Inside a moved, scaled and rotated parent too: the item's position comes from the exact
// scene position through the item's own mapping
void TouchCorrectionTest::transformedItemGetsTheExactPosition()
{
    m_parent->setPosition(QPointF(37.5, 20.25));
    m_parent->setTransformOrigin(QQuickItem::TopLeft);
    m_parent->setScale(1.5);
    m_parent->setRotation(10);
    m_item->setPosition(QPointF(10, 10));
    m_item->setSize(QSizeF(200, 300));
    const QPointF exact(150.33, 200.67);
    send(8, exact, QEventPoint::State::Pressed);
    send(8, exact + QPointF(0.33, -0.33), QEventPoint::State::Updated);
    QCOMPARE(m_item->points.size(), 2);
    const QPointF expectedPress = m_item->mapFromScene(exact);
    const QPointF expectedMove = m_item->mapFromScene(exact + QPointF(0.33, -0.33));
    QVERIFY2(near(m_item->points[0].position, expectedPress),
             qPrintable(text(m_item->points[0].position) + " expected " + text(expectedPress)));
    QVERIFY2(near(m_item->points[1].position, expectedMove),
             qPrintable(text(m_item->points[1].position) + " expected " + text(expectedMove)));
    // (an item's pressPosition is Qt's position plus the global way back to the press,
    // untransformed: in a scaled item it is no press position, with or without correction)
    QVERIFY2(near(m_item->points[1].scenePressPosition, exact),
             qPrintable(text(m_item->points[1].scenePressPosition)));
    QVERIFY(QLineF(m_item->points[0].position, m_item->mapFromScene(QPointF(150, 201))).length()
            > 0.3);
}

// A slow finger at 14 pt/s: UIKit reports a move for every third of a point, 23.8 ms apart.
// Qt's velocity from whole points and whole milliseconds is off; the corrected one is steady,
// on Qt's scale (0.7 of the speed).
void TouchCorrectionTest::velocityIsSteady()
{
    const double speed = 14.0;
    const double step = 1.0 / 3.0;
    const double interval = step / speed * 1000.0;
    const auto run = [&](bool record) {
        newClock();
        m_item->points.clear();
        QPointF p(100.0, 300.0);
        send(8, p, QEventPoint::State::Pressed, record);
        for (int i = 0; i < 24; ++i) {
            p.rx() += step;
            send(interval, p, QEventPoint::State::Updated, record);
        }
        send(interval, p, QEventPoint::State::Released, record);
        double low = 1e9, high = -1e9;
        for (int i = 2; i < m_item->points.size() - 1; ++i) {
            low = std::min(low, double(m_item->points[i].velocity.x()));
            high = std::max(high, double(m_item->points[i].velocity.x()));
        }
        return std::pair { low, high };
    };
    const auto [roundedLow, roundedHigh] = run(false);
    const auto [exactLow, exactHigh] = run(true);
    qInfo("velocity at 14 pt/s: rounded %.1f to %.1f, exact %.4f to %.4f", roundedLow,
          roundedHigh, exactLow, exactHigh);
    // Qt's own estimate is far off (offscreen: about 30 pt/s; on an iPhone, with the time
    // rounded too, 17 to 78)
    QVERIFY(std::max(std::abs(roundedLow - speed), std::abs(roundedHigh - speed)) > 5);
    // Qt's scale: its filter weighs the newest velocity by 0.7 and the last one, reset by
    // every event, by nothing (0042)
    QVERIFY(std::abs(exactLow - 0.7 * speed) < 1e-3);
    QVERIFY(std::abs(exactHigh - 0.7 * speed) < 1e-3);
}

// The press position is the exact one from the press on, in the event and in the device's
// persistent point; the grab stays with the item and ends with the release
void TouchCorrectionTest::pressAndGrabStayConsistent()
{
    const QPointF press(100.33, 250.67);
    send(8, press, QEventPoint::State::Pressed);
    const auto *device = QPointingDevicePrivate::get(m_device);
    const auto *persistent = device->queryPointById(0);
    QVERIFY(persistent);
    QVERIFY2(near(persistent->eventPoint.globalPressPosition(), global(press)),
             qPrintable(text(persistent->eventPoint.globalPressPosition())));
    QCOMPARE(persistent->exclusiveGrabber.data(), m_item);
    QPointF p = press;
    for (int i = 0; i < 5; ++i) {
        p += QPointF(0.33, 0.33);
        send(8, p, QEventPoint::State::Updated);
    }
    QCOMPARE(m_item->ungrabs, 0); // the grab held through every move
    send(8, p, QEventPoint::State::Released);
    QCOMPARE(m_item->points.size(), 7);
    QVERIFY(!m_item->points.isEmpty());
    for (const Seen &s : std::as_const(m_item->points)) {
        QVERIFY2(near(s.scenePressPosition, press), qPrintable(text(s.scenePressPosition)));
        QVERIFY2(near(s.pressPosition, press), qPrintable(text(s.pressPosition)));
        if (s.state != QEventPoint::State::Pressed) {
            QVERIFY(s.grabbed);
            QVERIFY2(near(s.sceneGrabPosition, press), qPrintable(text(s.sceneGrabPosition)));
        }
    }
    QVERIFY2(near(m_item->points.last().position, p),
             qPrintable(text(m_item->points.last().position)));
    QCOMPARE(m_item->cancels, 0);
    QVERIFY(!device->queryPointById(0)); // the release ended the point and its grab
}

// A cancelled touch ends the grab; the next touch starts at its own exact press, with no
// velocity carried over
void TouchCorrectionTest::cancelledTouchStartsAfresh()
{
    send(8, QPointF(100.33, 250.67), QEventPoint::State::Pressed);
    send(8, QPointF(110.67, 250.67), QEventPoint::State::Updated);
    m_ms += 8;
    QWindowSystemInterface::handleTouchCancelEvent<QWindowSystemInterface::SynchronousDelivery>(
            m_view.get(), ulong(m_ms), m_device);
    qInfo("after the cancel: %d ungrabs, %d cancel events", m_item->ungrabs, m_item->cancels);
    QVERIFY(m_item->ungrabs + m_item->cancels >= 1);
    m_item->points.clear();
    const QPointF press(200.67, 300.33);
    send(8, press, QEventPoint::State::Pressed);
    send(8, press + QPointF(0, 0.33), QEventPoint::State::Updated);
    QCOMPARE(m_item->points.size(), 2);
    QVERIFY2(near(m_item->points[0].scenePressPosition, press),
             qPrintable(text(m_item->points[0].scenePressPosition)));
    QVERIFY2(near(m_item->points[1].scenePressPosition, press),
             qPrintable(text(m_item->points[1].scenePressPosition)));
    QCOMPARE(m_item->points[0].velocity, QVector2D());
    // only the move since the new press: 0.33 pt in 8 ms, on Qt's scale
    QVERIFY2(std::abs(m_item->points[1].velocity.y() - 0.7f * 0.33f / 8 * 1000) < 1e-2,
             qPrintable(QString::number(m_item->points[1].velocity.y())));
    QVERIFY(std::abs(m_item->points[1].velocity.x()) < 1e-3);
    QVERIFY(m_item->points[1].grabbed);
    send(8, press + QPointF(0, 0.33), QEventPoint::State::Released);
}

// Two fingers in one event, each corrected to its own record, with its own velocity
void TouchCorrectionTest::twoFingersEachTheirOwn()
{
    const QPointF a(100.33, 250.67), b(300.67, 120.33);
    send(8, { { 0, a, QEventPoint::State::Pressed }, { 1, b, QEventPoint::State::Pressed } });
    send(10, { { 0, a + QPointF(0.33, 0), QEventPoint::State::Updated },
               { 1, b + QPointF(0, -0.67), QEventPoint::State::Updated } });
    QCOMPARE(m_item->points.size(), 4);
    for (const Seen &s : std::as_const(m_item->points)) {
        const bool first = s.id == 0;
        const QPointF press = first ? a : b;
        const QPointF expected = s.state == QEventPoint::State::Pressed
                ? press
                : press + (first ? QPointF(0.33, 0) : QPointF(0, -0.67));
        QVERIFY2(near(s.scenePosition, expected),
                 qPrintable(QString::number(s.id) + " " + text(s.scenePosition)));
        QVERIFY2(near(s.scenePressPosition, press), qPrintable(text(s.scenePressPosition)));
    }
    const Seen &moveA = m_item->points[2].id == 0 ? m_item->points[2] : m_item->points[3];
    const Seen &moveB = m_item->points[2].id == 1 ? m_item->points[2] : m_item->points[3];
    // on Qt's scale: 0.7 of 0.33 and 0.67 pt in 10 ms
    QVERIFY(std::abs(moveA.velocity.x() - 0.7f * 33.0f) < 1e-2
            && std::abs(moveA.velocity.y()) < 1e-2);
    QVERIFY(std::abs(moveB.velocity.y() + 0.7f * 67.0f) < 1e-2
            && std::abs(moveB.velocity.x()) < 1e-2);
    send(8, { { 0, a + QPointF(0.33, 0), QEventPoint::State::Released },
              { 1, b + QPointF(0, -0.67), QEventPoint::State::Released } });
}

// A finger that stays still while the other moves comes as a stationary point that the system
// reports no record for: it stays at its exact place instead of going back to a whole point
void TouchCorrectionTest::stationaryFingerKeepsItsPlace()
{
    const QPointF a(100.33, 250.67), b(300.67, 120.33);
    send(8, { { 0, a, QEventPoint::State::Pressed }, { 1, b, QEventPoint::State::Pressed } });
    send(8, { { 0, a, QEventPoint::State::Stationary, false },
              { 1, b + QPointF(0.33, 0), QEventPoint::State::Updated } });
    QCOMPARE(m_item->points.size(), 4);
    for (int i = 2; i < 4; ++i) {
        const Seen &s = m_item->points[i];
        const QPointF expected = s.id == 0 ? a : b + QPointF(0.33, 0);
        QVERIFY2(near(s.scenePosition, expected),
                 qPrintable(QString::number(s.id) + " " + text(s.scenePosition)));
    }
    send(8, { { 0, a, QEventPoint::State::Released }, { 1, b, QEventPoint::State::Released } });
}

} // namespace NativeExtras

Q_DECLARE_METATYPE(QList<NativeExtras::TouchCorrectionTest::Step>)

namespace NativeExtras {

using Step = TouchCorrectionTest::Step;

void TouchCorrectionTest::replayedPressChangesNothing_data()
{
    QTest::addColumn<int>("nestIn");
    QTest::addColumn<bool>("atRest");
    QTest::addColumn<bool>("secondFinger");
    QTest::newRow("nested in a move") << 2 << false << false;
    QTest::newRow("nested in the release") << 5 << false << false;
    QTest::newRow("at rest between moves") << 0 << true << false;
    QTest::newRow("nested in a second finger's press") << 2 << false << true;
}

// A press that an item held back and sends again (a copy of the corrected press, not
// spontaneous) is no new touch: the finger's persistent point, its track and the event in
// whose delivery the copy is sent keep their exact positions and velocity
void TouchCorrectionTest::replayedPressChangesNothing()
{
    QFETCH(int, nestIn);
    QFETCH(bool, atRest);
    QFETCH(bool, secondFinger);
    Replayer replayer;
    m_view->installEventFilter(&replayer);
    const auto run = [&](bool replay) {
        newClock();
        m_item->points.clear();
        replayer.nestIn = replay ? nestIn : 0;
        QPointF p(100.33, 250.67);
        const QPointF b(300.67, 120.33);
        send(8, p, QEventPoint::State::Pressed);
        for (int i = 1; i <= 4; ++i) {
            p += QPointF(3.33, 1.67);
            if (i == 2 && secondFinger) {
                send(8, { { 0, p, QEventPoint::State::Updated },
                          { 1, b, QEventPoint::State::Pressed } });
            } else if (secondFinger && i > 2) {
                send(8, { { 0, p, QEventPoint::State::Updated },
                          { 1, b, QEventPoint::State::Stationary, false } });
            } else {
                send(8, p, QEventPoint::State::Updated);
            }
            if (i == 2 && atRest) {
                m_ms += 150;
                if (replay)
                    replayer.replayNow();
            }
        }
        if (secondFinger) {
            send(8, { { 0, p, QEventPoint::State::Released },
                      { 1, b, QEventPoint::State::Released } });
        } else {
            send(8, p, QEventPoint::State::Released);
        }
        return m_item->points;
    };
    const QList<Seen> plain = run(false);
    const QList<Seen> replayed = run(true);
    QCOMPARE(replayed.size(), plain.size());
    for (qsizetype i = 0; i < plain.size(); ++i) {
        const Seen &a = plain[i], &b = replayed[i];
        const QString where = QStringLiteral("point %1 (id %2): ").arg(i).arg(a.id);
        QVERIFY2(near(b.scenePosition, a.scenePosition),
                 qPrintable(where + text(b.scenePosition) + " expected " + text(a.scenePosition)));
        QVERIFY2(near(b.scenePressPosition, a.scenePressPosition),
                 qPrintable(where + text(b.scenePressPosition)));
        QVERIFY2((b.velocity - a.velocity).length() < 1e-3,
                 qPrintable(where + QStringLiteral("velocity (%1, %2) expected (%3, %4)")
                                            .arg(b.velocity.x())
                                            .arg(b.velocity.y())
                                            .arg(a.velocity.x())
                                            .arg(a.velocity.y())));
    }
    m_view->removeEventFilter(&replayer);
}

void TouchCorrectionTest::velocityAsQt_data()
{
    using S = QEventPoint::State;
    QTest::addColumn<QList<Step>>("steps");
    {
        QList<Step> steps { { 8, { { 0, { 100, 300 }, S::Pressed } } } };
        for (int i = 1; i <= 10; ++i)
            steps.append({ 8, { { 0, { 100.0 + 16 * i, 300 }, S::Updated } } });
        steps.append({ 1000, { { 0, { 260, 300 }, S::Released } } });
        QTest::newRow("rest, then a lift") << steps;
    }
    {
        QList<Step> steps { { 8, { { 0, { 100, 300 }, S::Pressed } } } };
        for (int i = 1; i <= 3; ++i)
            steps.append({ 8, { { 0, { 100.0 + 5 * i, 300.0 + 2 * i }, S::Updated } } });
        steps.append({ 8, { { 0, { 115, 306 }, S::Updated } } });
        steps.append({ 8, { { 0, { 115, 306 }, S::Updated } } });
        steps.append({ 8, { { 0, { 120, 306 }, S::Updated } } });
        steps.append({ 8, { { 0, { 120, 306 }, S::Released } } });
        QTest::newRow("a position repeated") << steps;
    }
    {
        QList<Step> steps { { 8, { { 0, { 100, 300 }, S::Pressed } } } };
        const int times[] = { 7, 9, 8, 16, 33, 5 };
        int x = 100;
        for (const int ms : times) {
            x += 4;
            steps.append({ double(ms), { { 0, { double(x), 300 }, S::Updated } } });
        }
        steps.append({ 8, { { 0, { double(x + 3), 300 }, S::Released } } });
        QTest::newRow("uneven times") << steps;
    }
    {
        QList<Step> steps {
            { 8, { { 0, { 100, 300 }, S::Pressed }, { 1, { 300, 120 }, S::Pressed } } }
        };
        for (int i = 1; i <= 4; ++i) {
            steps.append({ 8, { { 0, { 100, 300 }, S::Stationary, false },
                                { 1, { 300.0 + 3 * i, 120 }, S::Updated } } });
        }
        steps.append({ 8, { { 0, { 100, 300 }, S::Released }, { 1, { 312, 120 }, S::Released } } });
        QTest::newRow("two fingers, one resting") << steps;
    }
    {
        QList<Step> steps {
            { 8, { { 0, { 100, 300 }, S::Pressed }, { 1, { 300, 120 }, S::Pressed } } }
        };
        for (const double x : { 104.0, 108.0 }) {
            steps.append({ 8, { { 0, { x, 300 }, S::Updated },
                                { 1, { 300, 120 }, S::Stationary, false } } });
        }
        for (int i = 1; i <= 3; ++i) {
            steps.append({ 8, { { 0, { 108, 300 }, S::Stationary, false },
                                { 1, { 300.0 + 3 * i, 120 }, S::Updated } } });
        }
        steps.append({ 8, { { 0, { 108, 300 }, S::Released }, { 1, { 309, 120 }, S::Released } } });
        QTest::newRow("two fingers, one rests after moving") << steps;
    }
}

// On exact inputs that happen to be whole points and whole milliseconds the corrected
// velocity is the one stock Qt reports (0042): Qt's filter on the same numbers
void TouchCorrectionTest::velocityAsQt()
{
    QFETCH(QList<Step>, steps);
    const QList<Seen> stock = play(steps, false, true);
    const QList<Seen> exact = play(steps, true, true);
    QCOMPARE(exact.size(), stock.size());
    for (qsizetype i = 0; i < stock.size(); ++i) {
        const QVector2D a = stock[i].velocity, b = exact[i].velocity;
        QVERIFY2((a - b).length() < 1e-3,
                 qPrintable(QStringLiteral("point %1 (id %2): (%3, %4), stock Qt (%5, %6)")
                                    .arg(i)
                                    .arg(stock[i].id)
                                    .arg(b.x())
                                    .arg(b.y())
                                    .arg(a.x())
                                    .arg(a.y())));
    }
}

// A finger that drags, comes to rest for a second and lifts without moving reports no fling:
// as in stock Qt, the velocity has no memory of the moves before the rest
void TouchCorrectionTest::restThenLiftIsNoFling()
{
    QPointF p(100.33, 300.67);
    send(8, p, QEventPoint::State::Pressed);
    for (int i = 0; i < 10; ++i) {
        p.rx() += 16.33;
        send(8, p, QEventPoint::State::Updated);
    }
    send(1000, p, QEventPoint::State::Released);
    const QVector2D release = m_item->points.last().velocity;
    qInfo("velocity at the lift after a rest: %.2f", release.x());
    // Qt's rule: 0.7 of the last move's way over the time since the event before
    QVERIFY2(std::abs(release.x() - 0.7f * 16.33f) < 1e-2,
             qPrintable(QString::number(release.x())));
}

// A finger that rests beside a moving one reports the velocity stock Qt does: none while it
// has not moved
void TouchCorrectionTest::restingFingerBesideAMovingOne()
{
    const QPointF a(100.33, 250.67), b(300.67, 120.33);
    send(8, { { 0, a, QEventPoint::State::Pressed }, { 1, b, QEventPoint::State::Pressed } });
    for (int i = 1; i <= 3; ++i) {
        send(8, { { 0, a, QEventPoint::State::Stationary, false },
                  { 1, b + QPointF(0.33 * i, 0), QEventPoint::State::Updated } });
    }
    for (const Seen &s : std::as_const(m_item->points)) {
        if (s.id == 0) {
            QVERIFY2(s.velocity.length() < 1e-3,
                     qPrintable(QStringLiteral("(%1, %2)")
                                        .arg(s.velocity.x())
                                        .arg(s.velocity.y())));
            QVERIFY2(near(s.scenePosition, a), qPrintable(text(s.scenePosition)));
        }
    }
    send(8, { { 0, a, QEventPoint::State::Released }, { 1, b, QEventPoint::State::Released } });
}

// A touch that a host forwards (QQuickWidget, an embedder) is a real one, though not
// spontaneous: it is corrected, with its own velocity. Only a replay, a copy of an event that
// was already seen, is left as it is.
void TouchCorrectionTest::forwardedTouchIsCorrected()
{
    Forwarder forwarder;
    qApp->installEventFilter(&forwarder);
    QPointF p(100.33, 250.67);
    send(8, p, QEventPoint::State::Pressed);
    for (int i = 0; i < 3; ++i) {
        p += QPointF(0.33, 0);
        send(8, p, QEventPoint::State::Updated);
    }
    send(8, p, QEventPoint::State::Released);
    qApp->removeEventFilter(&forwarder);
    QCOMPARE(m_item->points.size(), 5);
    QVERIFY2(near(m_item->points[0].scenePosition, QPointF(100.33, 250.67)),
             qPrintable(text(m_item->points[0].scenePosition)));
    QVERIFY2(near(m_item->points[3].scenePosition, p),
             qPrintable(text(m_item->points[3].scenePosition)));
    // Qt's rule on the exact way: 0.7 of 0.33 pt in 8 ms
    QVERIFY2(std::abs(m_item->points[3].velocity.x() - 0.7f * 0.33f / 8 * 1000) < 1e-2,
             qPrintable(QString::number(m_item->points[3].velocity.x())));
}

// A popup window open beside the finger: no touch is corrected twice. Qt Gui 6.11.3 gives
// every touch to the open popup window (offscreen: all 6, the window under the finger none),
// so nothing reaches the main window then. Should Qt ever send the popup a copy first and
// then the touch to the window under the finger (QWindowPrivate::forwardToPopup), the main
// window's item must get its exact positions and velocity as without the popup.
void TouchCorrectionTest::popupCopyLeavesTheMainWindowAlone()
{
    int toPopup = 0;
    const auto run = [&](bool popup) {
        newClock();
        m_item->points.clear();
        std::unique_ptr<QQuickWindow> window;
        TouchCounter counter;
        if (popup) {
            window = std::make_unique<QQuickWindow>();
            window->setFlags(Qt::Popup);
            window->setGeometry(QRect(m_view->position() + QPoint(300, 500), QSize(80, 80)));
            window->installEventFilter(&counter);
            window->show();
            if (!QTest::qWaitForWindowExposed(window.get()))
                return QList<Seen>();
        }
        QPointF p(100.33, 250.67);
        send(8, p, QEventPoint::State::Pressed);
        for (int i = 0; i < 4; ++i) {
            p += QPointF(0.33, 0.33);
            send(8, p, QEventPoint::State::Updated);
        }
        send(8, p, QEventPoint::State::Released);
        toPopup = counter.count;
        return m_item->points;
    };
    const QList<Seen> plain = run(false);
    const QList<Seen> withPopup = run(true);
    qInfo("with the popup: %d touch events to it, %d points to the main window's item", toPopup,
          int(withPopup.size()));
    QVERIFY(toPopup > 0);
    if (withPopup.isEmpty())
        return; // the popup took the touch: nothing to correct twice
    QCOMPARE(withPopup.size(), plain.size());
    for (qsizetype i = 0; i < plain.size(); ++i) {
        QVERIFY2(near(withPopup[i].scenePosition, plain[i].scenePosition),
                 qPrintable(QString::number(i) + " " + text(withPopup[i].scenePosition)));
        QVERIFY2((withPopup[i].velocity - plain[i].velocity).length() < 1e-3,
                 qPrintable(QStringLiteral("%1: (%2, %3) expected (%4, %5)")
                                    .arg(i)
                                    .arg(withPopup[i].velocity.x())
                                    .arg(withPopup[i].velocity.y())
                                    .arg(plain[i].velocity.x())
                                    .arg(plain[i].velocity.y())));
    }
}

// Off iOS nothing is recorded: the points reach Qt Quick exactly as delivered
void TouchCorrectionTest::nothingRecordedChangesNothing()
{
    QPointF p(100.0, 250.0);
    send(8, p, QEventPoint::State::Pressed, false);
    for (int i = 0; i < 4; ++i) {
        p += QPointF(1, 2);
        send(9, p, QEventPoint::State::Updated, false);
    }
    send(8, p, QEventPoint::State::Released, false);
    QCOMPARE(m_before.points.size(), 6);
    QCOMPARE(m_after.points.size(), 6);
    for (int i = 0; i < 6; ++i) {
        const Seen &b = m_before.points[i], &a = m_after.points[i];
        QCOMPARE(a.position, b.position);
        QCOMPARE(a.scenePosition, b.scenePosition);
        QCOMPARE(a.globalPosition, b.globalPosition);
        QCOMPARE(a.scenePressPosition, b.scenePressPosition);
        QCOMPARE(a.velocity, b.velocity);
    }
    QVERIFY(!m_item->points.isEmpty());
    QCOMPARE(m_item->points.last().scenePosition, QPointF(104, 258));
}

} // namespace NativeExtras

// A process that makes its application again (a test runner, an embedder): start() under
// the second application corrects again, with a filter of its own. Run with
// --recreate-application; returns the exit code.
static int recreateApplication(char *program)
{
    using namespace NativeExtras;
    qputenv("QT_QPA_PLATFORM", "offscreen");
    int argc = 1;
    char *argv[] = { program, nullptr };
    {
        QGuiApplication first(argc, argv);
        TouchPrecision::instance()->start();
    }
    QGuiApplication second(argc, argv);
    TouchPrecision::instance()->start();
    QPointingDevice *device = QTest::createTouchDevice();
    QQuickView view;
    view.resize(400, 600);
    auto *item = new TouchRecorder;
    item->setParentItem(view.contentItem());
    item->setSize(QSizeF(400, 600));
    view.show();
    if (!QTest::qWaitForWindowExposed(&view))
        return 2;
    const QPointF exact(100.33, 250.67);
    const ulong ms = 3'000'000'000;
    TouchPrecision::instance()->record(ms, exact, double(ms));
    QWindowSystemInterface::TouchPoint point;
    point.id = 0;
    point.state = QEventPoint::State::Pressed;
    point.area = QRectF(view.mapToGlobal(exact.toPoint()), QSize(0, 0));
    QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
            &view, ms, device, { point });
    if (item->points.isEmpty() || QLineF(item->points[0].scenePosition, exact).length() > 1e-6) {
        qWarning("not corrected under the second application: %s",
                 item->points.isEmpty()
                         ? "no point"
                         : qPrintable(QStringLiteral("(%1, %2)")
                                              .arg(item->points[0].scenePosition.x())
                                              .arg(item->points[0].scenePosition.y())));
        return 1;
    }
    qInfo("corrected under the second application");
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc > 1 && qstrcmp(argv[argc - 1], "--recreate-application") == 0)
        return recreateApplication(argv[0]);
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::TouchCorrectionTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "touchcorrectiontest.moc"
