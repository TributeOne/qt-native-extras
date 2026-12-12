// SPDX-License-Identifier: BSD-3-Clause
// Tests of what PlatformScroller still touches when it, or the list it scrolls, goes away in
// the middle of its work: a handler of the list's contentYChanged that deletes the scroller,
// and a list deleted while its content is stretched. A use of freed memory often passes
// unseen, so the deleted scroller's memory is kept here and checked for later writes. Runs
// offscreen.
#include "flutterphysics.h"
#include "platformscroller.h"

#include <QList>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QTest>
#include <QWheelEvent>

#include <cstddef>
#include <cstring>
#include <memory>
#include <utility>

namespace NativeExtras {

static const char *const kScene = R"(
import QtQuick

ListView {
    width: 400
    height: 600
    model: 100
    delegate: Item { width: 400; height: 48 }
}
)";

// a frame at 120 Hz
constexpr double kFrameMs = 1000.0 / 120.0;

// A scroller whose memory outlives it: the delete leaves zeros there (so that the code under
// test reads harmless values) and a one at each marked member, so that a write of zero shows
// too. Any difference later is a write into freed memory.
class KeptScroller : public PlatformScroller
{
public:
    static void *operator new(std::size_t size)
    {
        if (size > sizeof(s_memory))
            qFatal("KeptScroller: %zu bytes do not fit", size);
        s_deleted = false;
        s_marked.clear();
        return s_memory;
    }
    static void operator delete(void *, std::size_t)
    {
        std::memset(s_memory, 0, sizeof(s_memory));
        for (const std::ptrdiff_t i : std::as_const(s_marked))
            s_memory[i] = std::byte(1);
        s_deleted = true;
    }
    static void mark(const void *address)
    {
        s_marked.append(static_cast<const std::byte *>(address) - s_memory);
    }
    static bool deleted() { return s_deleted; }
    static bool writtenAfterDelete()
    {
        for (std::size_t i = 0; i < sizeof(s_memory); ++i) {
            if (s_memory[i] != std::byte(s_marked.contains(std::ptrdiff_t(i)) ? 1 : 0))
                return true;
        }
        return false;
    }

private:
    alignas(std::max_align_t) static inline std::byte s_memory[16384];
    static inline QList<std::ptrdiff_t> s_marked;
    static inline bool s_deleted = true;
};

class ScrollerLifetimeTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void deletedInFrame_data();
    void deletedInFrame();
    void deletedInDrag_data();
    void deletedInDrag();
    void deletedWhileSettling_data();
    void deletedWhileSettling();
    void targetDeletedWhileStretched();

protected slots:
    // the application's handler of contentYChanged
    void deleteScroller()
    {
        delete m_s;
        m_s = nullptr;
    }

private:
    // what reaches the scroller while a move of the list's own is not judged yet
    enum class Input {
        Press,
        FingerMove,
        FingerLift,
        TouchCancel,
        Wheel,
        TrackpadBegin,
        TrackpadUpdate,
        TrackpadMomentum,
        TrackpadEnd,
        Dimensions,
        TopMargin,
        PhysicsChange,
        Frame,
    };
    void prepare(Input input);
    void send(Input input);
    void wheel(Qt::ScrollPhase phase)
    {
        QWheelEvent event(QPointF(200, 300), QPointF(200, 300), QPoint(0, -10), QPoint(0, -10),
                          Qt::NoButton, Qt::NoModifier, phase, false);
        m_s->wheelEvent(&event);
    }
    void addPhysicsRows();
    void deleteAtNextMove()
    {
        // what the scroller sets after a move, often to zero: the end of its write, a new
        // activity, the dimensions and the top margin it has seen
        KeptScroller::mark(&m_s->m_writing);
        KeptScroller::mark(&m_s->m_ignorePointer);
        KeptScroller::mark(&m_s->m_dimViewport);
        KeptScroller::mark(&m_s->m_lastTopMargin);
        QVERIFY(connect(m_list, SIGNAL(contentYChanged()), this, SLOT(deleteScroller())));
    }

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_list = nullptr;
    PlatformScroller *m_s = nullptr;
};

void ScrollerLifetimeTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    QQmlComponent component(m_view->engine());
    component.setData(kScene, QUrl("scrollerlifetimetest.qml"));
    m_list = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_list, qPrintable(component.errorString()));
    m_list->setParentItem(m_view->contentItem());
    m_s = new KeptScroller; // owned by this test, not by the list
    m_s->m_testMode = true; // frames by hand
    m_s->setTarget(m_list);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    m_list->ensurePolished();
    m_s->setPixels(1000);
}

void ScrollerLifetimeTest::cleanup()
{
    delete m_s;
    m_s = nullptr;
    delete m_list;
    m_list = nullptr;
    m_view.reset();
}

void ScrollerLifetimeTest::addPhysicsRows()
{
    QTest::addColumn<PlatformScroller::Physics>("physics");
    QTest::newRow("bouncing") << PlatformScroller::Bouncing;
    QTest::newRow("clamping") << PlatformScroller::Clamping;
}

void ScrollerLifetimeTest::deletedInFrame_data()
{
    addPhysicsRows();
}

// A fling's frame moves the list, and the handler of that move deletes the scroller
void ScrollerLifetimeTest::deletedInFrame()
{
    QFETCH(PlatformScroller::Physics, physics);
    m_s->setPhysics(physics);
    m_s->goBallistic(3000);
    m_s->frameTick(0);
    deleteAtNextMove();
    m_s->frameTick(kFrameMs);
    QVERIFY(KeptScroller::deleted());
    QVERIFY(!KeptScroller::writtenAfterDelete());
}

void ScrollerLifetimeTest::deletedInDrag_data()
{
    addPhysicsRows();
}

// The same for the move of a finger
void ScrollerLifetimeTest::deletedInDrag()
{
    QFETCH(PlatformScroller::Physics, physics);
    m_s->setPhysics(physics);
    QVERIFY(m_s->pointerDown(QPointF(200, 400), 0));
    QCOMPARE(m_s->m_touch.state, PlatformScroller::Touch::Dragging);
    m_s->pointerMove(QPointF(200, 360), 8);
    deleteAtNextMove();
    m_s->pointerMove(QPointF(200, 320), 16);
    QVERIFY(KeptScroller::deleted());
    QVERIFY(!KeptScroller::writtenAfterDelete());
}

void ScrollerLifetimeTest::deletedWhileSettling_data()
{
    QTest::addColumn<Input>("input");
    QTest::newRow("press") << Input::Press;
    QTest::newRow("finger move") << Input::FingerMove;
    QTest::newRow("finger lift") << Input::FingerLift;
    QTest::newRow("touch cancel") << Input::TouchCancel;
    QTest::newRow("wheel") << Input::Wheel;
    QTest::newRow("trackpad begin") << Input::TrackpadBegin;
    QTest::newRow("trackpad update") << Input::TrackpadUpdate;
    QTest::newRow("trackpad momentum") << Input::TrackpadMomentum;
    QTest::newRow("trackpad end") << Input::TrackpadEnd;
    QTest::newRow("dimensions") << Input::Dimensions;
    QTest::newRow("top margin") << Input::TopMargin;
    QTest::newRow("physics") << Input::PhysicsChange;
    QTest::newRow("frame") << Input::Frame;
}

// the activity the input meets: a finger's or a trackpad's drag, or a spring back
void ScrollerLifetimeTest::prepare(Input input)
{
    const double overscrolled = m_s->minExtent() - 80;
    switch (input) {
    case Input::FingerMove:
    case Input::FingerLift:
    case Input::TouchCancel:
        QVERIFY(m_s->pointerDown(QPointF(200, 300), 0));
        m_s->setPixels(overscrolled);
        break;
    case Input::TrackpadUpdate:
    case Input::TrackpadMomentum:
    case Input::TrackpadEnd:
        wheel(Qt::ScrollBegin);
        wheel(Qt::ScrollUpdate);
        m_s->setPixels(overscrolled);
        break;
    default:
        m_s->setPixels(overscrolled);
        m_s->goBallistic(0.0);
        break;
    }
    QVERIFY(m_s->m_activity != PlatformScroller::Activity::Idle);
}

void ScrollerLifetimeTest::send(Input input)
{
    switch (input) {
    case Input::Press: m_s->pointerDown(QPointF(200, 300), 8); break;
    case Input::FingerMove: m_s->pointerMove(QPointF(200, 340), 8); break;
    case Input::FingerLift: m_s->pointerUp(QPointF(200, 300), 8); break;
    case Input::TouchCancel: m_s->cancelTouch(); break;
    case Input::Wheel: wheel(Qt::NoScrollPhase); break;
    case Input::TrackpadBegin: wheel(Qt::ScrollBegin); break;
    case Input::TrackpadUpdate: wheel(Qt::ScrollUpdate); break;
    case Input::TrackpadMomentum: wheel(Qt::ScrollMomentum); break;
    case Input::TrackpadEnd: wheel(Qt::ScrollEnd); break;
    case Input::Dimensions: m_s->onDimensionsChanged(); break;
    case Input::TopMargin: m_s->onTopMarginChanged(); break;
    case Input::PhysicsChange: m_s->setPhysics(PlatformScroller::Clamping); break;
    case Input::Frame: m_s->frameTick(kFrameMs); break;
    }
}

// The list put an overscrolled content onto its bound, and the scroller had to leave that
// move unjudged (settlePending). The next input settles it: the scroller writes its position
// back, and the handler of that move deletes the scroller. The unjudged move is set up by
// hand; topedgetest.cpp has the layout passes that cause one.
void ScrollerLifetimeTest::deletedWhileSettling()
{
    QFETCH(Input, input);
    m_s->setPhysics(PlatformScroller::Bouncing);
    prepare(input);
    const double written = m_s->m_written;
    const double bound = m_s->minExtent();
    m_s->m_writing = true; // keeps the scroller from judging the move at once
    m_list->setProperty("contentY", bound);
    m_s->m_writing = false;
    m_s->m_pending = PlatformScroller::Pending { bound, written };
    deleteAtNextMove();
    send(input);
    QVERIFY(KeptScroller::deleted());
    QVERIFY(!KeptScroller::writtenAfterDelete());
}

// The list goes while its content is stretched, and the scroller stays: the stretch's next
// frame has no content to transform
void ScrollerLifetimeTest::targetDeletedWhileStretched()
{
    m_s->setPhysics(PlatformScroller::Clamping);
    m_s->setPixels(m_s->minExtent());
    m_s->clampedMove(m_s->minExtent() - 100, 0.0, true);
    QVERIFY(m_s->m_stretch.overscroll() != 0.0);
    QVERIFY(m_s->m_content);
    delete m_list;
    m_list = nullptr;
    QVERIFY(!m_s->m_target);
    QVERIFY(!m_s->m_content);
    m_s->applyStretch();
    m_s->resetStretch();
}

} // namespace NativeExtras

QTEST_MAIN(NativeExtras::ScrollerLifetimeTest)
#include "scrollerlifetimetest.moc"
