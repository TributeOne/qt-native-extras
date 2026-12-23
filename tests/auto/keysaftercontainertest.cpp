// SPDX-License-Identifier: BSD-3-Clause
// What is done about the system's first responder once a container has left the screen
// (src/dialogs/keysaftercontainer_p.h): the rule only; the looking and the doing are iOS's.
#include "keysaftercontainer_p.h"

#include <QtTest/QtTest>

using NativeExtras::isQtTextResponderName;
using NativeExtras::KeysAfterContainer;
using NativeExtras::keysAfterContainer;
using NativeExtras::takesText;

class KeysAfterContainerTest : public QObject
{
    Q_OBJECT

private slots:
    void another_first_responder_is_left_alone();
    void a_text_responder_of_qt_under_a_field_is_handed_to_qt();
    void a_text_responder_of_qt_without_a_field_is_resigned();
    void nothing_is_resigned_before_qts_focus_has_arrived();
    void qts_text_responders_are_told_by_their_class_names();
    void text_to_edit_and_text_only_to_select_both_take_text();
};

// the system's own text view, a view of Qt, or nobody: not the module's business
void KeysAfterContainerTest::another_first_responder_is_left_alone()
{
    for (const bool takes : { false, true }) {
        for (const bool settled : { false, true })
            QCOMPARE(keysAfterContainer(false, takes, settled), KeysAfterContainer::Leave);
    }
}

// Qt's focus object takes text: Qt is asked to look again, which makes the responder it
// uses now the first one, whichever of its responders the system put back; a focus object
// that takes text is there, so there is nothing to wait for
void KeysAfterContainerTest::a_text_responder_of_qt_under_a_field_is_handed_to_qt()
{
    QCOMPARE(keysAfterContainer(true, true, true), KeysAfterContainer::AskQt);
    QCOMPARE(keysAfterContainer(true, true, false), KeysAfterContainer::AskQt);
}

// nothing in Qt takes text: the responder the system put back serves nobody, and Qt will
// never take the keyboard down that stands for it
void KeysAfterContainerTest::a_text_responder_of_qt_without_a_field_is_resigned()
{
    QCOMPARE(keysAfterContainer(true, false, true), KeysAfterContainer::Resign);
}

// while Qt's focus is on its way back to the window below nothing takes text yet: the
// keyboard must not go down only to come up again with the field
void KeysAfterContainerTest::nothing_is_resigned_before_qts_focus_has_arrived()
{
    QCOMPARE(keysAfterContainer(true, false, false), KeysAfterContainer::Leave);
}

void KeysAfterContainerTest::qts_text_responders_are_told_by_their_class_names()
{
    QVERIFY(isQtTextResponderName("QIOSTextResponder"));
    QVERIFY(isQtTextResponderName("QIOSTextInputResponder"));
    // Qt's views, the system's text views, and names that only contain the prefix
    QVERIFY(!isQtTextResponderName("QUIView"));
    QVERIFY(!isQtTextResponderName("QUIMetalView"));
    QVERIFY(!isQtTextResponderName("QIOSViewController"));
    QVERIFY(!isQtTextResponderName("QIOSDesktopManagerView"));
    QVERIFY(!isQtTextResponderName("UITextField"));
    QVERIFY(!isQtTextResponderName("MyQIOSTextResponder"));
    QVERIFY(!isQtTextResponderName("QIOSTex"));
    QVERIFY(!isQtTextResponderName(""));
}

void KeysAfterContainerTest::text_to_edit_and_text_only_to_select_both_take_text()
{
    QVERIFY(takesText(true, false));
    QVERIFY(takesText(false, true));
    QVERIFY(takesText(true, true));
    QVERIFY(!takesText(false, false));
}

QTEST_APPLESS_MAIN(KeysAfterContainerTest)
#include "keysaftercontainertest.moc"
