// SPDX-License-Identifier: BSD-3-Clause
// A PageNavigator in a page of another one: the inner one's back swipe comes first, the outer
// one's where the inner one shows its first page.
#include "pagenavigator.h"
#include "systemback_p.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QTest>

#include <memory>

namespace NativeExtras {

static const char *const kOuter = R"(
import QtQuick
import NativeExtras.Navigation
import NativeExtras.Physics

Item {
    id: page
    property bool listed: false
    property bool shown: true
    property bool outerListed: false
    property real innerX: 0
    property real innerWidth: width
    property bool innerEnabled: true
    property PlatformScroller scroller: outerListed ? outerScroller : null
    ListView {
        id: outerList
        anchors.fill: parent
        model: 50
        delegate: Item { width: 400; height: 60 }
    }
    PlatformScroller { id: outerScroller; target: page.outerListed ? outerList : null }
    readonly property PageNavigator inner: navigator
    readonly property Component leaf: leafPage
    Item {
        id: holder
        x: page.innerX
        width: page.width
        height: page.height
        enabled: page.innerEnabled
        PageNavigator {
            id: navigator
            width: page.innerWidth
            height: parent.height
            visible: page.shown
            pageTransition: PageNavigator.SlideTransition
            initialPage: leafPage
            initialProperties: ({ listed: page.listed })
        }
    }
    Component {
        id: leafPage
        Item {
            id: leaf
            property bool listed: false
            property bool allowed: true
            property int refusals: 0
            property PlatformScroller scroller: listed ? listScroller : null
            PageNavigator.canPop: allowed
            PageNavigator.onPopRefused: refusals++
            ListView {
                id: list
                anchors.fill: parent
                model: 50
                delegate: Item { width: 400; height: 60 }
            }
            PlatformScroller { id: listScroller; target: leaf.listed ? list : null }
        }
    }
}
)";

class NestedTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { m_device = QTest::createTouchDevice(); }
    void init();
    void cleanup();
    void innerFirst_data() { rows(); }
    void innerFirst();
    void outerFromTheFirstInnerPage_data() { rows(); }
    void outerFromTheFirstInnerPage();
    void refusedInsideHoldsTheOuter_data() { rows(); }
    void refusedInsideHoldsTheOuter();
    void onlyAShownInnerNavigatorCounts();
    void aCoveredInnerNavigatorDoesNotCount();
    void innerPageStillComingIn_data() { rows(); }
    void innerPageStillComingIn();
    void innerPageStillLeaving_data() { rows(); }
    void innerPageStillLeaving();
    void secondFinger_data() { rows(); }
    void secondFinger();
    void refusedInsideDuringTheOuterSwipe();
    void outerPageWithAScroller();
    void innerNavigatorGoesAway();
    void innerNavigatorChanges_data();
    void innerNavigatorChanges();
    void besideTheOuterStrip();
    void otherWaysBack();
    void refusedInsideDuringTheOuterPreview();

private:
    void rows();
    void make(bool listed, const QVariantMap &properties = {});
    void pushInner(bool listed, bool allowed);
    QPoint swipe();
    void release(QPoint at);

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_outer;
    PageNavigator *m_inner = nullptr;
    QQuickItem *m_top = nullptr;  // the outer navigator's
    QQuickItem *m_leaf = nullptr; // the inner navigator's
};

void NestedTest::rows()
{
    QTest::addColumn<bool>("listed");
    QTest::newRow("strip of the navigator") << false;
    QTest::newRow("strip of a scroller") << true;
}

void NestedTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    m_page->setData(kOuter, QUrl("nestedtest.qml"));
    m_outer = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_outer.get(), m_view->engine()->rootContext());
    static_cast<QQmlParserStatus *>(m_outer.get())->componentComplete();
    m_outer->setPageTransition(PageNavigator::SlideTransition);
    m_outer->setSize(QSizeF(400, 600));
    m_outer->setParentItem(m_view->contentItem());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void NestedTest::cleanup()
{
    m_outer.reset();
    m_page.reset();
    m_view.reset();
}

void NestedTest::make(bool listed, const QVariantMap &properties)
{
    QVERIFY2(m_outer->push(m_page.get(), {}, true), qPrintable(m_page->errorString()));
    QVariantMap all = properties;
    all.insert("listed", listed);
    m_top = m_outer->push(m_page.get(), all, true);
    m_inner = m_top->property("inner").value<PageNavigator *>();
    QVERIFY(m_inner);
    QCOMPARE(m_inner->depth(), 1);
    m_leaf = m_inner->currentItem();
}

void NestedTest::pushInner(bool listed, bool allowed)
{
    m_leaf = m_inner->push(m_top->property("leaf").value<QQmlComponent *>(),
                           { { "listed", listed }, { "allowed", allowed } }, true);
    QVERIFY(m_leaf);
}

// from the edge strip past the middle, the finger stays down
QPoint NestedTest::swipe()
{
    QPoint at(8, 300);
    QTest::touchEvent(m_view.get(), m_device).press(0, at);
    while (at.x() < 300) {
        QTest::qWait(8);
        at += QPoint(12, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    return at;
}

void NestedTest::release(QPoint at)
{
    QTest::qWait(60); // at rest: the position decides
    QTest::touchEvent(m_view.get(), m_device).release(0, at);
}

void NestedTest::innerFirst()
{
    QFETCH(bool, listed);
    make(listed);
    pushInner(listed, true);
    const QPoint at = swipe();
    QVERIFY(m_inner->userGestureInProgress());
    QVERIFY(!m_outer->userGestureInProgress());
    release(at);
    QCOMPARE(m_inner->depth(), 1);
    QCOMPARE(m_outer->depth(), 2);
}

void NestedTest::outerFromTheFirstInnerPage()
{
    QFETCH(bool, listed);
    make(listed);
    const QPoint at = swipe();
    QVERIFY(m_outer->userGestureInProgress());
    QVERIFY(!m_inner->userGestureInProgress());
    release(at);
    QCOMPARE(m_outer->depth(), 1);
}

void NestedTest::refusedInsideHoldsTheOuter()
{
    QFETCH(bool, listed);
    make(listed);
    pushInner(listed, false);
    QPoint at = swipe();
    QVERIFY(!m_inner->userGestureInProgress());
    QVERIFY(!m_outer->userGestureInProgress());
    release(at);
    QTRY_COMPARE(m_leaf->property("refusals").toInt(), 1);
    QCOMPARE(m_inner->depth(), 2);
    QCOMPARE(m_outer->depth(), 2);
    m_inner->popToRoot(); // also on the inner navigator's first page
    m_leaf = m_inner->currentItem();
    m_leaf->setProperty("allowed", false);
    at = swipe();
    QVERIFY(!m_outer->userGestureInProgress());
    release(at);
    QTRY_COMPARE(m_leaf->property("refusals").toInt(), 1);
    QCOMPARE(m_outer->depth(), 2);
    m_leaf->setProperty("allowed", true);
    release(swipe());
    QCOMPARE(m_outer->depth(), 1);
}

void NestedTest::onlyAShownInnerNavigatorCounts()
{
    make(false);
    pushInner(false, false);
    m_top->setProperty("shown", false);
    release(swipe());
    QCOMPARE(m_outer->depth(), 1);
}

// it lies in the outer navigator's second page, the third one is swiped
void NestedTest::aCoveredInnerNavigatorDoesNotCount()
{
    make(false);
    pushInner(false, false);
    QVERIFY(m_outer->push(m_page.get(), {}, true));
    QCOMPARE(m_outer->depth(), 3);
    release(swipe());
    QCOMPARE(m_outer->depth(), 2);
    QCOMPARE(m_inner->depth(), 2);
}

void NestedTest::innerPageStillComingIn()
{
    QFETCH(bool, listed);
    make(listed);
    m_leaf = m_inner->push(m_top->property("leaf").value<QQmlComponent *>(),
                           { { "listed", listed } });
    QTRY_VERIFY(m_leaf->mapToScene({}).x() < 200);
    QVERIFY(m_inner->running());
    const QPoint at = swipe();
    QVERIFY(m_inner->userGestureInProgress());
    QVERIFY(!m_outer->userGestureInProgress());
    release(at);
    QCOMPARE(m_inner->depth(), 1);
    QCOMPARE(m_outer->depth(), 2);
}

// it is no longer one to go back from: the next swipe is the outer one's
void NestedTest::innerPageStillLeaving()
{
    QFETCH(bool, listed);
    make(listed);
    pushInner(listed, true);
    QVERIFY(m_inner->pop());
    QTRY_VERIFY(m_leaf->mapToScene({}).x() > 100);
    const QPoint at = swipe();
    QVERIFY(m_outer->userGestureInProgress());
    release(at);
    QCOMPARE(m_outer->depth(), 1);
}

void NestedTest::secondFinger()
{
    QFETCH(bool, listed);
    make(listed);
    pushInner(listed, true);
    const QPoint first = swipe();
    QVERIFY(m_inner->userGestureInProgress());
    QPoint second(8, 500);
    QTest::touchEvent(m_view.get(), m_device).stationary(0).press(1, second);
    for (int i = 0; i < 8; ++i) {
        QTest::qWait(8);
        second += QPoint(12, 0);
        QTest::touchEvent(m_view.get(), m_device).stationary(0).move(1, second);
    }
    QVERIFY(m_inner->userGestureInProgress());
    QVERIFY(!m_outer->userGestureInProgress());
    QTest::touchEvent(m_view.get(), m_device).stationary(0).release(1, second);
    release(first);
    QTRY_VERIFY(!m_inner->running());
    QCOMPARE(m_inner->depth(), 1);
    QCOMPARE(m_outer->depth(), 2);
}

// as for a page of its own: the page returns
void NestedTest::refusedInsideDuringTheOuterSwipe()
{
    make(false);
    const QPoint at = swipe();
    QVERIFY(m_outer->userGestureInProgress());
    m_leaf->setProperty("allowed", false);
    release(at);
    QTRY_VERIFY(!m_outer->running());
    QCOMPARE(m_outer->depth(), 2);
    QCOMPARE(m_leaf->property("refusals").toInt(), 1);
}

// its strip has to hear of what happens in the inner navigator
void NestedTest::outerPageWithAScroller()
{
    make(false, { { "outerListed", true } });
    pushInner(false, true);
    QPoint at = swipe();
    QVERIFY(m_inner->userGestureInProgress());
    QVERIFY(!m_outer->userGestureInProgress());
    release(at);
    QTRY_VERIFY(!m_inner->running());
    QCOMPARE(m_inner->depth(), 1);
    m_leaf = m_inner->currentItem();
    m_leaf->setProperty("allowed", false);
    at = swipe();
    QVERIFY(!m_outer->userGestureInProgress());
    release(at);
    m_top->setProperty("shown", false);
    release(swipe());
    QCOMPARE(m_outer->depth(), 1);
}

void NestedTest::innerNavigatorGoesAway()
{
    make(false, { { "outerListed", true } });
    pushInner(false, false);
    release(swipe());
    QCOMPARE(m_outer->depth(), 2);
    delete m_inner; // as a Loader does
    release(swipe());
    QCOMPARE(m_outer->depth(), 1);
}

void NestedTest::innerNavigatorChanges_data()
{
    QTest::addColumn<bool>("outerListed");
    QTest::addColumn<QByteArray>("property");
    QTest::addColumn<QVariant>("without"); // the inner navigator is not in the way
    QTest::addColumn<QVariant>("with");
    for (const bool listed : { false, true }) {
        const char *strip = listed ? "scroller" : "navigator";
        QTest::addRow("%s, size", strip) << listed << QByteArray("innerWidth") << QVariant(0)
                                         << QVariant(400);
        QTest::addRow("%s, place of its parent", strip)
                << listed << QByteArray("innerX") << QVariant(150) << QVariant(0);
        QTest::addRow("%s, parent enabled", strip)
                << listed << QByteArray("innerEnabled") << QVariant(false) << QVariant(true);
    }
}

// between two touches, with nothing else that happens
void NestedTest::innerNavigatorChanges()
{
    QFETCH(bool, outerListed);
    QFETCH(QByteArray, property);
    QFETCH(QVariant, without);
    QFETCH(QVariant, with);
    make(false, { { "outerListed", outerListed }, { QString(property), without } });
    pushInner(false, true);
    m_top->setProperty(property, with);
    QPoint at = swipe();
    QVERIFY(!m_outer->userGestureInProgress());
    release(at);
    QTRY_VERIFY(!m_inner->running());
    QCOMPARE(m_outer->depth(), 2);
    if (m_inner->depth() == 1)
        pushInner(false, true);
    m_top->setProperty(property, without);
    release(swipe());
    QCOMPARE(m_inner->depth(), 2);
    QCOMPARE(m_outer->depth(), 1);
}

// an inner navigator whose own strip lies elsewhere leaves this one to the outer; a "no" counts
void NestedTest::besideTheOuterStrip()
{
    make(false, { { "innerX", 150 } });
    pushInner(false, false);
    QPoint at = swipe();
    QVERIFY(!m_outer->userGestureInProgress());
    release(at);
    m_leaf->setProperty("allowed", true);
    release(swipe());
    QCOMPARE(m_outer->depth(), 1);
}

void NestedTest::otherWaysBack()
{
    make(false);
    pushInner(false, true);
    SystemBack *back = SystemBack::instance();
    QCOMPARE(back->target(), m_inner);
    back->invoked();
    QCOMPARE(m_inner->depth(), 1);
    QCOMPARE(back->target(), m_outer.get());
    m_leaf = m_inner->currentItem();
    m_leaf->setProperty("allowed", false);
    QCOMPARE(back->target(), m_inner);
    back->invoked();
    QCOMPARE(m_leaf->property("refusals").toInt(), 1);
    QVERIFY(!m_outer->goBack()); // the native bar's button
    QCOMPARE(m_leaf->property("refusals").toInt(), 2);
    QCOMPARE(m_outer->depth(), 2);
    m_leaf->setProperty("allowed", true);
    back->invoked();
    QCOMPARE(m_outer->depth(), 1);
}

void NestedTest::refusedInsideDuringTheOuterPreview()
{
    make(false);
    SystemBack *back = SystemBack::instance();
    QCOMPARE(back->target(), m_outer.get());
    back->started();
    back->progressed(0.5);
    QVERIFY(m_outer->userGestureInProgress());
    m_leaf->setProperty("allowed", false);
    back->invoked();
    QTRY_VERIFY(!m_outer->running());
    QCOMPARE(m_outer->depth(), 2);
    QCOMPARE(m_leaf->property("refusals").toInt(), 1);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::NestedTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "nestedtest.moc"
