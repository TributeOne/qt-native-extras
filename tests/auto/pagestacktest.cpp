// SPDX-License-Identifier: BSD-3-Clause
// The ways to take several pages, or one without motion, off a PageNavigator or to exchange them
// all, and the order in which the pages go: the upper one first, because it may use what a
// lower one owns.
#include "pagenavigator.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <memory>
#include <utility>

namespace NativeExtras {

// Each page owns a model and shows the one of the page below it.
static const char *const kPage = R"(
import QtQuick
import NativeExtras.Navigation

Item {
    property string name
    property QtObject below
    readonly property QtObject model: QtObject { property int count: 3 }
    readonly property int shown: ["a", "new"].includes(name) ? 0 : below.count
    property bool allowed: true
    property int refusals: 0
    PageNavigator.canPop: allowed
    PageNavigator.onPopRefused: refusals++
    readonly property bool current: PageNavigator.isCurrent
    readonly property bool arrived: PageNavigator.arrived
    readonly property bool active: current && arrived
    property string log
    onCurrentChanged: log += current ? "C" : "c"
    onArrivedChanged: log += "A"
    property int activations: 0
    onActiveChanged: if (active) activations++
}
)";

class PageStackTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void popAtOnce();
    void popAtOnceDuringAnotherPop();
    void popAtOnceDuringASwipe();
    void popToPage_data();
    void popToPage();
    void popToPageNotThere();
    void popToRootOrder();
    void replaceAll_data();
    void replaceAll();
    void replaceAllFails();
    void replaceAllFromNothing();
    void pageIsCurrent();
    void pageIsCurrentWithoutMotion();
    void pageIsCurrentDuringASwipe_data();
    void pageIsCurrentDuringASwipe();
    void pageIsPoppedOnItsWay();
    void pageIsCoveredOnItsWay_data();
    void pageIsCoveredOnItsWay();
    void pageThatPushesWhenItIsCurrent();
    void pageThatPushesWhenItIsCovered();
    void barrierColor_data();
    void barrierColor();

private:
    QQuickItem *push(const QString &name, bool immediate = true);
    QVariantMap properties(const QString &name);
    QPoint swipe();
    static QString log(const QQuickItem *page) { return page->property("log").toString(); }
    static bool active(const QQuickItem *page) { return page->property("active").toBool(); }
    QQuickItem *frameOf(QQuickItem *page) const;
    // where the page is drawn; its items are at their final place when it comes back
    double x(QQuickItem *page) const { return frameOf(page)->property("pageX").toDouble(); }
    // the deleted pages since the last call, in order
    QStringList deleted();

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_navigator;
    QStringList m_deleted;
    QPointer<QQuickItem> m_a, m_b, m_c, m_d;
};

void PageStackTest::initTestCase()
{
    m_device = QTest::createTouchDevice();
}

void PageStackTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    m_page->setData(kPage, QUrl("pagestacktest.qml"));
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    m_a = push("a");
    m_b = push("b");
    m_c = push("c");
    m_d = push("d");
    QVERIFY2(m_a && m_b && m_c && m_d, qPrintable(m_page->errorString()));
    m_deleted.clear();
    // a page that reads the model of a page that is gone
    QTest::failOnWarning(QRegularExpression("."));
}

void PageStackTest::cleanup()
{
    if (m_navigator)
        m_navigator->popToRoot();
    deleted();
    m_navigator.reset();
    m_page.reset();
    m_view.reset();
}

QVariantMap PageStackTest::properties(const QString &name)
{
    const QQuickItem *top = m_navigator->currentItem();
    QObject *below = top ? top->property("model").value<QObject *>() : nullptr;
    return { { "name", name }, { "below", QVariant::fromValue(below) } };
}

QQuickItem *PageStackTest::push(const QString &name, bool immediate)
{
    QQuickItem *page = m_navigator->push(m_page.get(), properties(name), immediate);
    if (page)
        connect(page, &QObject::destroyed, this, [this, name] { m_deleted.append(name); });
    return page;
}

QStringList PageStackTest::deleted()
{
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    return std::exchange(m_deleted, {});
}

// from the edge strip to the right, the finger stays down
QPoint PageStackTest::swipe()
{
    QPoint at(8, 300);
    QTest::touchEvent(m_view.get(), m_device).press(0, at);
    for (int i = 0; i < 12; ++i) {
        QTest::qWait(8);
        at += QPoint(12, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    return at;
}

void PageStackTest::popAtOnce()
{
    QSignalSpy running(m_navigator.get(), &PageNavigator::runningChanged);
    QSignalSpy depth(m_navigator.get(), &PageNavigator::depthChanged);
    QSignalSpy current(m_navigator.get(), &PageNavigator::currentItemChanged);
    m_d->setProperty("allowed", false); // code is not asked
    QVERIFY(m_navigator->pop(true));
    QCOMPARE(m_navigator->depth(), 3);
    QCOMPARE(m_navigator->currentItem(), m_c);
    QVERIFY(!m_navigator->running());
    QCOMPARE(running.count(), 0);
    QCOMPARE(depth.count(), 1);
    QCOMPARE(current.count(), 1);
    QVERIFY(m_c->isVisible());
    QCOMPARE(x(m_c), 0.0);
    QCOMPARE(m_d->property("refusals").toInt(), 0);
    QCOMPARE(deleted(), QStringList { "d" });
    QVERIFY(m_navigator->pop(true));
    QVERIFY(m_navigator->pop(true));
    QVERIFY(!m_navigator->pop(true)); // the first page
    QCOMPARE(m_navigator->currentItem(), m_a);
}

// nothing above the page that is shown then goes on moving
void PageStackTest::popAtOnceDuringAnotherPop()
{
    QVERIFY(m_navigator->pop());
    QTRY_VERIFY(x(m_d) > 20);
    QVERIFY(m_navigator->pop(true));
    QCOMPARE(m_navigator->currentItem(), m_b);
    QVERIFY(!m_navigator->running());
    QCOMPARE(x(m_b), 0.0);
    QCOMPARE(deleted(), QStringList({ "d", "c" }));
}

void PageStackTest::popAtOnceDuringASwipe()
{
    const QPoint at = swipe();
    QVERIFY(m_navigator->userGestureInProgress());
    QVERIFY(m_navigator->pop(true));
    QVERIFY(!m_navigator->userGestureInProgress());
    QVERIFY(!m_navigator->running());
    QCOMPARE(x(m_c), 0.0);
    QTest::touchEvent(m_view.get(), m_device).move(0, at + QPoint(12, 0));
    QTest::touchEvent(m_view.get(), m_device).release(0, at + QPoint(12, 0));
    QCOMPARE(m_navigator->depth(), 3);
    QCOMPARE(x(m_c), 0.0);
    QCOMPARE(deleted(), QStringList { "d" });
    // and the next swipe works
    const QPoint end = swipe();
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::qWait(60);
    QTest::touchEvent(m_view.get(), m_device).release(0, end);
    QTRY_VERIFY(!m_navigator->running());
}

QQuickItem *PageStackTest::frameOf(QQuickItem *page) const
{
    QQuickItem *frame = page;
    while (frame && frame->parentItem() != m_navigator.get())
        frame = frame->parentItem();
    return frame;
}

void PageStackTest::popToPage_data()
{
    QTest::addColumn<bool>("immediate");
    QTest::newRow("animated") << false;
    QTest::newRow("at once") << true;
}

void PageStackTest::popToPage()
{
    QFETCH(bool, immediate);
    QSignalSpy running(m_navigator.get(), &PageNavigator::runningChanged);
    QSignalSpy depth(m_navigator.get(), &PageNavigator::depthChanged);
    QSignalSpy current(m_navigator.get(), &PageNavigator::currentItemChanged);
    m_c->setProperty("allowed", false);
    m_d->setProperty("allowed", false);
    QVERIFY(m_navigator->popTo(m_b, immediate));
    QCOMPARE(m_navigator->depth(), 2);
    QCOMPARE(m_navigator->currentItem(), m_b);
    QCOMPARE(depth.count(), 1);
    QCOMPARE(current.count(), 1);
    QCOMPARE(m_navigator->running(), !immediate);
    if (!immediate) {
        QTRY_VERIFY(x(m_d) > 20); // the page that was shown leaves over the one that is now
        QVERIFY(x(m_b) < 0);
    }
    QTRY_VERIFY(!m_navigator->running());
    QCOMPARE(running.count(), immediate ? 0 : 2);
    QCOMPARE(x(m_b), 0.0);
    QCOMPARE(deleted(), QStringList({ "d", "c" }));
    QVERIFY(m_navigator->popTo(m_b, immediate)); // already there
    QCOMPARE(m_navigator->depth(), 2);
    QCOMPARE(depth.count(), 1);
}

void PageStackTest::popToPageNotThere()
{
    QVERIFY(!m_navigator->popTo(nullptr));
    QVERIFY(!m_navigator->popTo(m_view->contentItem()));
    QVERIFY(m_navigator->pop()); // a page that is leaving is no longer one of them
    QVERIFY(!m_navigator->popTo(m_d));
    QCOMPARE(m_navigator->depth(), 3);
}

void PageStackTest::popToRootOrder()
{
    m_navigator->popToRoot();
    QCOMPARE(m_navigator->depth(), 1);
    QCOMPARE(deleted(), QStringList({ "d", "c", "b" }));
}

void PageStackTest::replaceAll_data()
{
    QTest::addColumn<QString>("during");
    QTest::addColumn<int>("running"); // how often it changes: to false at most
    QTest::newRow("at rest") << "" << 0;
    QTest::newRow("during a push") << "push" << 1;
    QTest::newRow("during a pop") << "pop" << 1;
    QTest::newRow("during a swipe") << "swipe" << 1;
    QTest::newRow("after a swipe, before rest") << "drop" << 1;
}

void PageStackTest::replaceAll()
{
    QFETCH(QString, during);
    QPoint at;
    if (during == "push") {
        QQuickItem *e = push("e", false);
        QTRY_VERIFY(x(e) < 380);
    } else if (during == "pop") {
        QVERIFY(m_navigator->pop());
        QTRY_VERIFY(x(m_d) > 20);
    } else if (!during.isEmpty()) {
        at = swipe();
        QVERIFY(m_navigator->userGestureInProgress());
        if (during == "drop") {
            QTest::qWait(60);
            QTest::touchEvent(m_view.get(), m_device).release(0, at);
            QVERIFY(m_navigator->userGestureInProgress());
        }
    }
    m_d->setProperty("allowed", false); // code is not asked
    QSignalSpy running(m_navigator.get(), &PageNavigator::runningChanged);
    QSignalSpy depth(m_navigator.get(), &PageNavigator::depthChanged);
    QSignalSpy current(m_navigator.get(), &PageNavigator::currentItemChanged);
    QSignalSpy gesture(m_navigator.get(), &PageNavigator::userGestureInProgressChanged);
    const bool swiped = m_navigator->userGestureInProgress();
    // what a handler sees is the new state
    const auto seen = [this] {
        QCOMPARE(m_navigator->depth(), 1);
        QCOMPARE(m_navigator->currentItem()->property("name").toString(), "new");
        QVERIFY(!m_navigator->running());
    };
    const auto handler = connect(m_navigator.get(), &PageNavigator::currentItemChanged, this, seen);

    QPointer<QQuickItem> page
            = m_navigator->replaceAll(m_page.get(), { { "name", "new" } });
    disconnect(handler);
    QVERIFY(page);
    QCOMPARE(m_navigator->currentItem(), page);
    QCOMPARE(m_navigator->depth(), 1);
    QCOMPARE(m_navigator->pages(), QList<QQuickItem *> { page });
    QVERIFY(!m_navigator->running());
    QVERIFY(!m_navigator->userGestureInProgress());
    QCOMPARE(x(page), 0.0);
    QVERIFY(page->isVisible());
    QCOMPARE(m_d->property("refusals").toInt(), 0);
    QCOMPARE(depth.count(), 1);
    QCOMPARE(current.count(), 1);
    QTEST(int(running.count()), "running");
    QCOMPARE(gesture.count(), swiped ? 1 : 0);

    QStringList old { "d", "c", "b", "a" };
    if (during == "push")
        old.prepend("e");
    QCOMPARE(deleted(), old);
    if (during == "swipe") { // the finger is still down: the new page stays where it is
        QTest::touchEvent(m_view.get(), m_device).move(0, at + QPoint(12, 0));
        QTest::touchEvent(m_view.get(), m_device).release(0, at + QPoint(12, 0));
    }
    QTest::qWait(50);
    QVERIFY(page);
    QCOMPARE(x(page), 0.0);
    QVERIFY(!m_navigator->running());
    QVERIFY(!m_navigator->pop()); // it is the first page

    // and the navigator goes on as usual
    QVERIFY(push("f"));
    const QPoint end = swipe();
    QVERIFY(m_navigator->userGestureInProgress());
    QTest::qWait(60);
    QTest::touchEvent(m_view.get(), m_device).release(0, end);
    QTRY_VERIFY(!m_navigator->running());
}

// the new page cannot be made: everything stays as it is
void PageStackTest::replaceAllFails()
{
    QSignalSpy depth(m_navigator.get(), &PageNavigator::depthChanged);
    QSignalSpy current(m_navigator.get(), &PageNavigator::currentItemChanged);
    QQmlComponent broken(m_view->engine());
    broken.setData("import QtQuick\nNoSuchType { }", QUrl("broken.qml"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Component is not ready"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("PageNavigator: page:.*NoSuchType"));
    QVERIFY(!m_navigator->replaceAll(&broken));
    QVERIFY(!m_navigator->replaceAll(nullptr));
    QCOMPARE(m_navigator->pages(), QList<QQuickItem *>({ m_a, m_b, m_c, m_d }));
    QCOMPARE(depth.count(), 0);
    QCOMPARE(current.count(), 0);
    QCOMPARE(deleted(), QStringList());
    QVERIFY(m_d->isVisible());
    QCOMPARE(x(m_d), 0.0);
}

void PageStackTest::replaceAllFromNothing()
{
    PageNavigator empty;
    QQmlEngine::setContextForObject(&empty, m_view->engine()->rootContext());
    QVERIFY(empty.replaceAll(m_page.get(), { { "name", "a" } }));
    QCOMPARE(empty.depth(), 1);
}

void PageStackTest::pageIsCurrent()
{
    QCOMPARE(log(m_d), "AC");
    QQuickItem *e = push("e", false);
    QVERIFY(m_navigator->running());
    QCOMPARE(log(e), "C"); // from the start
    QCOMPARE(log(m_d), "ACc");
    QVERIFY(!active(e));
    QTRY_VERIFY(active(e));
    QVERIFY(!m_navigator->running());
    QCOMPARE(log(e), "CA");
    const QPointer<QQuickItem> gone(e);
    QVERIFY(m_navigator->pop());
    QVERIFY(m_navigator->running());
    QCOMPARE(log(e), "CAc");
    QCOMPARE(log(m_d), "ACcC");
    QCOMPARE(m_d->property("activations").toInt(), 2);
    QTRY_VERIFY(!m_navigator->running());
    QCOMPARE(log(m_d), "ACcC");
    for (QQuickItem *covered : { m_a.data(), m_b.data(), m_c.data() })
        QCOMPARE(log(covered), "ACc");
}

void PageStackTest::pageIsCurrentWithoutMotion()
{
    QVERIFY(m_navigator->popTo(m_b, true));
    QCOMPARE(log(m_b), "ACcC");
    QQuickItem *fresh = m_navigator->replaceAll(m_page.get(), { { "name", "new" } });
    QVERIFY(fresh);
    QCOMPARE(log(fresh), "AC");
    QCOMPARE(fresh->property("activations").toInt(), 1);
}

void PageStackTest::pageIsCurrentDuringASwipe_data()
{
    QTest::addColumn<bool>("goes");
    QTest::newRow("let go") << true;
    QTest::newRow("given up") << false;
}

void PageStackTest::pageIsCurrentDuringASwipe()
{
    QFETCH(bool, goes);
    QPoint at = swipe();
    QVERIFY(m_navigator->userGestureInProgress());
    QCOMPARE(log(m_d), "AC");
    QCOMPARE(log(m_c), "ACc");
    while (goes ? at.x() < 350 : at.x() > 40) {
        QTest::qWait(8);
        at += QPoint(goes ? 12 : -12, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    QTest::qWait(60); // at rest: the position decides
    QTest::touchEvent(m_view.get(), m_device).release(0, at);
    QTRY_VERIFY(!m_navigator->running());
    QCOMPARE(log(m_c), goes ? "ACcC" : "ACc");
    if (!goes) {
        QCOMPARE(log(m_d), "AC");
        QCOMPARE(m_d->property("activations").toInt(), 1);
    }
}

void PageStackTest::pageIsPoppedOnItsWay()
{
    QQuickItem *e = push("e", false);
    QTRY_VERIFY(x(e) < 300);
    QVERIFY(m_navigator->pop());
    QCOMPARE(log(e), "Cc");
    QCOMPARE(log(m_d), "ACcC");
}

void PageStackTest::pageIsCoveredOnItsWay_data()
{
    QTest::addColumn<bool>("backAtOnce");
    QTest::newRow("back at rest") << false;
    QTest::newRow("back at once") << true;
}

void PageStackTest::pageIsCoveredOnItsWay()
{
    QFETCH(bool, backAtOnce);
    QQuickItem *e = push("e", false);
    QVERIFY(push("f", false));
    QCOMPARE(log(e), "Cc");
    if (!backAtOnce)
        QTRY_VERIFY(!m_navigator->running());
    QVERIFY(m_navigator->pop());
    QTRY_VERIFY(!m_navigator->running());
    QVERIFY(active(e));
    QCOMPARE(e->property("activations").toInt(), 1);
}

void PageStackTest::pageThatPushesWhenItIsCurrent()
{
    const auto pushOnce = [this, done = false]() mutable {
        if (!std::exchange(done, true))
            push("f");
    };
    QObject *attached = qmlAttachedPropertiesObject<PageNavigator>(m_c);
    connect(static_cast<PageNavigatorAttached *>(attached),
            &PageNavigatorAttached::isCurrentChanged, this, pushOnce);
    QVERIFY(m_navigator->pop(true));
    QCOMPARE(m_navigator->depth(), 4);
    QCOMPARE(log(m_c), "ACcCc");
    QVERIFY(active(m_navigator->currentItem()));
}

// the push that covered it is told further after that, and is not the last one any more
void PageStackTest::pageThatPushesWhenItIsCovered()
{
    QPointer<QQuickItem> top = m_navigator->currentItem();
    const auto pushOnce = [this, done = false]() mutable {
        if (!std::exchange(done, true))
            push("g");
    };
    QObject *attached = qmlAttachedPropertiesObject<PageNavigator>(top);
    connect(static_cast<PageNavigatorAttached *>(attached),
            &PageNavigatorAttached::isCurrentChanged, this, pushOnce);
    const int depth = m_navigator->depth();
    QQuickItem *covering = push("f");
    QCOMPARE(m_navigator->depth(), depth + 2);
    QVERIFY(covering && covering != m_navigator->currentItem());
    QVERIFY(active(m_navigator->currentItem()));
    QVERIFY(!active(covering));
    QVERIFY(!active(top));
}

void PageStackTest::barrierColor_data()
{
    QTest::addColumn<QColor>("color"); // invalid: as it is
    QTest::addColumn<QString>("move");
    for (const char *move : { "push", "pop", "swipe" }) {
        QTest::addRow("default, %s", move) << QColor() << QString(move);
        QTest::addRow("none, %s", move) << QColor(Qt::transparent) << QString(move);
        QTest::addRow("other, %s", move) << QColor(255, 0, 0, 128) << QString(move);
    }
}

// what dims the page below a page that comes or goes
void PageStackTest::barrierColor()
{
    QFETCH(QColor, color);
    QFETCH(QString, move);
    QCOMPARE(m_navigator->barrierColor(), QColor(0, 0, 0, 0x18));
    QSignalSpy changed(m_navigator.get(), &PageNavigator::barrierColorChanged);
    if (color.isValid()) {
        m_navigator->setBarrierColor(color);
        m_navigator->setBarrierColor(color);
        QCOMPARE(changed.size(), 1);
    } else {
        color = QColor(0, 0, 0, 0x18);
    }

    QPointer<QQuickItem> page = m_d;
    QPoint at;
    if (move == "push")
        page = push("e", false);
    else if (move == "pop")
        m_navigator->pop();
    else
        at = swipe();
    QQuickItem *frame = frameOf(page);
    QVERIFY(frame);
    QPointer<QQuickItem> barrier = frame->findChild<QQuickItem *>("barrier");
    QVERIFY(barrier);
    QVERIFY(m_navigator->running());
    if (move == "push") // the new page keeps the touches from the one below, dimmed or not
        QVERIFY(frame->property("barrierAbsorbs").toBool());
    if (move == "swipe")
        QTest::touchEvent(m_view.get(), m_device).release(0, at);

    double strongest = 0;
    bool shown = false;
    while (barrier && m_navigator->running()) {
        const QColor now = barrier->property("color").value<QColor>();
        if (barrier->isVisible()) {
            shown = true;
            strongest = std::max(strongest, double(now.alphaF()));
            QCOMPARE(now.rgb() & 0xffffff, color.rgb() & 0xffffff);
        }
        QTest::qWait(5);
    }
    QCOMPARE(shown, color.alpha() > 0);
    QVERIFY2(strongest <= color.alphaF() + 1e-4, qPrintable(QString::number(strongest)));
    QVERIFY2(strongest >= color.alphaF() * 0.8, qPrintable(QString::number(strongest)));
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::PageStackTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "pagestacktest.moc"
