// SPDX-License-Identifier: BSD-3-Clause
// What two and three quick taps of a finger select in a text field (texttaps_p.h), with a menu
// that only counts.
#include "platformscroller.h"
#include "texttaps_p.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickView>
#include <QTest>

#include <memory>
#include <utility>

namespace NativeExtras {

static const char *const kPage = R"(
import QtQuick
import QtQuick.Templates as T

Item {
    readonly property Flickable list: flickable
    Flickable {
        id: flickable
        width: 400; height: 600
        contentHeight: 2000
        TextInput {
            objectName: "a"; width: 400; height: 40; text: "some plain words"
            font.pixelSize: 20
        }
        TextInput {
            objectName: "b"; y: 40; width: 400; height: 40; text: "other things"
            font.pixelSize: 20
        }
        TextInput {
            objectName: "password"; y: 80; width: 400; height: 40; text: "two words"
            font.pixelSize: 20; echoMode: TextInput.Password
        }
        TextInput {
            objectName: "unselectable"; y: 120; width: 400; height: 40; text: "some words"
            font.pixelSize: 20; selectByMouse: false
        }
        TextEdit {
            objectName: "page"; y: 160; width: 400; height: 120
            text: "first lines of\nthe second paragraph\nend"; font.pixelSize: 20
        }
        T.TextField {
            objectName: "control"; y: 290; width: 400; height: 40; text: "some plain words"
            font.pixelSize: 20
        }
        TextInput {
            objectName: "readonly"; y: 330; width: 400; height: 40; text: "some plain words"
            font.pixelSize: 20; readOnly: true
        }
    }
}
)";

class CountingMenu : public EditMenu
{
public:
    bool isOpen() const override { return open; }
    void hide() override { open = false; }
    void show(QWindow *, const QRectF &) override { open = true; ++shows; }
    void whenClosed(QObject *, std::function<void()> then) override { then(); }

    bool open = false;
    int shows = 0;
};

class TextTapsTest : public QObject
{
    Q_OBJECT
public slots:
    void noteSelection() { m_seen.append(selected("a")); }
private slots:
    void initTestCase() { m_device = QTest::createTouchDevice(); }
    void init();
    void cleanup();
    void word_data();
    void word();
    void paragraph();
    void twoTaps_data();
    void twoTaps();
    void threeTaps();
    void threeTapsInAPage();
    void moreTaps();
    void heldTaps();
    void inAControl();
    void unsteadyFinger_data();
    void unsteadyFinger();
    void spaceUnderTheFinger();
    void hiddenText();
    void fieldWithoutSelection();
    void behindTheEnd();
    void tooSlow();
    void tooFarApart();
    void twoFields();
    void scrolledInBetween();
    void draggedSideways_data();
    void draggedSideways();
    void whileTheListRolls();
    void mouse();
    void typedAfterwards();
    void typedAtOnce();
    void longPress();
    void longPressInAControl();
    void longPressSlides();
    void longPressWithFocus();
    void longPressTooShort();
    void longPressInAHiddenText();
    void longPressBehindTheEnd();
    void longPressBecomesADrag();
    void longPressSlidesTooEarly();
    void longPressTakenAway();
    void longPressTrembles();
    void longPressGivesACaret();
    void longPressCaretSlides();
    void longPressWithAnotherFieldFocused();
    void longPressLeftToOwnHandles();
    void menuClosedByTheSecondTap();
    void noMenuForAFieldWithoutIt_data();
    void noMenuForAFieldWithoutIt();

private:
    QQuickItem *item(const char *name) const { return m_page->findChild<QQuickItem *>(name); }
    // the middle of a character
    QPoint at(const char *name, int character) const
    {
        QQuickItem *field = item(name);
        QRectF from, to;
        QMetaObject::invokeMethod(field, "positionToRectangle", Q_RETURN_ARG(QRectF, from),
                                  Q_ARG(int, character));
        QMetaObject::invokeMethod(field, "positionToRectangle", Q_RETURN_ARG(QRectF, to),
                                  Q_ARG(int, character + 1));
        return field->mapToScene({ (from.x() + to.x()) / 2 - 1, from.center().y() }).toPoint();
    }
    void tap(QPoint at)
    {
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
        QTest::qWait(10);
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
        QTest::qWait(40);
    }
    void press(QPoint at) { QTest::touchEvent(m_view.get(), m_device).press(0, at); }
    void move(QPoint at) { QTest::touchEvent(m_view.get(), m_device).move(0, at); }
    void lift(QPoint at) { QTest::touchEvent(m_view.get(), m_device).release(0, at); }
    QString selected(const char *name) const
    {
        return item(name)->property("selectedText").toString();
    }

    QStringList m_seen;
    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<TextTaps> m_taps;
    CountingMenu m_menu;
    QQuickItem *m_page = nullptr;
    PlatformScroller *m_scroller = nullptr;
};

void TextTapsTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    QQmlComponent component(m_view->engine());
    component.setData(kPage, QUrl("texttapstest.qml"));
    m_page = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_page, qPrintable(component.errorString()));
    m_page->setParent(m_view.get());
    m_page->setParentItem(m_view->contentItem());
    m_scroller = new PlatformScroller(m_view->contentItem());
    m_scroller->setPhysics(PlatformScroller::Bouncing);
    m_scroller->setPressThrough(true);
    m_scroller->setTarget(m_page->property("list").value<QQuickItem *>());
    m_view->show();
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    m_menu = CountingMenu();
    m_taps = std::make_unique<TextTaps>(&m_menu);
}

void TextTapsTest::cleanup()
{
    m_taps.reset();
    m_view.reset();
    QTest::qWait(310); // no tap of the next test belongs to one of this
}

void TextTapsTest::word_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("position");
    QTest::addColumn<int>("character");
    QTest::addColumn<TextRange>("range");

    const QString words = "two  words, here";
    QTest::newRow("start") << words << 0 << 0 << TextRange { 0, 3 };
    QTest::newRow("last letter, right half") << words << 3 << 2 << TextRange { 0, 3 };
    QTest::newRow("second word") << words << 7 << 7 << TextRange { 5, 10 };
    QTest::newRow("comma") << words << 10 << 10 << TextRange { 10, 11 };
    // the word before, up to where the finger was
    QTest::newRow("space, left half") << words << 3 << 3 << TextRange { 0, 3 };
    QTest::newRow("space, right half") << words << 4 << 3 << TextRange { 0, 4 };
    QTest::newRow("second space") << words << 5 << 4 << TextRange { 0, 5 };
    QTest::newRow("behind the end") << words << 16 << 16 << TextRange { 16, 16 };
    QTest::newRow("spaces first") << QString("   two") << 0 << 0 << TextRange { 0, 3 };
    // no word before: up to the end of the next
    QTest::newRow("spaces first, second") << QString("   two") << 1 << 1 << TextRange { 1, 6 };
    QTest::newRow("only spaces") << QString("   ") << 1 << 1 << TextRange { 1, 1 };
    QTest::newRow("empty") << QString() << 0 << 0 << TextRange { 0, 0 };
    QTest::newRow("apostrophe") << QString("don't") << 2 << 1 << TextRange { 0, 5 };
    QTest::newRow("umlaut") << QString::fromUtf8("schöne Grüße") << 9 << 9
                            << TextRange { 7, 12 };
}

void TextTapsTest::word()
{
    QFETCH(QString, text);
    QFETCH(int, position);
    QFETCH(int, character);
    QFETCH(TextRange, range);
    const TextRange found = wordAt(text, position, character);
    QVERIFY2(found == range, qPrintable(QString("%1 to %2").arg(found.start).arg(found.end)));
}

void TextTapsTest::paragraph()
{
    const QString text = "first\nsecond\n\nend";
    QVERIFY(paragraphAt(text, 0) == (TextRange { 0, 6 }));
    QVERIFY(paragraphAt(text, 5) == (TextRange { 0, 6 }));
    QVERIFY(paragraphAt(text, 6) == (TextRange { 6, 13 }));
    QVERIFY(paragraphAt(text, 13) == (TextRange { 13, 14 }));
    QVERIFY(paragraphAt(text, 17) == (TextRange { 14, 17 }));
    QVERIFY(paragraphAt({}, 0) == (TextRange { 0, 0 }));
    // as QTextDocument has it
    QVERIFY(paragraphAt(QString("a%1b").arg(QChar(QChar::ParagraphSeparator)), 0) == (TextRange { 0, 2 }));
}

void TextTapsTest::twoTaps_data()
{
    QTest::addColumn<bool>("focused");
    QTest::newRow("field with the focus") << true;
    QTest::newRow("field without") << false;
}

void TextTapsTest::twoTaps()
{
    QFETCH(bool, focused);
    if (focused)
        item("a")->forceActiveFocus();
    tap(at("a", 7));
    QCOMPARE(selected("a"), QString());
    // with the second touch, not its end
    QTest::touchEvent(m_view.get(), m_device).press(0, at("a", 7));
    QTRY_COMPARE_WITH_TIMEOUT(selected("a"), "plain", 200);
    QTest::touchEvent(m_view.get(), m_device).release(0, at("a", 7));
    QTest::qWait(50);
    QCOMPARE(selected("a"), "plain");
    QVERIFY(item("a")->hasActiveFocus());
    QTRY_VERIFY(m_menu.open);
    QCOMPARE(m_menu.shows, 1);
}

void TextTapsTest::threeTaps()
{
    for (int i = 0; i < 3; ++i)
        tap(at("a", 7));
    QCOMPARE(selected("a"), "some plain words");
    QTRY_VERIFY(m_menu.open);
}

void TextTapsTest::threeTapsInAPage()
{
    for (int i = 0; i < 2; ++i)
        tap(at("page", 20));
    QCOMPARE(selected("page"), "second");
    tap(at("page", 20));
    QCOMPARE(item("page")->property("selectionStart").toInt(), 15);
    QCOMPARE(item("page")->property("selectionEnd").toInt(), 36);
}

// iOS keeps what the third selected
void TextTapsTest::moreTaps()
{
    for (int i = 0; i < 5; ++i)
        tap(at("a", 7));
    QCOMPARE(selected("a"), "some plain words");
}

// Long enough for the field to get the press before the lift. The selection is there from the
// second touch on and is not taken away in between.
void TextTapsTest::heldTaps()
{
    connect(item("a"), SIGNAL(selectedTextChanged()), this, SLOT(noteSelection()));
    const auto hold = [this] {
        QTest::touchEvent(m_view.get(), m_device).press(0, at("a", 7));
        QTest::qWait(150);
        QTest::touchEvent(m_view.get(), m_device).release(0, at("a", 7));
        QTest::qWait(40);
    };
    m_seen.clear();
    hold();
    hold();
    QCOMPARE(m_seen, QStringList { "plain" });
    hold();
    QCOMPARE(selected("a"), "some plain words");
}

// a field of Qt Quick Controls, which gives its text the press only as the finger lifts
void TextTapsTest::inAControl()
{
    const QPoint place = at("control", 7);
    tap(place);
    tap(place);
    QTRY_VERIFY(m_menu.open);
    QCOMPARE(selected("control"), "plain");
    tap(place);
    QTest::qWait(150);
    QCOMPARE(selected("control"), "some plain words");
}

void TextTapsTest::unsteadyFinger_data()
{
    QTest::addColumn<int>("duration");
    QTest::addColumn<bool>("inAList");
    for (bool list : { true, false }) {
        const char *where = list ? "in a list" : "on its own";
        QTest::addRow("quick, %s", where) << 40 << list;
        QTest::addRow("slow, %s", where) << 160 << list; // the field has the press before the moves
    }
}

// a real one moves by a point or two in every tap
void TextTapsTest::unsteadyFinger()
{
    QFETCH(int, duration);
    QFETCH(bool, inAList);
    if (!inAList)
        delete m_scroller;
    const QPoint place = at("a", 7);
    for (int taps = 0; taps < 2; ++taps) {
        QTest::touchEvent(m_view.get(), m_device).press(0, place);
        for (int i = 1; i <= 4; ++i) {
            QTest::qWait(duration / 4);
            QTest::touchEvent(m_view.get(), m_device).move(0, place + QPoint(i % 3, i % 2));
        }
        QTest::touchEvent(m_view.get(), m_device).release(0, place + QPoint(1, 0));
        QTest::qWait(60);
    }
    QCOMPARE(selected("a"), "plain");
    QTRY_VERIFY(m_menu.open);
}

void TextTapsTest::spaceUnderTheFinger()
{
    const QPoint right = at("a", 4) + QPoint(2, 0); // the right half of the space
    tap(right);
    tap(right);
    QCOMPARE(selected("a"), "some ");
}

// a selection must not tell where a word ends
void TextTapsTest::hiddenText()
{
    QQuickItem *field = item("password");
    for (int character : { 0, 3, 5 }) {
        tap(at("password", character));
        tap(at("password", character));
        QCOMPARE(field->property("selectionStart").toInt(), 0);
        QCOMPARE(field->property("selectionEnd").toInt(), 9);
        QTest::qWait(310);
    }
    QCOMPARE(m_menu.shows, 0); // as there
}

void TextTapsTest::fieldWithoutSelection()
{
    tap(at("unselectable", 2));
    tap(at("unselectable", 2));
    QCOMPARE(selected("unselectable"), QString());
    QTest::qWait(150);
    QVERIFY(!m_menu.open);
}

void TextTapsTest::behindTheEnd()
{
    for (int i = 0; i < 2; ++i)
        tap(item("a")->mapToScene({ 350, 10 }).toPoint());
    QCOMPARE(selected("a"), QString());
    QCOMPARE(item("a")->property("cursorPosition").toInt(), 16);
}

void TextTapsTest::tooSlow()
{
    tap(at("a", 7));
    QTest::qWait(320);
    tap(at("a", 7));
    QCOMPARE(selected("a"), QString());
}

void TextTapsTest::tooFarApart()
{
    tap(at("a", 1));
    tap(at("a", 1) + QPoint(105, 0));
    QCOMPARE(selected("a"), QString());
    tap(at("a", 1) + QPoint(105, 0)); // the second of a new row
    QVERIFY(!selected("a").isEmpty());
}

void TextTapsTest::twoFields()
{
    tap(at("a", 1));
    tap(at("b", 1));
    QCOMPARE(selected("a") + selected("b"), QString());
    tap(at("b", 1));
    QCOMPARE(selected("b"), "other");
}

// a drag that begins on the field is no tap
void TextTapsTest::scrolledInBetween()
{
    QPoint finger = at("page", 20);
    QTest::touchEvent(m_view.get(), m_device).press(0, finger);
    for (int i = 0; i < 5; ++i) {
        QTest::qWait(8);
        finger -= QPoint(0, 10);
        QTest::touchEvent(m_view.get(), m_device).move(0, finger);
    }
    QTest::qWait(60);
    QTest::touchEvent(m_view.get(), m_device).release(0, finger);
    QTRY_VERIFY(!m_scroller->scrolling());
    tap(finger);
    QCOMPARE(selected("page"), QString());
}

void TextTapsTest::draggedSideways_data()
{
    QTest::addColumn<bool>("inAList");
    QTest::newRow("in a list") << true;
    QTest::newRow("on its own") << false;
}

// not in the list's direction, so the list does not take it
void TextTapsTest::draggedSideways()
{
    QFETCH(bool, inAList);
    if (!inAList)
        delete m_scroller;
    item("a")->forceActiveFocus();
    const QPoint start = at("a", 1);
    QTest::touchEvent(m_view.get(), m_device).press(0, start);
    QTest::qWait(150);
    QTest::touchEvent(m_view.get(), m_device).move(0, start + QPoint(30, 0));
    QTest::touchEvent(m_view.get(), m_device).release(0, start + QPoint(30, 0));
    QTest::qWait(20);
    tap(start);
    QCOMPARE(selected("a"), QString());
}

// the first tap only stops the list
void TextTapsTest::whileTheListRolls()
{
    QPoint finger(300, 560);
    QTest::touchEvent(m_view.get(), m_device).press(0, finger);
    for (int i = 0; i < 6; ++i) {
        QTest::qWait(8);
        finger -= QPoint(0, 6);
        QTest::touchEvent(m_view.get(), m_device).move(0, finger);
    }
    QTest::touchEvent(m_view.get(), m_device).release(0, finger);
    QVERIFY(m_scroller->scrolling());
    QTest::qWait(30);
    QVERIFY(m_scroller->scrolling());
    tap(at("page", 20));
    QVERIFY(!m_scroller->scrolling());
    QVERIFY(!item("page")->hasActiveFocus());
    tap(at("page", 20));
    QCOMPARE(selected("page"), QString());
    tap(at("page", 20));
    QCOMPARE(selected("page"), "second");
}

// Qt's own, and its menu does not open
void TextTapsTest::mouse()
{
    QQuickItem *field = item("a");
    field->forceActiveFocus();
    const QPointF place = at("a", 7);
    for (int i = 0; i < 2; ++i) { // QTest's own clicks are too far apart in time
        for (QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease }) {
            const bool press = type == QEvent::MouseButtonPress;
            QMouseEvent event(type, field->mapFromScene(place), place, place, Qt::LeftButton,
                              press ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            event.setTimestamp(1000 + 50 * i + (press ? 0 : 10));
            QCoreApplication::sendEvent(field, &event);
        }
    }
    QTest::qWait(150);
    QCOMPARE(selected("a"), QString());
    QVERIFY(!m_menu.open);
    QTest::mouseDClick(m_view.get(), Qt::LeftButton, {}, at("a", 7));
    QTest::qWait(150);
    QCOMPARE(selected("a"), "plain");
    QVERIFY(!m_menu.open);
}

void TextTapsTest::typedAfterwards()
{
    tap(at("a", 7));
    tap(at("a", 7));
    QTRY_VERIFY(m_menu.open);
    QTest::keyClick(m_view.get(), Qt::Key_X);
    QCOMPARE(item("a")->property("text").toString(), "some x words");
    QVERIFY(!m_menu.open);
}

// before the menu is there
void TextTapsTest::typedAtOnce()
{
    tap(at("a", 7));
    tap(at("a", 7));
    QTest::keyClick(m_view.get(), Qt::Key_X);
    QTest::qWait(150);
    QVERIFY(!m_menu.open);
}

// the first tap opened Qt's menu, where the cursor stood already, and Qt closes it at the second
void TextTapsTest::menuClosedByTheSecondTap()
{
    tap(at("a", 7));
    m_menu.open = true;
    tap(at("a", 7));
    m_menu.open = false;
    QCOMPARE(selected("a"), "plain");
    QTRY_VERIFY(m_menu.open);
}

// A field with Qt::ImhNoEditMenu asks for no menu of Qt's: an app that shows its own (the
// system's through TextEditMenu, or one drawn by its style) must not see it replaced. The taps
// still select as before.
void TextTapsTest::noMenuForAFieldWithoutIt_data()
{
    QTest::addColumn<bool>("longPress");
    QTest::newRow("two taps") << false;
    QTest::newRow("long press") << true;
}

void TextTapsTest::noMenuForAFieldWithoutIt()
{
    QFETCH(bool, longPress);
    // a long press selects a word in a read-only field only (longPressGivesACaret)
    const char *name = longPress ? "readonly" : "a";
    QVERIFY(item(name)->setProperty("inputMethodHints", int(Qt::ImhNoEditMenu)));
    const QPoint place = at(name, 7);
    if (longPress) {
        press(place);
        QTRY_COMPARE(selected(name), "plain");
        lift(place);
    } else {
        tap(place);
        tap(place);
        QTRY_COMPARE(selected(name), "plain");
    }
    QTest::qWait(300); // the menu would open 100 ms after the selection
    QCOMPARE(selected(name), "plain");
    QCOMPARE(m_menu.shows, 0);
}

// in a read-only field without the focus, as in a UITextView that is not editable: the word,
// while the finger is still down, and the menu when it lifts
void TextTapsTest::longPress()
{
    const QPoint place = at("readonly", 7);
    QElapsedTimer since;
    since.start();
    press(place);
    while (selected("readonly").isEmpty() && since.elapsed() < 1000)
        QTest::qWait(5);
    QCOMPARE(selected("readonly"), "plain");
    // from the touch, though the scroller held the press back for 100 ms
    const qint64 took = since.elapsed();
    QVERIFY2(took >= 480 && took < 580, qPrintable(QString::number(took)));
    QVERIFY(item("readonly")->hasActiveFocus());
    QTest::qWait(150);
    QVERIFY(!m_menu.open);
    lift(place);
    QTRY_VERIFY(m_menu.open);
    QCOMPARE(selected("readonly"), "plain");
    // no tap of a row
    tap(place);
    QTest::qWait(50);
    QVERIFY(selected("readonly") != "some plain words");
}

// an editable field of Qt Quick Controls: the caret at the finger, as in a UITextField
void TextTapsTest::longPressInAControl()
{
    QQuickItem *control = item("control");
    const QPoint place = at("control", 7);
    press(place);
    QTRY_VERIFY(control->hasActiveFocus());
    QTest::qWait(600);
    QCOMPARE(selected("control"), QString());
    const int caret = control->property("cursorPosition").toInt();
    QVERIFY2(caret == 7 || caret == 8, qPrintable(QString::number(caret)));
    lift(place);
    QTest::qWait(150);
    QCOMPARE(selected("control"), QString());
}

// in a read-only field, word by word
void TextTapsTest::longPressSlides()
{
    press(at("readonly", 7));
    QTRY_COMPARE(selected("readonly"), "plain");
    move(at("readonly", 13));
    QCOMPARE(selected("readonly"), "plain words");
    move(at("readonly", 1));
    QCOMPARE(selected("readonly"), "some plain");
    move(at("readonly", 7));
    QCOMPARE(selected("readonly"), "plain");
    move(at("readonly", 1));
    move(at("readonly", 1) + QPoint(0, 200)); // nor does the list take the finger
    QVERIFY(!m_scroller->scrolling());
    lift(at("readonly", 1) + QPoint(0, 200));
    QCOMPARE(selected("readonly"), "some plain");
    QTRY_VERIFY(m_menu.open);
}

// Qt's plugin moves the cursor there
void TextTapsTest::longPressWithFocus()
{
    item("a")->forceActiveFocus();
    press(at("a", 7));
    QTest::qWait(650);
    QCOMPARE(selected("a"), QString());
    lift(at("a", 7));
}

void TextTapsTest::longPressTooShort()
{
    press(at("a", 7));
    QTest::qWait(350);
    lift(at("a", 7));
    QTest::qWait(300);
    QCOMPARE(selected("a"), QString());
}

// an editable password: a caret, as in any editable field; nothing is selected
void TextTapsTest::longPressInAHiddenText()
{
    QQuickItem *password = item("password");
    press(at("password", 1));
    QTRY_VERIFY(password->hasActiveFocus());
    QTest::qWait(600);
    move(at("password", 7));
    QCOMPARE(selected("password"), QString());
    lift(at("password", 7));
    QTest::qWait(150);
    QCOMPARE(selected("password"), QString());
    QVERIFY(!m_menu.open);
}

void TextTapsTest::longPressBehindTheEnd()
{
    const QPoint place = item("a")->mapToScene({ 350, 10 }).toPoint();
    press(place);
    QTRY_VERIFY(item("a")->hasActiveFocus());
    lift(place);
    QTest::qWait(150);
    QCOMPARE(selected("a"), QString());
    QVERIFY(!m_menu.open);
}

void TextTapsTest::longPressBecomesADrag()
{
    QPoint finger = at("page", 20);
    press(finger);
    QTest::qWait(150); // the field has the press
    for (int i = 0; i < 5; ++i) {
        QTest::qWait(8);
        finger -= QPoint(0, 10);
        move(finger);
    }
    QVERIFY(m_scroller->scrolling());
    QTest::qWait(500);
    QCOMPARE(selected("page"), QString());
    QVERIFY(m_scroller->scrolling());
    QVERIFY(!item("page")->keepMouseGrab());
    lift(finger);
}

void TextTapsTest::longPressSlidesTooEarly()
{
    press(at("a", 1));
    QTest::qWait(200);
    move(at("a", 7)); // beside the list's direction
    QTest::qWait(500);
    QCOMPARE(selected("a"), QString());
    lift(at("a", 7));
}

// by the system, before and after the word is selected
void TextTapsTest::longPressTakenAway()
{
    const auto cancel = [this] {
        QTouchEvent event(QEvent::TouchCancel, m_device);
        QCoreApplication::sendEvent(m_view.get(), &event);
    };
    press(at("a", 7));
    QTest::qWait(200);
    cancel();
    QTest::qWait(500);
    QCOMPARE(selected("a"), QString());
    lift(at("a", 7));
    QTest::qWait(310);

    press(at("readonly", 1));
    QTRY_COMPARE(selected("readonly"), "some");
    QVERIFY(item("readonly")->keepMouseGrab() && item("readonly")->keepTouchGrab());
    cancel();
    QVERIFY(!item("readonly")->keepMouseGrab() && !item("readonly")->keepTouchGrab());
    QCOMPARE(selected("readonly"), "some");
    QTRY_VERIFY(m_menu.open);
    lift(at("readonly", 1));
}

// at the edge of a word, in a read-only field
void TextTapsTest::longPressTrembles()
{
    const QPoint place = at("readonly", 5);
    const QPoint beside = place - QPoint(12, 0); // the space or the word before
    press(place);
    QTRY_COMPARE(selected("readonly"), "plain");
    move(beside);
    QCOMPARE(selected("readonly"), "plain");
    lift(beside);
    QTRY_VERIFY(m_menu.open);
    QCOMPARE(selected("readonly"), "plain");
}

// In an editable field a long press gives the caret at the finger and the focus, as in a
// UITextField or an editable UITextView; it selects no word
void TextTapsTest::longPressGivesACaret()
{
    QQuickItem *a = item("a");
    press(at("a", 7));
    QTRY_VERIFY(a->hasActiveFocus());
    QTest::qWait(600);
    QCOMPARE(selected("a"), QString());
    const int caret = a->property("cursorPosition").toInt();
    QVERIFY2(caret == 7 || caret == 8, qPrintable(QString::number(caret)));
    QVERIFY(a->keepTouchGrab()); // the list does not take the finger
    lift(at("a", 7));
    QTest::qWait(150);
    QCOMPARE(selected("a"), QString());
    QVERIFY(!a->keepTouchGrab());
}

// sliding on, the caret follows the finger character by character (the loupe's phase)
void TextTapsTest::longPressCaretSlides()
{
    QQuickItem *a = item("a");
    press(at("a", 7));
    QTRY_VERIFY(a->hasActiveFocus());
    QTest::qWait(600);
    const auto caret = [a] { return a->property("cursorPosition").toInt(); };
    move(at("a", 12));
    QVERIFY2(caret() == 12 || caret() == 13, qPrintable(QString::number(caret())));
    move(at("a", 13));
    QVERIFY2(caret() == 13 || caret() == 14, qPrintable(QString::number(caret())));
    move(at("a", 2));
    QVERIFY2(caret() == 2 || caret() == 3, qPrintable(QString::number(caret())));
    QCOMPARE(selected("a"), QString());
    lift(at("a", 2));
    QTest::qWait(150);
    QCOMPARE(selected("a"), QString());
}

// The case that lost text: another field has the focus, a long press in this one, and a letter
// typed then went over the word that the long press had selected
void TextTapsTest::longPressWithAnotherFieldFocused()
{
    QQuickItem *a = item("a");
    item("b")->forceActiveFocus();
    QVERIFY(item("b")->hasActiveFocus());
    const QString before = a->property("text").toString();
    press(at("a", 7));
    QTRY_VERIFY(a->hasActiveFocus());
    QTest::qWait(600);
    lift(at("a", 7));
    QTest::qWait(150);
    QTest::keyClick(m_view.get(), Qt::Key_X, Qt::NoModifier);
    const QString after = a->property("text").toString();
    QCOMPARE(after.size(), before.size() + 1);
    QCOMPARE(QString(after).remove(after.indexOf(u'x'), 1), before);
}

// A field whose style draws its own selection controls (Qt::ImhNoTextHandles) gets nothing from
// a long press here: no focus taken, no selection, no caret moved, the finger left to the style
void TextTapsTest::longPressLeftToOwnHandles()
{
    QQuickItem *readonly = item("readonly");
    QVERIFY(readonly->setProperty("inputMethodHints",
                                  int(Qt::ImhNoTextHandles | Qt::ImhNoEditMenu)));
    press(at("readonly", 7));
    QTest::qWait(650);
    QCOMPARE(selected("readonly"), QString());
    QVERIFY(!readonly->keepTouchGrab());
    lift(at("readonly", 7));
    QTest::qWait(150);
    QCOMPARE(selected("readonly"), QString());
    QCOMPARE(m_menu.shows, 0);
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::TextTapsTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "texttapstest.moc"
