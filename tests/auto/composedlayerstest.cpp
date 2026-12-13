// SPDX-License-Identifier: BSD-3-Clause
// Tests of ComposedLayers, which keeps iOS from showing Qt's layers without its compositor
// right after an activation (refreshrate_ios.mm; that this gives the full rate shows only in
// a recording of a device's display). The layer is a stand-in, and where Qt makes its own
// opaque again, at a return or a rotation, the test does so right before beforeFrameBegin(),
// as Qt's render loop does. Runs offscreen.
#include "composedlayers_p.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QTest>
#include <QThread>

#include <atomic>
#include <memory>

using namespace std::chrono_literals;

namespace NativeExtras {

namespace {

constexpr auto hold = 150ms;

struct FakeLayer
{
    std::atomic<bool> opaque { true };
    std::atomic<int> calls { 0 };
};

} // namespace

class ComposedLayersTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void launch();
    void firstWindowLongAfterTheActivation();
    void alreadyActive();
    void returnFromTheBackground();
    void sizeChangeWithinTheTime();
    void sizeChangeAfterwards();
    void leftAgainAtOnce();
    void keyboard();
    void keyboardTwice();
    void keyboardDuringTheActivation_data();
    void keyboardDuringTheActivation();
    void keyboardOutsideTheActivation();
    void alphaChannel();
    void severalWindows();
    void windowWithoutSuchALayer();
    void surfaceMadeAgain();
    void windowGone();
    void renderThread();

private:
    static void state(Qt::ApplicationState state)
    {
        emit qGuiApp->applicationStateChanged(state);
    }
    static void show(QWindow *window)
    {
        window->resize(100, 100);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
    }
    // the first frame after Qt set up its swap chain (again)
    static void frameAfterSetup(QQuickWindow *window, FakeLayer *layer)
    {
        layer->opaque = true;
        emit window->beforeFrameBegin();
    }
    std::shared_ptr<FakeLayer> layer(QWindow *window) { return m_fakes.value(window); }

    QHash<QWindow *, std::shared_ptr<FakeLayer>> m_fakes;
    QSet<QWindow *> m_without;
    std::unique_ptr<ComposedLayers> m_layers;
};

void ComposedLayersTest::init()
{
    m_layers = std::make_unique<ComposedLayers>(
            [this](QWindow *window) -> ComposedLayers::SetOpaque {
                if (m_without.contains(window))
                    return {};
                auto fake = std::make_shared<FakeLayer>();
                m_fakes.insert(window, fake);
                return [fake](bool opaque) {
                    if (!QThread::isMainThread())
                        QThread::msleep(1); // long enough to be overtaken
                    fake->opaque = opaque;
                    ++fake->calls;
                };
            },
            hold, nullptr);
    state(Qt::ApplicationInactive); // whatever the platform said before
}

void ComposedLayersTest::cleanup()
{
    m_layers.reset();
    m_fakes.clear();
    m_without.clear();
}

void ComposedLayersTest::launch()
{
    QQuickWindow window;
    window.create();
    QVERIFY(layer(&window));
    QVERIFY(!layer(&window)->opaque); // before the first frame
    show(&window);
    state(Qt::ApplicationInactive);
    QTest::qWait(2 * hold); // however long it takes to become active
    frameAfterSetup(&window, layer(&window).get());
    QVERIFY(!layer(&window)->opaque);

    state(Qt::ApplicationActive);
    QTest::qWait(hold / 3);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
}

// loading the first page can take longer than the hold; iOS had no picture to show until then
void ComposedLayersTest::firstWindowLongAfterTheActivation()
{
    state(Qt::ApplicationActive);
    QTest::qWait(2 * hold);
    QQuickWindow window;
    show(&window);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
}

// the application was active before anyone listened, so no change of its state will come
void ComposedLayersTest::alreadyActive()
{
    QQuickWindow window;
    show(&window);
    window.requestActivate();
    QTRY_COMPARE(QGuiApplication::applicationState(), Qt::ApplicationActive);
    std::shared_ptr<FakeLayer> fake;
    ComposedLayers later([&fake](QWindow *) -> ComposedLayers::SetOpaque {
        fake = std::make_shared<FakeLayer>();
        return [fake](bool opaque) { fake->opaque = opaque; };
    }, hold, nullptr);
    QQuickWindow first;
    first.setFlag(Qt::WindowDoesNotAcceptFocus);
    show(&first);
    QVERIFY(fake);
    QVERIFY(!fake->opaque);
    QTRY_VERIFY(fake->opaque);
}

void ComposedLayersTest::returnFromTheBackground()
{
    QQuickWindow window;
    show(&window);
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&window)->opaque);

    state(Qt::ApplicationInactive);
    QVERIFY(!layer(&window)->opaque); // on the way out, so it is set before the way back
    state(Qt::ApplicationSuspended);
    state(Qt::ApplicationInactive);
    frameAfterSetup(&window, layer(&window).get()); // drawn before the app is active
    QVERIFY(!layer(&window)->opaque);
    state(Qt::ApplicationActive);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
}

void ComposedLayersTest::sizeChangeWithinTheTime()
{
    QQuickWindow window;
    show(&window);
    state(Qt::ApplicationActive);
    frameAfterSetup(&window, layer(&window).get());
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
}

void ComposedLayersTest::sizeChangeAfterwards()
{
    QQuickWindow window;
    show(&window);
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&window)->opaque);
    const int calls = layer(&window)->calls;
    frameAfterSetup(&window, layer(&window).get());
    QVERIFY(layer(&window)->opaque);
    QCOMPARE(layer(&window)->calls, calls);
}

void ComposedLayersTest::leftAgainAtOnce()
{
    QQuickWindow window;
    show(&window);
    state(Qt::ApplicationActive);
    state(Qt::ApplicationInactive);
    state(Qt::ApplicationSuspended);
    QTest::qWait(2 * hold);
    QVERIFY(!layer(&window)->opaque); // the time counts from the activation that follows
    state(Qt::ApplicationInactive);
    state(Qt::ApplicationActive);
    QTest::qWait(hold / 3);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
}

void ComposedLayersTest::keyboard()
{
    QQuickWindow window;
    show(&window);
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&window)->opaque);
    m_layers->compose(hold);
    QVERIFY(!layer(&window)->opaque);
    frameAfterSetup(&window, layer(&window).get()); // a new size, say
    QVERIFY(!layer(&window)->opaque);
    QTest::qWait(hold / 2);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
    // the next activation has its own time again
    state(Qt::ApplicationInactive);
    state(Qt::ApplicationActive);
    QTest::qWait(hold / 2);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
}

// it goes while it still comes: the time counts from the last one
void ComposedLayersTest::keyboardTwice()
{
    QQuickWindow window;
    show(&window);
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&window)->opaque);
    m_layers->compose(hold);
    QTest::qWait(hold * 2 / 3);
    m_layers->compose(hold);
    QTest::qWait(hold * 2 / 3);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
}

// the later of the two ends counts
void ComposedLayersTest::keyboardDuringTheActivation_data()
{
    QTest::addColumn<int>("time");
    QTest::addColumn<int>("stillComposed");
    QTest::newRow("shorter than the rest") << int(hold.count() / 10) << int(hold.count() / 2);
    QTest::newRow("longer") << int(3 * hold.count()) << int(2 * hold.count());
}

void ComposedLayersTest::keyboardDuringTheActivation()
{
    QFETCH(int, time);
    QFETCH(int, stillComposed);
    QQuickWindow window;
    show(&window);
    state(Qt::ApplicationActive);
    m_layers->compose(std::chrono::milliseconds(time));
    QTest::qWait(stillComposed);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY(layer(&window)->opaque);
    // and the next activation is as long as any
    state(Qt::ApplicationInactive);
    state(Qt::ApplicationActive);
    QTest::qWait(hold / 2);
    QVERIFY(!layer(&window)->opaque);
    QTRY_VERIFY_WITH_TIMEOUT(layer(&window)->opaque, 2 * hold.count());
}

// The keyboard goes as the app is left, and may come before it is active again or before its
// first window shows: none of that ends the time before the activation's.
void ComposedLayersTest::keyboardOutsideTheActivation()
{
    m_layers->compose(hold / 5);
    state(Qt::ApplicationActive);
    m_layers->compose(hold / 5);
    QTest::qWait(hold);
    QQuickWindow window;
    show(&window);
    QVERIFY(!layer(&window)->opaque);
    state(Qt::ApplicationInactive);
    m_layers->compose(hold / 5);
    QTest::qWait(hold);
    QVERIFY(!layer(&window)->opaque);
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&window)->opaque);
}

// Qt keeps the layer of such a window not opaque, and it has to stay so
void ComposedLayersTest::alphaChannel()
{
    QQuickWindow translucent;
    translucent.setColor(Qt::transparent);
    QQuickWindow window;
    show(&translucent);
    show(&window);
    layer(&translucent)->opaque = false;
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&window)->opaque);
    QVERIFY(!layer(&translucent)->opaque);
}

void ComposedLayersTest::severalWindows()
{
    QQuickWindow first;
    show(&first);
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&first)->opaque);
    QQuickWindow second; // opened in use: nothing to keep from the display
    show(&second);
    QVERIFY(layer(&second)->opaque);
    state(Qt::ApplicationInactive);
    QVERIFY(!layer(&first)->opaque);
    QVERIFY(!layer(&second)->opaque);
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&first)->opaque);
    QVERIFY(layer(&second)->opaque);
}

void ComposedLayersTest::windowWithoutSuchALayer()
{
    QQuickWindow other;
    m_without.insert(&other);
    QWindow plain; // not drawn by Qt Quick
    QQuickWindow window;
    show(&other);
    show(&plain);
    show(&window);
    emit other.beforeFrameBegin();
    QVERIFY(!layer(&plain));
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&window)->opaque);
}

void ComposedLayersTest::surfaceMadeAgain()
{
    QQuickWindow window;
    show(&window);
    const std::shared_ptr<FakeLayer> before = layer(&window);
    window.destroy();
    const int calls = before->calls;
    show(&window);
    QVERIFY(layer(&window) != before);
    QVERIFY(!layer(&window)->opaque);
    state(Qt::ApplicationActive);
    QTRY_VERIFY(layer(&window)->opaque);
    QCOMPARE(before->calls, calls);
}

void ComposedLayersTest::windowGone()
{
    auto window = std::make_unique<QQuickWindow>();
    show(window.get());
    const std::shared_ptr<FakeLayer> gone = layer(window.get());
    state(Qt::ApplicationActive);
    window.reset();
    const int calls = gone->calls;
    QQuickWindow other;
    show(&other);
    QTRY_VERIFY(layer(&other)->opaque);
    QCOMPARE(gone->calls, calls);
}

// Frames begin on another thread while the time runs out, and one that is in the middle of
// its call then must not have the last word.
void ComposedLayersTest::renderThread()
{
    QQuickWindow window;
    show(&window);
    const std::shared_ptr<FakeLayer> fake = layer(&window);
    std::atomic<bool> stop { false };
    const std::unique_ptr<QThread> render(QThread::create([&] {
        while (!stop) {
            emit window.beforeFrameBegin();
            QThread::usleep(200);
        }
    }));
    const auto end = qScopeGuard([&] {
        stop = true;
        render->wait();
    });
    render->start();
    for (int i = 0; i < 5; ++i) {
        state(Qt::ApplicationInactive);
        QVERIFY(!fake->opaque);
        state(Qt::ApplicationActive);
        QTRY_VERIFY(fake->opaque);
        QTest::qWait(10);
        QVERIFY(fake->opaque);
    }
}

} // namespace NativeExtras

QTEST_MAIN(NativeExtras::ComposedLayersTest)
#include "composedlayerstest.moc"
