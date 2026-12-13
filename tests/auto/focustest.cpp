// SPDX-License-Identifier: BSD-3-Clause
// Which page of a PageNavigator gets the keys: each is a focus scope of its own, as Flutter's
// _ModalScope.
#include "pagenavigator.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QTest>

#include <memory>

namespace NativeExtras {

static const char *const kPage = R"(
import QtQuick

Item {
    readonly property TextInput first: one
    readonly property TextInput second: two
    TextInput { id: one; focus: true; width: 400; height: 40 }
    TextInput { id: two; y: 40; width: 400; height: 40 }
}
)";

class FocusTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { m_device = QTest::createTouchDevice(); }
    void init();
    void cleanup();
    void pushedPageTakesTheKeys_data();
    void pushedPageTakesTheKeys();
    void returnsToTheSameField_data();
    void returnsToTheSameField();
    void fieldOutsideKeepsIt();
    void pageThatIsAScope();
    void fieldTouchedOnTheWay_data();
    void fieldTouchedOnTheWay();
    void outsideFieldTouchedOnTheWay_data() { fieldTouchedOnTheWay_data(); }
    void outsideFieldTouchedOnTheWay();
    void givenUpOnTheWay();
    void severalPagesAtOnce();
    void swipe_data();
    void swipe();
    void swipeBesideAFocusedField_data();
    void swipeBesideAFocusedField();
    void swipeWithTheFocusNowhere();
    void nestedSwipe();
    void nobodyAskedForIt();
    void coveredFieldGetsNoKeys();
    void withoutFocusAtTheNavigator();
    void nested();
    void coveredPageAsksForIt_data();
    void coveredPageAsksForIt();
    void pageAsksDuringASwipe();
    void menuThatOpensAPage();
    void openPopupKeepsIt();

private:
    void type() { QTest::keyClick(m_view.get(), Qt::Key_X); }
    QQuickItem *field(QQuickItem *page, const char *name) const
    {
        return page->property(name).value<QQuickItem *>();
    }
    QString text(QQuickItem *page, const char *name) const
    {
        return field(page, name)->property("text").toString();
    }

    void tap(QQuickItem *item)
    {
        const QPoint at = item->mapToScene(QPointF(200, 20)).toPoint();
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
    }
    // A finger from the edge strip to the right, slow enough not to fling. The caller lifts it.
    QPoint drag(int distance)
    {
        QPoint at(8, 300);
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
        for (int moved = 0; moved < distance; moved += 12) {
            QTest::qWait(8);
            at += QPoint(12, 0);
            QTest::touchEvent(m_view.get(), m_device).move(0, at);
        }
        return at;
    }
    void lift(QPoint at)
    {
        QTest::qWait(60); // at rest: the place decides
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
    }
    // a page of its own kind
    QQuickItem *create(QQmlComponent *component, const QByteArray &qml)
    {
        component->setData("import QtQuick\nimport NativeExtras.Navigation\n" + qml,
                           QUrl("focustest2.qml"));
        return m_navigator->push(component, {}, true);
    }

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_navigator;
    QQuickItem *m_first = nullptr;
};

void FocusTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    m_page->setData(kPage, QUrl("focustest.qml"));
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_navigator->setFocus(true);
    m_view->show();
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    m_first = m_navigator->push(m_page.get(), {}, true);
    QVERIFY2(m_first, qPrintable(m_page->errorString()));
}

void FocusTest::cleanup()
{
    m_navigator.reset();
    m_page.reset();
    m_view.reset();
}

void FocusTest::pushedPageTakesTheKeys_data()
{
    QTest::addColumn<bool>("immediate");
    QTest::newRow("animated") << false;
    QTest::newRow("at once") << true;
}

void FocusTest::pushedPageTakesTheKeys()
{
    QFETCH(bool, immediate);
    type();
    QCOMPARE(text(m_first, "first"), "x");
    QQuickItem *page = m_navigator->push(m_page.get(), {}, immediate);
    type(); // from the start of the push
    QCOMPARE(text(page, "first"), "x");
    QCOMPARE(text(m_first, "first"), "x");
}

void FocusTest::returnsToTheSameField_data()
{
    pushedPageTakesTheKeys_data();
}

void FocusTest::returnsToTheSameField()
{
    QFETCH(bool, immediate);
    field(m_first, "second")->forceActiveFocus();
    m_navigator->push(m_page.get(), {}, immediate);
    QTRY_VERIFY(!m_navigator->running()); // the first page is covered and hidden
    QVERIFY(m_navigator->pop());
    type(); // from the start of the pop
    QCOMPARE(text(m_first, "second"), "x");
    QTRY_VERIFY(!m_navigator->running());
    type();
    QCOMPARE(text(m_first, "second"), "xx");
}

void FocusTest::fieldOutsideKeepsIt()
{
    auto *outside = qobject_cast<QQuickItem *>(m_page->create());
    QVERIFY(outside);
    outside->setParentItem(m_view->contentItem());
    field(outside, "first")->forceActiveFocus();
    QQuickItem *page = m_navigator->push(m_page.get());
    QVERIFY(field(outside, "first")->hasActiveFocus());
    QVERIFY(!field(page, "first")->hasActiveFocus());
    delete outside;
}

// such as a Page of Qt Quick Controls
void FocusTest::pageThatIsAScope()
{
    QQmlComponent component(m_view->engine());
    QQuickItem *page = create(&component, R"(
FocusScope {
    readonly property TextInput first: one
    TextInput { id: one; focus: true; width: 400; height: 40 }
}
)");
    QVERIFY2(page, qPrintable(component.errorString()));
    type();
    QCOMPARE(text(page, "first"), "x");
    QVERIFY(m_navigator->pop());
    type();
    QCOMPARE(text(m_first, "first"), "x");
}

void FocusTest::fieldTouchedOnTheWay_data()
{
    QTest::addColumn<bool>("push");
    QTest::newRow("push") << true;
    QTest::newRow("pop") << false;
}

// the one that the user picks while the pages still move keeps it when they have arrived
void FocusTest::fieldTouchedOnTheWay()
{
    QFETCH(bool, push);
    QQuickItem *page = m_first;
    if (push) {
        page = m_navigator->push(m_page.get());
        QTest::qWait(250); // until the field is under the finger
    } else {
        m_navigator->push(m_page.get(), {}, true);
        m_navigator->pop();
    }
    QVERIFY(m_navigator->running());
    tap(field(page, "second"));
    QVERIFY(field(page, "second")->hasActiveFocus());
    QTRY_VERIFY(!m_navigator->running());
    type();
    QCOMPARE(text(page, "second"), "x");
    QCOMPARE(text(page, "first"), QString());
}

void FocusTest::outsideFieldTouchedOnTheWay()
{
    QFETCH(bool, push);
    m_navigator->setHeight(400); // beside it, so the touch does not land on a page
    std::unique_ptr<QObject> object(m_page->create());
    auto *outside = qobject_cast<QQuickItem *>(object.get());
    QVERIFY(outside);
    outside->setParentItem(m_view->contentItem());
    outside->setY(450);
    QVERIFY(!field(outside, "first")->hasActiveFocus());
    QQuickItem *page = m_navigator->push(m_page.get(), {}, !push);
    if (!push)
        QVERIFY(m_navigator->pop());
    QVERIFY(m_navigator->running());
    tap(field(outside, "second"));
    QVERIFY(field(outside, "second")->hasActiveFocus());
    QTest::qWait(100); // frames of the motion
    QVERIFY(m_navigator->running());
    QVERIFY(field(outside, "second")->hasActiveFocus());
    QTRY_VERIFY(!m_navigator->running());
    type();
    QCOMPARE(text(outside, "second"), "x");
    if (push)
        QCOMPARE(text(page, "first"), QString());
    QCOMPARE(text(m_first, "first"), QString());
}

// The focus is given once, when the top page changes, and not frame by frame: an app that takes
// it away while the pages move (to close the keyboard, say) does not get it back against its will.
void FocusTest::givenUpOnTheWay()
{
    QQuickItem *page = m_navigator->push(m_page.get());
    QVERIFY(field(page, "first")->hasActiveFocus());
    m_navigator->setFocus(false);
    QTest::qWait(100);
    QVERIFY(m_navigator->running());
    QVERIFY(!field(page, "first")->hasActiveFocus());
    QTRY_VERIFY(!m_navigator->running());
    QVERIFY(!field(page, "first")->hasActiveFocus());
    QVERIFY(!m_navigator->hasFocus());
}

void FocusTest::swipe_data()
{
    QTest::addColumn<bool>("goesBack");
    QTest::addColumn<int>("distance");
    QTest::newRow("to the end") << true << 300;
    QTest::newRow("past the end") << true << 480; // the page is gone with the finger's lift
    QTest::newRow("let go early") << false << 96;
}

// The keyboard closes when the page begins to move, and no page gets the focus back by itself
// afterwards, whichever way it ends: as in Flutter. The pages still know their item.
void FocusTest::swipe()
{
    QFETCH(bool, goesBack);
    QFETCH(int, distance);
    field(m_first, "second")->forceActiveFocus();
    QQuickItem *page = m_navigator->push(m_page.get(), {}, true);
    field(page, "second")->forceActiveFocus();
    const QPoint at = drag(distance);
    QVERIFY(m_navigator->userGestureInProgress());
    type();
    QCOMPARE(text(page, "second"), QString());
    lift(at);
    QTRY_VERIFY(!m_navigator->running());
    QCOMPARE(m_navigator->depth(), goesBack ? 1 : 2);
    QQuickItem *top = goesBack ? m_first : page;
    type();
    QCOMPARE(text(m_first, "first") + text(m_first, "second"), QString());
    if (!goesBack)
        QCOMPARE(text(page, "first") + text(page, "second"), QString());
    QVERIFY(m_navigator->hasActiveFocus()); // it waits there for the next page

    m_navigator->push(m_page.get(), {}, true);
    QVERIFY(m_navigator->pop()); // with a button
    type();
    QCOMPARE(text(top, "second"), "x");
}

// the swipe is none of its business, and the page that came up is the one to take the focus later
void FocusTest::swipeBesideAFocusedField_data()
{
    swipe_data();
}

void FocusTest::swipeBesideAFocusedField()
{
    QFETCH(bool, goesBack);
    QFETCH(int, distance);
    std::unique_ptr<QObject> object(m_page->create());
    auto *outside = qobject_cast<QQuickItem *>(object.get());
    QVERIFY(outside);
    outside->setParentItem(m_view->contentItem());
    outside->setY(500);
    QQuickItem *page = m_navigator->push(m_page.get(), {}, true);
    field(outside, "first")->forceActiveFocus();
    const QPoint at = drag(distance);
    QVERIFY(m_navigator->userGestureInProgress());
    type();
    lift(at);
    QTRY_VERIFY(!m_navigator->running());
    QCOMPARE(m_navigator->depth(), goesBack ? 1 : 2);
    type();
    QCOMPARE(text(outside, "first"), "xx");
    m_navigator->forceActiveFocus();
    type();
    QCOMPARE(text(goesBack ? m_first : page, "first"), "x");
}

// the keyboard was closed, and the page that comes up asks for the focus: it stays closed
void FocusTest::swipeWithTheFocusNowhere()
{
    m_navigator->push(m_page.get(), {}, true);
    m_navigator->setFocus(false);
    lift(drag(300));
    QTRY_VERIFY(!m_navigator->running());
    QCOMPARE(m_navigator->depth(), 1);
    QVERIFY(!m_navigator->hasFocus());
    QVERIFY(!field(m_first, "first")->hasActiveFocus());
}

void FocusTest::severalPagesAtOnce()
{
    field(m_first, "second")->forceActiveFocus();
    m_navigator->push(m_page.get(), {}, true);
    m_navigator->push(m_page.get());
    QVERIFY(m_navigator->popTo(m_first));
    type();
    QCOMPARE(text(m_first, "second"), "x");
    QTRY_VERIFY(!m_navigator->running());
    QQuickItem *page = m_navigator->replaceAll(m_page.get());
    type();
    QCOMPARE(text(page, "first"), "x");
}

// Pages without a field that wants it: nothing gets the focus that did not have it before
void FocusTest::nobodyAskedForIt()
{
    m_navigator.reset();
    QVERIFY(!m_view->activeFocusItem() || m_view->activeFocusItem() == m_view->contentItem());
    QQuickItem *before = m_view->activeFocusItem();
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    for (const char *qml : { "Item {}", "FocusScope { TextInput {} }" }) {
        QQmlComponent component(m_view->engine());
        QVERIFY2(create(&component, qml), qPrintable(component.errorString()));
        QCOMPARE(m_view->activeFocusItem(), before);
        QVERIFY(!m_navigator->hasFocus());
    }
}

// Nobody asked for the focus, but the user tapped a field: what is typed after the push must not
// go on into the page that is covered.
void FocusTest::coveredFieldGetsNoKeys()
{
    m_navigator.reset();
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    QQmlComponent component(m_view->engine());
    QQuickItem *page = create(&component, R"(
Item {
    readonly property TextInput first: one
    TextInput { id: one; width: 400; height: 40 }
}
)");
    QVERIFY2(page, qPrintable(component.errorString()));
    tap(field(page, "first"));
    type();
    QCOMPARE(text(page, "first"), "x");
    QQuickItem *above = m_navigator->push(&component);
    type();
    QCOMPARE(text(page, "first"), "x");
    QCOMPARE(text(above, "first"), QString()); // it did not ask either
    QVERIFY(m_navigator->pop());
    type();
    QCOMPARE(text(page, "first"), "xx");
}

// The app did not say focus: true at the navigator: a page's field that wants the focus gets it
// where nobody else has it.
void FocusTest::withoutFocusAtTheNavigator()
{
    m_navigator.reset();
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_first = m_navigator->push(m_page.get(), {}, true);
    type();
    QCOMPARE(text(m_first, "first"), "x");
}

// the swipe of the outer page takes the focus out of the inner navigator as well
void FocusTest::nestedSwipe()
{
    QQmlComponent component(m_view->engine());
    QQuickItem *page = create(&component, R"(
Item {
    readonly property PageNavigator inner: navigator
    PageNavigator {
        id: navigator
        focus: true
        anchors.fill: parent
        initialPage: Component {
            Item {
                property TextInput first: innerOne
                TextInput { id: innerOne; focus: true; width: 400; height: 40 }
            }
        }
    }
}
)");
    QVERIFY2(page, qPrintable(component.errorString()));
    auto *inner = page->property("inner").value<PageNavigator *>();
    QVERIFY(field(inner->currentItem(), "first")->hasActiveFocus());
    const QPoint at = drag(96);
    QVERIFY(m_navigator->userGestureInProgress());
    QVERIFY(!field(inner->currentItem(), "first")->hasActiveFocus());
    lift(at);
    QTRY_VERIFY(!m_navigator->running());
    QVERIFY(!field(inner->currentItem(), "first")->hasActiveFocus());
}

void FocusTest::nested()
{
    QQmlComponent component(m_view->engine());
    QQuickItem *page = create(&component, R"(
Item {
    readonly property PageNavigator inner: navigator
    readonly property TextInput first: one
    TextInput { id: one; y: 500; width: 400; height: 40 }
    PageNavigator {
        id: navigator
        focus: true
        width: 400; height: 400
        initialPage: Component {
            Item {
                property TextInput first: innerOne
                TextInput { id: innerOne; focus: true; width: 400; height: 40 }
            }
        }
    }
}
)");
    QVERIFY2(page, qPrintable(component.errorString()));
    auto *inner = page->property("inner").value<PageNavigator *>();
    QQuickItem *innerFirst = inner->currentItem();
    type();
    QCOMPARE(text(innerFirst, "first"), "x");
    QQuickItem *innerSecond = inner->push(m_page.get());
    type();
    QCOMPARE(text(innerSecond, "first"), "x");
    QVERIFY(inner->pop());
    type();
    QCOMPARE(text(innerFirst, "first"), "xx");
    QTRY_VERIFY(!inner->running());

    // the outer page goes and comes back with what was focused inside
    QQuickItem *above = m_navigator->push(m_page.get(), {}, true);
    type();
    QCOMPARE(text(above, "first"), "x");
    QVERIFY(m_navigator->pop(true));
    type();
    QCOMPARE(text(innerFirst, "first"), "xxx");

    // the inner one leaves a field beside it in the same page alone
    field(page, "first")->forceActiveFocus();
    inner->push(m_page.get());
    type();
    QCOMPARE(text(page, "first"), "x");
}

void FocusTest::coveredPageAsksForIt_data()
{
    QTest::addColumn<QString>("focus");
    QTest::newRow("in the page above") << "page";
    QTest::newRow("beside the navigator") << "outside";
    QTest::newRow("nowhere, after a swipe") << "released";
}

// Say, when an answer from the network arrives: its field is only noted for when it is back.
void FocusTest::coveredPageAsksForIt()
{
    QFETCH(QString, focus);
    std::unique_ptr<QObject> object(m_page->create());
    auto *outside = qobject_cast<QQuickItem *>(object.get());
    outside->setParentItem(m_view->contentItem());
    outside->setY(500);
    QQuickItem *page = m_navigator->push(m_page.get(), {}, true);
    if (focus == "outside") {
        field(outside, "first")->forceActiveFocus();
    } else if (focus == "released") {
        lift(drag(96));
        QTRY_VERIFY(!m_navigator->running());
    }
    field(m_first, "second")->forceActiveFocus();
    QCoreApplication::processEvents();
    type();
    QCOMPARE(text(m_first, "first") + text(m_first, "second"), QString());
    QCOMPARE(text(page, "first"), focus == "page" ? "x" : "");
    QCOMPARE(text(outside, "first"), focus == "outside" ? "x" : "");
    m_navigator->forceActiveFocus();
    QVERIFY(m_navigator->pop());
    type();
    QCOMPARE(text(m_first, "second"), "x");
}

void FocusTest::pageAsksDuringASwipe()
{
    QQuickItem *page = m_navigator->push(m_page.get(), {}, true);
    const QPoint at = drag(96);
    field(page, "second")->forceActiveFocus();
    QVERIFY(!field(page, "second")->hasActiveFocus());
    lift(at);
    QTRY_VERIFY(!m_navigator->running());
    QVERIFY(!field(page, "second")->hasActiveFocus());
}

// Qt Quick Controls gives the focus back to the field that had it before the menu opened, once
// the menu has closed: the field of a page that is covered by then.
void FocusTest::menuThatOpensAPage()
{
    QQmlComponent component(m_view->engine());
    QQuickItem *page = create(&component, R"(
import QtQuick.Controls.Basic
Item {
    readonly property TextInput first: one
    readonly property Menu menu: ownMenu
    TextInput { id: one; focus: true; width: 400; height: 40 }
    Menu { id: ownMenu; MenuItem { text: "open" } }
}
)");
    QVERIFY2(page, qPrintable(component.errorString()));
    auto *menu = page->property("menu").value<QObject *>();
    QMetaObject::invokeMethod(menu, "open");
    QTRY_VERIFY(menu->property("opened").toBool());
    QVERIFY(!field(page, "first")->hasActiveFocus());
    QQuickItem *above = m_navigator->push(m_page.get());
    QMetaObject::invokeMethod(menu, "close");
    QTRY_VERIFY(!menu->property("visible").toBool());
    QCoreApplication::processEvents();
    type();
    QCOMPARE(text(page, "first"), QString());
    QCOMPARE(text(above, "first"), "x");
    QTRY_VERIFY(!m_navigator->running());
    QVERIFY(m_navigator->pop());
    type();
    QCOMPARE(text(page, "first"), "x");
}

// a popup over the page the user sees, and the page below asks for the focus
void FocusTest::openPopupKeepsIt()
{
    QQmlComponent component(m_view->engine());
    QQuickItem *page = create(&component, R"(
import QtQuick.Controls.Basic
Item {
    id: page
    readonly property TextInput first: one
    readonly property TextInput second: inner
    readonly property Popup popup: ownPopup
    TextInput { id: one; focus: true; width: 400; height: 40 }
    Popup {
        id: ownPopup
        focus: true
        width: 200; height: 80
        TextInput { id: inner; focus: true }
    }
}
)");
    QVERIFY2(page, qPrintable(component.errorString()));
    auto *popup = page->property("popup").value<QObject *>();
    QMetaObject::invokeMethod(popup, "open");
    QTRY_VERIFY(popup->property("opened").toBool());
    QVERIFY(field(page, "second")->hasActiveFocus());
    field(m_first, "first")->forceActiveFocus();
    QCoreApplication::processEvents();
    type();
    QCOMPARE(text(page, "second"), "x");
    QCOMPARE(text(m_first, "first") + text(page, "first"), QString());
    QMetaObject::invokeMethod(popup, "close");
    QTRY_VERIFY(!popup->property("visible").toBool());
    type();
    QCOMPARE(text(page, "first"), "x");
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::FocusTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "focustest.moc"
