// SPDX-License-Identifier: BSD-3-Clause
// The system's edit menu while the list its field is in scrolls (editmenu_p.h), with a menu
// that only counts.
#include "editmenu_p.h"
#include "platformscroller.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickView>
#include <QRectF>
#include <QSignalSpy>
#include <QTest>

#include <memory>
#include <utility>

namespace NativeExtras {

static const char *const kPage = R"(
import QtQuick

Item {
    readonly property Flickable list: flickable
    readonly property TextInput field: input
    readonly property TextInput outside: other
    Flickable {
        id: flickable
        width: 400; height: 400
        contentHeight: 2000
        TextInput { id: input; y: 200; width: 400; height: 40; text: "some words" }
    }
    TextInput { id: other; y: 500; width: 400; height: 40 }
}
)";

class CountingMenu : public EditMenu
{
public:
    bool isOpen() const override { return open; }
    void hide() override { open = false; ++hides; }
    void show(QWindow *, const QRectF &target) override { open = true; shown = target; ++shows; }

    bool open = false;
    int hides = 0;
    int shows = 0;
    void whenClosed(QObject *context, std::function<void()> then) override
    {
        if (closing)
            waiting = { context, std::move(then) };
        else
            then();
    }
    void finishClosing()
    {
        closing = false;
        if (waiting.first)
            std::exchange(waiting, {}).second();
    }

    QRectF shown;
    bool closing = false;
    std::pair<QPointer<QObject>, std::function<void()>> waiting;
};

class EditMenuTest : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void hidesAndComesBack();
    void staysClosed();
    void otherFieldKeepsIt();
    void changed_data();
    void changed();
    void changedAfterwards_data();
    void changedAfterwards();
    void outOfSight();
    void openedMeanwhile();
    void stillClosing();
    void scrollsAgainWhileClosing();
    void goneWhileClosing();
    void targetTakenAway();
    void withTheScroller();
    void tapBeside();
    void entries_data();
    void entries();
    void entriesOfOtherObjects();
    void tapGoesOn();

private:
    void scrollTo(double y)
    {
        m_list->setProperty("contentY", y);
        m_rule->scrolled(m_list);
        m_rule->scrollEnded(m_list);
    }

    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<EditMenuWhileScrolling> m_rule;
    CountingMenu m_menu;
    QQuickItem *m_list = nullptr;
    QQuickItem *m_field = nullptr;
    QQuickItem *m_outside = nullptr;
};

void EditMenuTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    QQmlComponent component(m_view->engine());
    component.setData(kPage, QUrl("editmenutest.qml"));
    auto *page = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(page, qPrintable(component.errorString()));
    page->setParent(m_view.get());
    page->setParentItem(m_view->contentItem());
    m_list = page->property("list").value<QQuickItem *>();
    m_field = page->property("field").value<QQuickItem *>();
    m_outside = page->property("outside").value<QQuickItem *>();
    m_view->show();
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    m_field->forceActiveFocus();
    m_menu = CountingMenu();
    m_menu.open = true;
    m_rule = std::make_unique<EditMenuWhileScrolling>(&m_menu);
}

void EditMenuTest::cleanup()
{
    m_rule.reset();
    m_view.reset();
}

void EditMenuTest::hidesAndComesBack()
{
    m_list->setProperty("contentY", 20);
    m_rule->scrolled(m_list);
    QVERIFY(!m_menu.open);
    m_list->setProperty("contentY", 120);
    m_rule->scrolled(m_list);
    QCOMPARE(m_menu.shows, 0); // not before the list rests
    m_rule->scrollEnded(m_list);
    QCOMPARE(m_menu.shows, 1);
    QVERIFY(QRectF(0, 80, 400, 40).contains(m_menu.shown)); // where the field is now
    scrollTo(0); // and again
    QCOMPARE(m_menu.hides, 2);
    QCOMPARE(m_menu.shows, 2);
    QVERIFY(QRectF(0, 200, 400, 40).contains(m_menu.shown));
}

void EditMenuTest::staysClosed()
{
    m_menu.open = false;
    scrollTo(120);
    QCOMPARE(m_menu.hides, 0);
    QCOMPARE(m_menu.shows, 0);
}

// the menu of a field that does not move
void EditMenuTest::otherFieldKeepsIt()
{
    m_outside->forceActiveFocus();
    scrollTo(120);
    QVERIFY(m_menu.open);
    QCOMPARE(m_menu.hides, 0);
}

void EditMenuTest::changed_data()
{
    QTest::addColumn<QString>("what");
    QTest::newRow("text") << "text";
    QTest::newRow("selection") << "selection";
    QTest::newRow("focus") << "focus";
    QTest::newRow("field deleted") << "deleted";
}

void EditMenuTest::changed()
{
    QFETCH(QString, what);
    m_rule->scrolled(m_list);
    if (what == "text")
        m_field->setProperty("text", "other words");
    else if (what == "selection")
        QMetaObject::invokeMethod(m_field, "select", Q_ARG(int, 0), Q_ARG(int, 4));
    else if (what == "focus")
        m_outside->forceActiveFocus();
    else
        delete m_field;
    m_rule->scrollEnded(m_list);
    scrollTo(100); // it is not waited for any longer either
    QCOMPARE(m_menu.shows, 0);
}

void EditMenuTest::changedAfterwards_data()
{
    changed_data();
    QTest::newRow("cursor") << "cursor";
    QTest::newRow("nothing") << "nothing";
}

// Qt closes only the menu it showed itself
void EditMenuTest::changedAfterwards()
{
    QFETCH(QString, what);
    scrollTo(120);
    QVERIFY(m_menu.open);
    if (what == "text")
        QTest::keyClick(m_view.get(), Qt::Key_X);
    else if (what == "selection")
        QMetaObject::invokeMethod(m_field, "select", Q_ARG(int, 0), Q_ARG(int, 4));
    else if (what == "focus")
        m_outside->forceActiveFocus();
    else if (what == "deleted")
        delete m_field;
    else if (what == "cursor")
        m_field->setProperty("cursorPosition", 3);
    QCOMPARE(m_menu.open, what == "nothing");
    if (what == "nothing")
        return;
    m_menu.open = true; // opened by the user: not ours any longer
    if (m_outside->hasActiveFocus() || what == "deleted")
        return;
    QTest::keyClick(m_view.get(), Qt::Key_Y);
    QVERIFY(m_menu.open);
}

void EditMenuTest::outOfSight()
{
    scrollTo(700);
    QCOMPARE(m_menu.shows, 0);
    scrollTo(800);
    QCOMPARE(m_menu.shows, 0);
    scrollTo(150);
    QCOMPARE(m_menu.shows, 1);
    QCOMPARE(m_menu.hides, 1);
}

// by the user, while it was waited for
void EditMenuTest::openedMeanwhile()
{
    scrollTo(700);
    m_menu.open = true;
    m_rule->scrollEnded(m_list);
    QCOMPARE(m_menu.shows, 0);
    m_list->setProperty("contentY", 0);
    scrollTo(120); // hidden and shown as always
    QCOMPARE(m_menu.hides, 2);
    QCOMPARE(m_menu.shows, 1);
}

// a menu shown while the last one closes is lost: a short flick ends before that
void EditMenuTest::stillClosing()
{
    m_menu.closing = true;
    scrollTo(120);
    QCOMPARE(m_menu.shows, 0);
    m_menu.finishClosing();
    QCOMPARE(m_menu.shows, 1);
    QVERIFY(QRectF(0, 80, 400, 40).contains(m_menu.shown));
}

void EditMenuTest::scrollsAgainWhileClosing()
{
    m_menu.closing = true;
    scrollTo(60);
    m_list->setProperty("contentY", 90);
    m_rule->scrolled(m_list);
    m_menu.finishClosing();
    QCOMPARE(m_menu.shows, 0);
    m_list->setProperty("contentY", 120);
    m_rule->scrollEnded(m_list);
    QCOMPARE(m_menu.shows, 1);
    QVERIFY(QRectF(0, 80, 400, 40).contains(m_menu.shown));
}

void EditMenuTest::goneWhileClosing()
{
    m_menu.closing = true;
    scrollTo(120);
    m_rule.reset();
    m_menu.finishClosing();
    QCOMPARE(m_menu.shows, 0);
}

// in the middle of a drag
void EditMenuTest::targetTakenAway()
{
    m_rule->scrolled(m_list);
    m_rule->scrollEnded(nullptr);
    QCOMPARE(m_menu.shows, 0);
    m_menu.open = true; // the next one is handled as the first
    scrollTo(120);
    QCOMPARE(m_menu.hides, 2);
    QCOMPARE(m_menu.shows, 1);
}

// a drag and the fling after it are one scroll
void EditMenuTest::withTheScroller()
{
    m_list->setProperty("contentHeight", 500);
    auto *scroller = new PlatformScroller(m_view->contentItem());
    scroller->setPhysics(PlatformScroller::Bouncing);
    scroller->setPressThrough(true);
    scroller->setTarget(m_list);
    scroller->m_editMenu = std::make_unique<EditMenuWhileScrolling>(&m_menu);
    std::unique_ptr<QPointingDevice> device(QTest::createTouchDevice());
    QPoint at(300, 350);
    QTest::touchEvent(m_view.get(), device.get()).press(0, at);
    for (int i = 0; i < 6; ++i) {
        QTest::qWait(8);
        at -= QPoint(0, 10);
        QTest::touchEvent(m_view.get(), device.get()).move(0, at);
    }
    QVERIFY(scroller->scrolling());
    QVERIFY(!m_menu.open);
    QTest::touchEvent(m_view.get(), device.get()).release(0, at);
    QVERIFY(scroller->scrolling()); // flung
    QCOMPARE(m_menu.shows, 0);
    QTRY_VERIFY(!scroller->scrolling());
    QCOMPARE(m_list->property("contentY").toDouble(), 100.0); // sprung back to the end
    QCOMPARE(m_menu.hides, 1);
    QCOMPARE(m_menu.shows, 1);
    QVERIFY(QRectF(0, 100, 400, 40).contains(m_menu.shown));
}

// The scroller is a drag's only candidate there and starts one with the touch, as Flutter's does.
// The system closes the menu at a tap, and it must not come back.
void EditMenuTest::tapBeside()
{
    auto *scroller = new PlatformScroller(m_view->contentItem());
    scroller->setPressThrough(true);
    scroller->setTarget(m_list);
    scroller->m_editMenu = std::make_unique<EditMenuWhileScrolling>(&m_menu);
    QSignalSpy scrolling(scroller, &PlatformScroller::scrollingChanged);
    std::unique_ptr<QPointingDevice> device(QTest::createTouchDevice());
    const QPoint at(300, 350);
    QTest::touchEvent(m_view.get(), device.get()).press(0, at);
    QTest::qWait(150); // longer than a press is held back
    m_menu.open = false; // the system
    QTest::touchEvent(m_view.get(), device.get()).release(0, at);
    QTRY_VERIFY(!scroller->scrolling());
    QVERIFY(!scrolling.isEmpty());
    QCOMPARE(m_menu.hides, 0);
    QCOMPARE(m_menu.shows, 0);
}

void EditMenuTest::entries_data()
{
    QTest::addColumn<QByteArray>("field");
    QTest::addColumn<bool>("select");
    QTest::addColumn<bool>("copy");

    QTest::newRow("empty") << QByteArray("TextInput {}") << false << true;
    QTest::newRow("text") << QByteArray("TextInput { text: 'some words' }") << true << true;
    QTest::newRow("blanks") << QByteArray("TextInput { text: '  ' }") << true << true;
    QTest::newRow("empty password")
            << QByteArray("TextInput { echoMode: TextInput.Password }") << false << false;
    QTest::newRow("password")
            << QByteArray("TextInput { text: 'abc'; echoMode: TextInput.Password }")
            << true << false;
    QTest::newRow("shown while typed")
            << QByteArray("TextInput { text: 'abc'; echoMode: TextInput.PasswordEchoOnEdit }")
            << true << false;
    QTest::newRow("no echo")
            << QByteArray("TextInput { text: 'abc'; echoMode: TextInput.NoEcho }")
            << true << false;
    // a hint to the keyboard, the text is there to read
    QTest::newRow("sensitive")
            << QByteArray("TextInput { text: 'abc'; inputMethodHints: Qt.ImhSensitiveData }")
            << true << true;
    QTest::newRow("empty page") << QByteArray("TextEdit {}") << false << true;
    QTest::newRow("last line empty")
            << QByteArray("TextEdit { text: 'abc\\n'; Component.onCompleted: cursorPosition = 4 }")
            << true << true;
    QTest::newRow("first line empty") << QByteArray("TextEdit { text: '\\nabc' }") << true << true;
    QTest::newRow("read only") << QByteArray("TextEdit { readOnly: true; text: 'abc' }")
                               << true << true;
}

void EditMenuTest::entries()
{
    QFETCH(QByteArray, field);
    QFETCH(bool, select);
    QFETCH(bool, copy);
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\n" + field, QUrl("entries.qml"));
    std::unique_ptr<QObject> object(component.create());
    QVERIFY2(object, qPrintable(component.errorString()));
    QCOMPARE(editMenuOffers(EditMenuEntry::Select, object.get()), select);
    QCOMPARE(editMenuOffers(EditMenuEntry::SelectAll, object.get()), select);
    QCOMPARE(editMenuOffers(EditMenuEntry::Copy, object.get()), copy);
    QCOMPARE(editMenuOffers(EditMenuEntry::Cut, object.get()), copy);
}

// nothing is known of it: Qt's answer stands
void EditMenuTest::entriesOfOtherObjects()
{
    QObject other;
    for (QObject *field : { &other, static_cast<QObject *>(nullptr) }) {
        for (EditMenuEntry entry : { EditMenuEntry::Select, EditMenuEntry::SelectAll,
                                     EditMenuEntry::Copy, EditMenuEntry::Cut })
            QVERIFY(editMenuOffers(entry, field));
    }
}

void EditMenuTest::tapGoesOn()
{
    QVERIFY(!editMenuTapGoesOn({ 100, 220 })); // the field
    QVERIFY(editMenuTapGoesOn({ 100, 190 })); // above it in the list
    QVERIFY(editMenuTapGoesOn({ 100, 520 })); // another field
    m_list->setProperty("contentY", 120);
    QTRY_VERIFY(!editMenuTapGoesOn({ 100, 100 }));
    QVERIFY(editMenuTapGoesOn({ 100, 220 }));
    m_list->setProperty("contentY", 220); // its upper half is clipped by the list
    QTRY_VERIFY(!editMenuTapGoesOn({ 100, 10 }));
    QVERIFY(editMenuTapGoesOn({ 100, 100 }));
}

} // namespace NativeExtras

QTEST_MAIN(NativeExtras::EditMenuTest)

#include "editmenutest.moc"
