// SPDX-License-Identifier: BSD-3-Clause
// The frames around the lift of a finger: what it let go of moves on from the last position
// shown, without showing it twice.
#include "pagenavigator.h"
#include "platformscroller.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QScreen>
#include <QTest>
#include <qpa/qwindowsysteminterface.h>

#include <memory>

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

class FlingStartTest : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void movesInTheFirstFrame_data();
    void movesInTheFirstFrame();
    void startedInsideAFrame();
    void stretchRecedesInTheFirstFrame();
    void pageMovesInTheFirstFrame_data();
    void pageMovesInTheFirstFrame();

private:
    double contentY() const { return m_list->property("contentY").toDouble(); }
    void flick(double speed);

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_list = nullptr;
    PlatformScroller *m_s = nullptr;
};

void FlingStartTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    QQmlComponent component(m_view->engine());
    component.setData(kScene, QUrl("flingstarttest.qml"));
    m_list = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_list, qPrintable(component.errorString()));
    m_list->setParentItem(m_view->contentItem());
    m_s = new PlatformScroller;
    m_s->setParent(m_list);
    m_s->setTarget(m_list);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void FlingStartTest::cleanup()
{
    delete m_list;
    m_list = nullptr;
    m_view.reset();
}

// a finger going up at `speed` points per second, 120 samples a second, lifted at the end
void FlingStartTest::flick(double speed)
{
    m_list->setProperty("contentY", 3000.0);
    m_s->pointerDown(QPointF(200, 500), 1000);
    double ms = 0;
    for (int i = 1; i < 14; ++i) {
        ms = i * 1000.0 / 120.0;
        m_s->pointerMove(QPointF(200, 500 - speed * ms / 1000.0), 1000 + ms);
    }
    m_s->pointerUp(QPointF(200, 500 - speed * ms / 1000.0), 1000 + ms);
}

void FlingStartTest::movesInTheFirstFrame_data()
{
    QTest::addColumn<PlatformScroller::Physics>("physics");
    QTest::newRow("bouncing") << PlatformScroller::Bouncing;
    QTest::newRow("clamping") << PlatformScroller::Clamping;
}

// The clock ticks after a frame was taken. That frame shows the list where the finger left
// it, which is the fling's time 0, so the first tick is for the time one refresh later.
void FlingStartTest::movesInTheFirstFrame()
{
    QFETCH(PlatformScroller::Physics, physics);
    m_s->setPhysics(physics);
    flick(1200);
    QVERIFY(m_s->m_sim);
    const double lifted = contentY();
    const double interval = 1000.0 / m_view->screen()->refreshRate();
    const double frames = 5000; // the time of the frame, any origin
    double last = lifted;
    for (int i = 0; i < 5; ++i) {
        const double expected = m_s->m_sim->x(std::round((i + 1) * interval * 1000) / 1e6);
        m_s->frameTick(frames + i * interval);
        QVERIFY(std::abs(contentY() - expected) < 1e-3);
        // about a step of the finger's speed, none left out and none doubled
        const double steps = (contentY() - last) / (1200 * interval / 1000);
        QVERIFY2(steps > 0.6 && steps < 1.4, qPrintable(QString::number(steps)));
        last = contentY();
    }
}

// a simulation another one hands over to inside a tick (a spring after a fling): its time 0
// is what this tick sets, and nothing was shown of it yet
void FlingStartTest::startedInsideAFrame()
{
    m_s->setPhysics(PlatformScroller::Bouncing);
    flick(1200);
    m_s->goBallistic(800, 7000);
    const double before = contentY();
    m_s->frameTick(7000);
    QVERIFY(std::abs(contentY() - before) < 1e-6);
}

// pulled over the top edge and let go (Android)
void FlingStartTest::stretchRecedesInTheFirstFrame()
{
    m_s->setPhysics(PlatformScroller::Clamping);
    m_s->pointerDown(QPointF(200, 100), 1000);
    for (int i = 1; i < 14; ++i)
        m_s->pointerMove(QPointF(200, 100 + 10 * i), 1000 + i * 8);
    m_s->pointerMove(QPointF(200, 230), 1200); // at rest: no fling
    m_s->pointerUp(QPointF(200, 230), 1300);
    const double pulled = m_s->m_stretch.overscroll();
    QVERIFY(std::abs(pulled) > 0.001);
    QVERIFY(m_s->m_stretch.animating());
    m_s->stretchTick(5000);
    QVERIFY(std::abs(m_s->m_stretch.overscroll()) < std::abs(pulled));
}

void FlingStartTest::pageMovesInTheFirstFrame_data()
{
    QTest::addColumn<double>("travel"); // of the finger, in points: which way the page goes on
    QTest::newRow("back") << 300.0;
    QTest::newRow("stays") << 100.0;
}

void FlingStartTest::pageMovesInTheFirstFrame()
{
    QFETCH(double, travel);
    QQmlComponent page(m_view->engine());
    page.setData("import QtQuick\nItem { }", QUrl("page.qml"));
    PageNavigator navigator;
    QQmlEngine::setContextForObject(&navigator, m_view->engine()->rootContext());
    navigator.setPageTransition(PageNavigator::SlideTransition);
    navigator.setSize(QSizeF(400, 600));
    navigator.setParentItem(m_view->contentItem());
    navigator.push(&page, {}, true);
    QVERIFY(navigator.push(&page));
    const double interval = 1000.0 / m_view->screen()->refreshRate();
    QCOMPARE(navigator.m_transition.top, 1.0);
    navigator.frameTick(5000);
    QVERIFY(navigator.m_transition.top < 1.0); // a push, too
    for (int i = 1; i < 100; ++i)
        navigator.frameTick(5000 + i * interval);
    QCOMPARE(navigator.m_transition.top, 0.0);

    navigator.edgePress(QPointF(5, 300), 1000, 0, false);
    for (int i = 1; i <= 20; ++i)
        navigator.edgeMove(QPointF(5 + travel * i / 20, 300), 1000 + i * 8);
    navigator.edgeMove(QPointF(5 + travel, 300), 1300); // at rest: the position decides
    const double dragged = navigator.m_transition.top;
    QVERIFY(dragged > 0.1);
    navigator.edgeRelease(1400);
    QCOMPARE(navigator.m_transition.top, dragged);
    navigator.frameTick(9000);
    if (travel > 200)
        QVERIFY(navigator.m_transition.top > dragged);
    else
        QVERIFY(navigator.m_transition.top < dragged);
}

} // namespace NativeExtras

QTEST_MAIN(NativeExtras::FlingStartTest)
#include "flingstarttest.moc"
