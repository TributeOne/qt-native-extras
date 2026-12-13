// SPDX-License-Identifier: BSD-3-Clause
// PageNavigator.canPop: a page that says no to going back, for every way a user has
// (PopScope.canPop, widgets/pop_scope.dart).
#include "pagenavigator.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <memory>

namespace NativeExtras {

static const char *const kPage = R"(
import QtQuick
import NativeExtras.Navigation
import NativeExtras.Physics

Item {
    id: page
    property bool allowed: true
    property bool declares: false
    property int refusals: 0
    property int clicks: 0
    property alias handle: handle
    property PlatformScroller scroller: declares ? listScroller : null
    PageNavigator.canPop: allowed
    PageNavigator.onPopRefused: refusals++
    ListView {
        id: list
        anchors.fill: parent
        model: 100
        delegate: Item {
            width: 400; height: 60
            MouseArea { anchors.fill: parent; onClicked: page.clicks++ }
        }
    }
    PlatformScroller { id: listScroller; target: list; pressThrough: true }
    // beside the scroller, follows a finger wherever it goes
    MouseArea {
        id: handle
        property int moves: 0
        property int cancels: 0
        property int releases: 0
        y: 500; width: 40; height: 60
        onPositionChanged: moves++
        onCanceled: cancels++
        onReleased: releases++
    }
}
)";

class PopVetoTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void swipeDoesNotStart_data();
    void swipeDoesNotStart();
    void swipeIsRefusedOnce_data();
    void swipeIsRefusedOnce();
    void touchInTheStripIsNotRefused_data();
    void touchInTheStripIsNotRefused();
    void mouseSwipeIsRefused();
    void refusedTouchIsTaken_data();
    void refusedTouchIsTaken();
    void refusedDuringTheSwipe_data();
    void refusedDuringTheSwipe();
    void systemBack_data();
    void systemBack();
    void refusedDuringThePreview_data();
    void refusedDuringThePreview();
    void firstPage();
    void backButton();
    void codeDecidesForItself();
    void onlyTheTopPageCounts();

private:
    void make(bool declares);
    QPoint swipe(int to, bool release = true);
    void release(QPoint at);
    void settle() { QTRY_VERIFY(!m_navigator->m_transition.running); }
    int refusals() const { return m_second->property("refusals").toInt(); }
    double x() const { return m_second->mapToScene({}).x(); }

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_navigator;
    QPointer<QQuickItem> m_first, m_second;
};

void PopVetoTest::initTestCase()
{
    m_device = QTest::createTouchDevice();
}

void PopVetoTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    m_page->setData(kPage, QUrl("popvetotest.qml"));
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->componentComplete();
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    make(false);
}

void PopVetoTest::cleanup()
{
    m_navigator.reset();
    m_page.reset();
    m_view.reset();
}

// two pages; `declares`: their scroller has the edge strip, else the navigator
void PopVetoTest::make(bool declares)
{
    m_navigator->popToRoot();
    if (!m_first)
        m_first = m_navigator->push(m_page.get(), {}, true);
    m_second = m_navigator->push(m_page.get(), { { "declares", declares } }, true);
    QVERIFY2(m_first && m_second, qPrintable(m_page->errorString()));
}

void PopVetoTest::release(QPoint at)
{
    QTest::qWait(60); // at rest: the position decides
    QTest::touchEvent(m_view.get(), m_device).release(0, at);
}

// from the edge strip to the right, in steps of 12
QPoint PopVetoTest::swipe(int to, bool lift)
{
    QPoint at(8, 300);
    QTest::touchEvent(m_view.get(), m_device).press(0, at);
    while (at.x() < to) {
        QTest::qWait(8);
        at += QPoint(12, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    if (lift)
        release(at);
    return at;
}

void PopVetoTest::swipeDoesNotStart_data()
{
    QTest::addColumn<bool>("declares");
    QTest::newRow("strip of the navigator") << false;
    QTest::newRow("strip of the scroller") << true;
}

void PopVetoTest::swipeDoesNotStart()
{
    QFETCH(bool, declares);
    make(declares);
    m_second->setProperty("allowed", false);
    const QPoint at = swipe(300, false);
    QVERIFY(!m_navigator->userGestureInProgress());
    QCOMPARE(x(), 0.0);
    release(at);
    QCOMPARE(m_navigator->depth(), 2);
    QCOMPARE(refusals(), 1);
    m_second->setProperty("allowed", true); // at any time
    swipe(300);
    QCOMPARE(m_navigator->depth(), 1);
}

void PopVetoTest::swipeIsRefusedOnce_data()
{
    swipeDoesNotStart_data();
}

// as the finger has passed the slop, and whatever it does then; a second one counts anew
void PopVetoTest::swipeIsRefusedOnce()
{
    QFETCH(bool, declares);
    make(declares);
    m_second->setProperty("allowed", false);
    for (int gesture = 1; gesture <= 2; ++gesture) {
        QPoint at(8, 300);
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
        at.setX(24);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
        QTest::qWait(20);
        QCOMPARE(refusals(), gesture - 1);
        for (int x : { 30, 120, 300, 20, 300 }) {
            at.setX(x);
            QTest::touchEvent(m_view.get(), m_device).move(0, at);
            QTest::qWait(20);
            QCOMPARE(refusals(), gesture);
            QCOMPARE(m_second->mapToScene({}).x(), 0.0);
        }
        release(at);
        QTest::qWait(20);
        QCOMPARE(refusals(), gesture);
        QCOMPARE(m_second->property("clicks").toInt(), 0); // what lay under it was canceled
    }
    QCOMPARE(m_navigator->depth(), 2);
    QVERIFY(!m_navigator->running());
    // what lies elsewhere works as before
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(200, 300));
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(200, 300));
    QTRY_COMPARE(m_second->property("clicks").toInt(), 1);
}

void PopVetoTest::touchInTheStripIsNotRefused_data()
{
    swipeDoesNotStart_data();
}

void PopVetoTest::touchInTheStripIsNotRefused()
{
    QFETCH(bool, declares);
    make(declares);
    m_second->setProperty("allowed", false);
    QTest::touchEvent(m_view.get(), m_device).press(0, QPoint(8, 300));
    QTest::touchEvent(m_view.get(), m_device).release(0, QPoint(8, 300));
    QTRY_COMPARE(m_second->property("clicks").toInt(), 1);
    QPoint at(8, 300);
    QTest::touchEvent(m_view.get(), m_device).press(0, at);
    for (int i = 0; i < 10; ++i) {
        QTest::qWait(8);
        at += QPoint(1, -12);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    QTest::touchEvent(m_view.get(), m_device).release(0, at);
    QTest::qWait(20);
    QCOMPARE(refusals(), 0);
}

void PopVetoTest::mouseSwipeIsRefused()
{
    make(false);
    m_second->setProperty("allowed", false);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, QPoint(8, 300));
    for (int x = 20; x <= 300; x += 20)
        QTest::mouseMove(m_view.get(), QPoint(x, 300));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, QPoint(300, 300));
    QTRY_COMPARE(refusals(), 1);
    QCOMPARE(x(), 0.0);
    QCOMPARE(m_second->property("clicks").toInt(), 0);
}

void PopVetoTest::refusedTouchIsTaken_data()
{
    QTest::addColumn<bool>("touch");
    QTest::newRow("touch") << true;
    QTest::newRow("mouse") << false;
}

// what lay under the finger does not follow it any further, and the navigator lets go after it
void PopVetoTest::refusedTouchIsTaken()
{
    QFETCH(bool, touch);
    make(false);
    m_second->setProperty("allowed", false);
    QObject *handle = m_second->property("handle").value<QObject *>();
    QPoint at(8, 530);
    if (touch)
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
    else
        QTest::mousePress(m_view.get(), Qt::LeftButton, {}, at);
    const auto move = [&](int x) {
        at.setX(x);
        if (touch)
            QTest::touchEvent(m_view.get(), m_device).move(0, at);
        else
            QTest::mouseMove(m_view.get(), at);
    };
    move(30);
    QTRY_COMPARE(refusals(), 1);
    QCOMPARE(handle->property("cancels").toInt(), 1);
    const int moves = handle->property("moves").toInt();
    QVERIFY(m_navigator->keepTouchGrab() || m_navigator->keepMouseGrab());
    for (int x = 60; x <= 300; x += 30)
        move(x);
    QCOMPARE(handle->property("moves").toInt(), moves);
    if (touch)
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
    else
        QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, at);
    QCOMPARE(handle->property("releases").toInt(), 0);
    QVERIFY(!m_navigator->keepTouchGrab());
    QVERIFY(!m_navigator->keepMouseGrab());
    QTest::qWait(20);
    QCOMPARE(refusals(), 1);
}

void PopVetoTest::refusedDuringTheSwipe_data()
{
    QTest::addColumn<bool>("declares");
    QTest::addColumn<int>("to");
    QTest::addColumn<int>("refused");
    QTest::newRow("navigator, would pop") << false << 300 << 1;
    QTest::newRow("navigator, would stay") << false << 100 << 0;
    QTest::newRow("scroller, would pop") << true << 300 << 1;
}

// the page keeps following the finger and returns when it lifts
void PopVetoTest::refusedDuringTheSwipe()
{
    QFETCH(bool, declares);
    QFETCH(int, to);
    QFETCH(int, refused);
    make(declares);
    QSignalSpy popped(m_navigator.get(), &PageNavigator::gesturePopped);
    QPoint at = swipe(60, false);
    QVERIFY(m_navigator->userGestureInProgress());
    m_second->setProperty("allowed", false);
    const double before = x();
    while (at.x() < to) {
        QTest::qWait(8);
        at += QPoint(12, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    QVERIFY(x() > before);
    release(at);
    settle();
    QVERIFY(m_second);
    QCOMPARE(m_navigator->depth(), 2);
    QCOMPARE(x(), 0.0);
    QCOMPARE(refusals(), refused);
    QCOMPARE(popped.count(), 0);
    QVERIFY(!m_navigator->userGestureInProgress());
}

void PopVetoTest::systemBack_data()
{
    QTest::addColumn<PageNavigator::PageTransition>("transition");
    QTest::newRow("slide") << PageNavigator::SlideTransition;
    QTest::newRow("fade") << PageNavigator::FadeTransition;
}

void PopVetoTest::systemBack()
{
    QFETCH(PageNavigator::PageTransition, transition);
    m_navigator->setPageTransition(transition);
    m_second->setProperty("allowed", false);
    QVERIFY(m_navigator->canHandleSystemBack()); // else the system would leave the app
    m_navigator->systemBackInvoked(); // a key, or a gesture without preview
    QCOMPARE(m_navigator->depth(), 2);
    QCOMPARE(refusals(), 1);
    m_navigator->systemBackStarted(300, false); // a gesture with progress: no preview
    m_navigator->systemBackProgressed(0.5, 300);
    QVERIFY(!m_navigator->userGestureInProgress());
    m_navigator->systemBackInvoked();
    QCOMPARE(m_navigator->depth(), 2);
    QCOMPARE(refusals(), 2);
    m_second->setProperty("allowed", true);
    m_navigator->systemBackInvoked();
    QCOMPARE(m_navigator->depth(), 1);
}

void PopVetoTest::refusedDuringThePreview_data()
{
    systemBack_data();
}

void PopVetoTest::refusedDuringThePreview()
{
    QFETCH(PageNavigator::PageTransition, transition);
    m_navigator->setPageTransition(transition);
    m_navigator->systemBackStarted(300, false);
    m_navigator->systemBackProgressed(0.8, 300);
    QVERIFY(m_navigator->userGestureInProgress());
    m_second->setProperty("allowed", false);
    m_navigator->systemBackInvoked();
    settle();
    QVERIFY(m_second);
    QCOMPARE(m_navigator->depth(), 2);
    QCOMPARE(refusals(), 1);
    QCOMPARE(x(), 0.0);
    QVERIFY(!m_navigator->userGestureInProgress());
}

// on the first page a "no" keeps the system's back in the app, as Flutter's popDisposition
void PopVetoTest::firstPage()
{
    m_navigator->popToRoot();
    QVERIFY(!m_navigator->canHandleSystemBack());
    m_first->setProperty("allowed", false);
    QVERIFY(m_navigator->canHandleSystemBack());
    m_navigator->systemBackInvoked();
    QCOMPARE(m_first->property("refusals").toInt(), 1);
    QCOMPARE(m_navigator->depth(), 1);
    m_first->setProperty("allowed", true);
    QVERIFY(!m_navigator->canHandleSystemBack());
}

// the native bar's button (NativeExtras.Shell)
void PopVetoTest::backButton()
{
    m_second->setProperty("allowed", false);
    QVERIFY(!m_navigator->goBack());
    QCOMPARE(refusals(), 1);
    QCOMPARE(m_navigator->depth(), 2);
    m_second->setProperty("allowed", true);
    QVERIFY(m_navigator->goBack());
    QCOMPARE(m_navigator->depth(), 1);
}

void PopVetoTest::codeDecidesForItself()
{
    m_second->setProperty("allowed", false);
    QVERIFY(m_navigator->pop());
    QCOMPARE(refusals(), 0);
    QCOMPARE(m_navigator->depth(), 1);
    make(false);
    m_second->setProperty("allowed", false);
    m_navigator->popToRoot();
    QCOMPARE(m_navigator->depth(), 1);
}

void PopVetoTest::onlyTheTopPageCounts()
{
    m_first->setProperty("allowed", false);
    swipe(300);
    QCOMPARE(m_navigator->depth(), 1);
    QCOMPARE(m_first->property("refusals").toInt(), 0);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::PopVetoTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "popvetotest.moc"
