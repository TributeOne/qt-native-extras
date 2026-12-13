// SPDX-License-Identifier: BSD-3-Clause
// The ways to take several pages, or one without motion, off a PageNavigator, and the order in
// which the pages go: the upper one first, because it may use what a lower one owns.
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
    readonly property int shown: name === "a" ? 0 : below.count
    property bool allowed: true
    property int refusals: 0
    PageNavigator.canPop: allowed
    PageNavigator.onPopRefused: refusals++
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

private:
    QQuickItem *push(const QString &name, bool immediate = true);
    QVariantMap properties(const QString &name);
    QPoint swipe();
    double x(const QQuickItem *page) const { return page->mapToScene({}).x(); }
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
