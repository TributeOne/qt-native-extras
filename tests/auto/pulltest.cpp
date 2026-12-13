// SPDX-License-Identifier: BSD-3-Clause
// PlatformScroller.dragging, dragDistance and stretchAtStart: what a pull to refresh reads, as
// Flutter's RefreshIndicator does (material/refresh_indicator.dart). The numbers are those of
// Flutter 3.47.9 for the same moves in a viewport of 600: the sum of -scrollDelta and
// -overscroll since the drag began.
#include "platformscroller.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <memory>

namespace NativeExtras {

static const char *const kScene = R"(
import QtQuick

ListView {
    width: 400; height: 600
    model: 100
    delegate: Item { width: 400; height: 60 }
}
)";

class PullTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { m_device = QTest::createTouchDevice(); }
    void init();
    void cleanup();
    void pull_data();
    void pull();
    void beginsBeforeTheFirstMove();
    void goesOnAfterTheLift();
    void everyDragBeginsAtZero();
    void insideTheList();
    void canceled();
    void nothingAfterTheEnd();
    void noStretchAtTheStart();
    void stretchAtTheEndStays();

private:
    void press(int y) { QTest::touchEvent(m_view.get(), m_device).press(0, at(y)); }
    void moveTo(int y);
    void release(int y) { QTest::touchEvent(m_view.get(), m_device).release(0, at(y)); }
    QPoint at(int y) const { return QPoint(200, y); }
    double contentY() const { return m_list->property("contentY").toDouble(); }
    double stretch() const { return qAbs(m_scroller->m_stretch.overscroll()); }

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQuickItem> m_list;
    PlatformScroller *m_scroller = nullptr;
};

void PullTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    QQmlComponent component(m_view->engine());
    component.setData(kScene, QUrl("pulltest.qml"));
    m_list.reset(qobject_cast<QQuickItem *>(component.create()));
    QVERIFY2(m_list, qPrintable(component.errorString()));
    m_list->setParentItem(m_view->contentItem());
    m_scroller = new PlatformScroller;
    m_scroller->setParent(m_list.get());
    m_scroller->setProperty("tapEnabled", false); // alone with the touch: it drags at once
    m_scroller->setPhysics(PlatformScroller::Bouncing);
    m_scroller->setTarget(m_list.get());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void PullTest::cleanup()
{
    m_list.reset();
    m_view.reset();
}

void PullTest::moveTo(int y)
{
    QTest::qWait(8);
    QTest::touchEvent(m_view.get(), m_device).move(0, at(y));
}

void PullTest::pull_data()
{
    QTest::addColumn<PlatformScroller::Physics>("physics");
    QTest::addColumn<QList<double>>("out");  // after 20, 30, 100, 200 and 300 of the finger
    QTest::addColumn<QList<double>>("back"); // after 10 to 50 back
    QTest::newRow("bouncing") << PlatformScroller::Bouncing
                              << QList<double> { 10.08, 15.11, 48.02, 89.07, 124.42 }
                              << QList<double> { 121.02, 117.57, 114.06, 110.51, 106.91 };
    QTest::newRow("clamping") << PlatformScroller::Clamping
                              << QList<double> { 20, 30, 100, 200, 300 }
                              << QList<double> { 290, 280, 270, 260, 250 };
}

// also what the finger takes back counts, whether the content or its stretch gives way
void PullTest::pull()
{
    QFETCH(PlatformScroller::Physics, physics);
    QFETCH(QList<double>, out);
    QFETCH(QList<double>, back);
    m_scroller->setPhysics(physics);
    press(200);
    QList<double> distances;
    for (int moved = 10; moved <= 300; moved += 10) {
        moveTo(200 + moved);
        if (QList<int> { 20, 30, 100, 200, 300 }.contains(moved))
            distances.append(m_scroller->dragDistance());
    }
    for (qsizetype i = 0; i < out.size(); ++i)
        QVERIFY2(qAbs(distances[i] - out[i]) < 0.01, qPrintable(QString::number(distances[i])));
    for (qsizetype i = 0; i < back.size(); ++i) {
        moveTo(490 - 10 * int(i));
        QVERIFY2(qAbs(m_scroller->dragDistance() - back[i]) < 0.01,
                 qPrintable(QString::number(m_scroller->dragDistance())));
    }
    const bool clamping = physics == PlatformScroller::Clamping;
    QCOMPARE(contentY(), clamping ? 50.0 : -m_scroller->dragDistance());
    release(450);
}

// the style looks then whether the list is at its start
void PullTest::beginsBeforeTheFirstMove()
{
    press(200);
    moveTo(260);
    release(260);
    QTRY_VERIFY(!m_scroller->scrolling());
    m_list->setProperty("contentY", 500);
    QList<double> seen;
    connect(m_scroller, &PlatformScroller::draggingChanged, this, [this, &seen] {
        if (m_scroller->dragging())
            seen = { contentY(), m_scroller->dragDistance() };
    });
    press(200);
    moveTo(230);
    QCOMPARE(seen, (QList<double> { 500, 0 }));
    release(230);
}

// the list springs back, and the distance with it; a short fling may go further out first
void PullTest::goesOnAfterTheLift()
{
    press(200);
    for (int y = 210; y <= 260; y += 10)
        moveTo(y);
    const double lifted = m_scroller->dragDistance();
    release(260);
    QVERIFY(!m_scroller->dragging());
    QVERIFY(m_scroller->scrolling());
    double furthest = 0;
    connect(m_scroller, &PlatformScroller::dragDistanceChanged, this, [this, &furthest] {
        furthest = qMax(furthest, m_scroller->dragDistance());
        QCOMPARE(m_scroller->dragDistance(), -contentY());
    });
    QTRY_VERIFY(!m_scroller->scrolling());
    QVERIFY2(furthest > lifted, qPrintable(QString::number(furthest)));
    QVERIFY(qAbs(m_scroller->dragDistance()) < 0.01);
}

void PullTest::everyDragBeginsAtZero()
{
    m_scroller->setPhysics(PlatformScroller::Clamping);
    for (int i = 0; i < 2; ++i) {
        press(200);
        QCOMPARE(m_scroller->dragDistance(), 0.0);
        moveTo(240);
        QCOMPARE(m_scroller->dragDistance(), 40.0);
        QTest::qWait(60);
        release(240);
        QTRY_VERIFY(!m_scroller->scrolling());
        QCOMPARE(m_scroller->dragDistance(), 40.0);
    }
}

void PullTest::insideTheList()
{
    m_scroller->setPhysics(PlatformScroller::Clamping);
    m_list->setProperty("contentY", 30);
    press(200);
    moveTo(180);
    QCOMPARE(m_scroller->dragDistance(), -20.0);
    moveTo(270); // 50 to the start, 40 beyond it
    QCOMPARE(contentY(), 0.0);
    QCOMPARE(m_scroller->dragDistance(), 70.0);
    release(270);
}

void PullTest::canceled()
{
    press(200);
    moveTo(240);
    QVERIFY(m_scroller->dragging());
    m_scroller->cancelTouch();
    QVERIFY(!m_scroller->dragging());
    QTest::touchEvent(m_view.get(), m_device).release(0, at(240));
}

// what moves the content without a drag is none of it
void PullTest::nothingAfterTheEnd()
{
    m_scroller->setPhysics(PlatformScroller::Clamping);
    press(200);
    moveTo(240);
    QTest::qWait(60);
    release(240);
    QTRY_VERIFY(!m_scroller->scrolling());
    QSignalSpy spy(m_scroller, &PlatformScroller::dragDistanceChanged);
    m_list->setProperty("contentY", 300);
    QTest::wheelEvent(m_view.get(), at(300), QPoint(0, -120));
    QTest::qWait(50);
    QVERIFY(contentY() >= 300);
    QCOMPARE(spy.count(), 0);
}

// Flutter's RefreshIndicator forbids the stretch until it is armed, at 100 here: the move that
// arms it does not stretch yet, and the stretch begins at zero with the next one.
void PullTest::noStretchAtTheStart()
{
    m_scroller->setPhysics(PlatformScroller::Clamping);
    m_scroller->setStretchAtStart(false);
    connect(m_scroller, &PlatformScroller::dragDistanceChanged, this,
            [this] { m_scroller->setStretchAtStart(m_scroller->dragDistance() >= 100); });
    press(200);
    for (int y = 210; y <= 300; y += 10) {
        moveTo(y);
        QTest::qWait(16);
        QCOMPARE(stretch(), 0.0);
    }
    QCOMPARE(m_scroller->dragDistance(), 100.0);
    moveTo(310);
    QTest::qWait(500); // the stretch has come to rest
    const double armed = stretch();
    release(310);
    QTRY_COMPARE(stretch(), 0.0);
    disconnect(m_scroller, &PlatformScroller::dragDistanceChanged, this, nullptr);
    m_scroller->setStretchAtStart(true);
    press(200);
    moveTo(210);
    QTest::qWait(500);
    QVERIFY(armed > 0);
    QVERIFY2(qAbs(armed - stretch()) < 1e-4, qPrintable(QString::number(armed - stretch())));
    release(210);
}

void PullTest::stretchAtTheEndStays()
{
    m_scroller->setPhysics(PlatformScroller::Clamping);
    m_scroller->setStretchAtStart(false);
    m_list->setProperty("contentY", 100 * 60 - 600);
    press(400);
    moveTo(300);
    QTRY_VERIFY(stretch() > 0);
    release(300);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::PullTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "pulltest.moc"
