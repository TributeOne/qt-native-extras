// SPDX-License-Identifier: BSD-3-Clause
// Tests of the interactive render thread (renderthread.h, decision 0046): the rule of the
// hook on threads of the test's own (once per thread, again on a new thread, never on the
// main thread), which windows are hooked, and on iOS and macOS that Qt's High gives a thread
// the user-interactive class. A real window renders too; on the offscreen platform Qt Quick
// may render it on the main thread, and then that part is skipped. That the class helps the
// frames shows only on a device. Runs offscreen.
#include "renderthread.h"
#include "renderthread_p.h"

#include <QGuiApplication>
#include <QMutex>
#include <QQuickWindow>
#include <QTest>
#include <QThread>

#include <atomic>
#include <memory>

namespace NativeExtras {

namespace {

// runs `work` on a new thread and waits for it
template <typename Work>
void onNewThread(Work work)
{
    std::unique_ptr<QThread> thread(QThread::create(work));
    thread->start();
    QVERIFY(thread->wait(5000));
}

constexpr int kDefaultClass = 0x15; // QOS_CLASS_DEFAULT
constexpr int kUserInteractiveClass = 0x21; // QOS_CLASS_USER_INTERACTIVE

} // namespace

class RenderThreadTest : public QObject
{
    Q_OBJECT

private slots:
    void onceOnEachThread();
    void notOnTheMainThread();
    void everyWindow();
    void highIsUserInteractive();
    void realWindow_data();
    void realWindow();
};

void RenderThreadTest::onceOnEachThread()
{
    std::atomic<int> raised { 0 };
    const RenderThreadRaiser::Raise raise = [&raised] { ++raised; };
    // a render thread renders many frames
    onNewThread([&] {
        for (int frame = 0; frame < 3; ++frame)
            RenderThreadRaiser::rendering(raise);
    });
    QCOMPARE(raised.load(), 1);
    // Qt made a new one for the window: hidden and shown, its scene graph made again
    onNewThread([&] {
        RenderThreadRaiser::rendering(raise);
        RenderThreadRaiser::rendering(raise);
    });
    QCOMPARE(raised.load(), 2);
}

void RenderThreadTest::notOnTheMainThread()
{
    int raised = 0;
    const RenderThreadRaiser::Raise raise = [&raised] { ++raised; };
    // the basic render loop
    RenderThreadRaiser::rendering(raise);
    RenderThreadRaiser::rendering(raise);
    QCOMPARE(raised, 0);
}

void RenderThreadTest::everyWindow()
{
    std::atomic<int> raised { 0 };
    QQuickWindow before; // exists before the raiser
    before.create();
    QQuickWindow noSurface; // never gets a platform window
    auto raiser = std::make_unique<RenderThreadRaiser>([&raised] { ++raised; }, nullptr);
    QQuickWindow after; // made after the raiser
    after.create();

    // each frame on a thread of its own, as each window's render thread
    const auto frameOf = [](QQuickWindow *window) {
        onNewThread([window] { emit window->beforeRendering(); });
    };
    frameOf(&before);
    QCOMPARE(raised.load(), 1);
    frameOf(&after);
    QCOMPARE(raised.load(), 2);
    frameOf(&noSurface);
    QCOMPARE(raised.load(), 2);

    // its surface made again, with a new render thread
    after.destroy();
    after.create();
    frameOf(&after);
    QCOMPARE(raised.load(), 3);
    // the raiser gone (disabled): no window is raised any more, old or new
    raiser.reset();
    QQuickWindow late;
    late.create();
    frameOf(&late);
    frameOf(&before);
    QCOMPARE(raised.load(), 3);
}

void RenderThreadTest::highIsUserInteractive()
{
    const RenderThreadRaiser::Raise raise = platformRaise();
    if (!raise)
        QSKIP("no scheduling classes to raise on this platform");
    int classBefore = -1;
    int classAfter = -1;
    QThread::QualityOfService level = QThread::QualityOfService::Auto;
    onNewThread([&] {
        classBefore = currentThreadClass();
        raise();
        classAfter = currentThreadClass();
        level = QThread::currentThread()->serviceLevel();
    });
    qInfo("class of a new thread %d, after the raise %d, of the main thread %d", classBefore,
          classAfter, currentThreadClass());
    QCOMPARE(classBefore, kDefaultClass); // what Qt starts its render thread with
    QCOMPARE(classAfter, kUserInteractiveClass);
    QCOMPARE(level, QThread::QualityOfService::High);
}

namespace {

// what a window's render thread was, and its class, at a frame
struct Frame
{
    QThread *thread = nullptr;
    int threadClass = -1;
};

// shows the window and waits for a frame rendered after `since`
Frame frameAfter(QQuickWindow *window, int since, std::atomic<int> *frames, Frame *last,
                 QMutex *lock)
{
    window->show();
    if (!QTest::qWaitForWindowExposed(window))
        return {};
    window->update();
    if (!QTest::qWaitFor([&] { return frames->load() > since; }))
        return {};
    const QMutexLocker locker(lock);
    return *last;
}

} // namespace

void RenderThreadTest::realWindow_data()
{
    QTest::addColumn<bool>("enabled");
    QTest::newRow("off") << false;
    QTest::newRow("on") << true; // stays on: a choice made once
}

void RenderThreadTest::realWindow()
{
    QFETCH(bool, enabled);
    // unless main() turned it on before the application object (RENDERTHREAD_ENABLE_FIRST)
    if (enabled && !isInteractiveRenderThreadEnabled())
        setInteractiveRenderThreadEnabled(true);
    QCOMPARE(isInteractiveRenderThreadEnabled(), enabled && bool(platformRaise()));

    QQuickWindow window; // made after the switch
    window.setColor(Qt::white);
    window.resize(100, 100);
    std::atomic<int> frames { 0 };
    QMutex lock;
    Frame last;
    // after the toolkit's hook, which comes at beforeRendering
    connect(&window, &QQuickWindow::afterRendering, &window, [&] {
        {
            const QMutexLocker locker(&lock);
            last = { QThread::currentThread(), currentThreadClass() };
        }
        ++frames;
    }, Qt::DirectConnection);

    const Frame first = frameAfter(&window, 0, &frames, &last, &lock);
    QVERIFY(first.thread);
    qInfo("rendered on %s, class %d",
          first.thread == QThread::currentThread() ? "the main thread" : "a render thread",
          first.threadClass);
    if (first.thread == QThread::currentThread()) {
        // the basic render loop: the main thread is left as it is
        QCOMPARE(first.threadClass, currentThreadClass());
        QSKIP("Qt Quick renders on the main thread here (basic render loop)");
    }
    // as Qt starts it, or raised; -1 where there are no classes
    int expected = platformRaise() ? kDefaultClass : -1;
    if (isInteractiveRenderThreadEnabled())
        expected = kUserInteractiveClass;
    QCOMPARE(first.threadClass, expected);

    // hidden and shown: Qt may make a new render thread, which is raised as well
    window.hide();
    QCoreApplication::processEvents();
    const Frame again = frameAfter(&window, frames.load(), &frames, &last, &lock);
    QVERIFY(again.thread);
    qInfo("after hide and show: %s render thread, class %d",
          again.thread == first.thread ? "the same" : "a new", again.threadClass);
    QCOMPARE(again.threadClass, expected);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // the switch as an app turns it on, before the application object
    if (qEnvironmentVariableIntValue("RENDERTHREAD_ENABLE_FIRST") == 1)
        NativeExtras::setInteractiveRenderThreadEnabled(true);
    QGuiApplication app(argc, argv);
    NativeExtras::RenderThreadTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "renderthreadtest.moc"
