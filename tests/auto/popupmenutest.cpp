// SPDX-License-Identifier: BSD-3-Clause
// PopupMenu with a Menu of Qt Quick Controls in a window of the offscreen platform, which has no
// native menus: there Qt opens a menu with popupType Popup.Native as an ordinary one. What
// PopupMenu gives its own system menu (iOS) and what it does with the user's choice is tested
// against a recording backend. The NSMenu and the UIMenu themselves are tested by hand
// (tests/manual/menus.md).
#include "popupmenu.h"
#include "testplatformmenus.h"
#include "testpopupmenubackend.h"

#include <QOperatingSystemVersion>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace NativeExtras;

class PopupMenuTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void activeBackend_data();
    void activeBackend();
    void opensBelowTheItem();
    void popupTypeFollowsTheBackend();
    void entriesFilledBeforeShowing();
    void withoutMenu();

    void nativeReadsTheMenu();
    void choosingTriggersTheEntry_data();
    void choosingTriggersTheEntry();
    void choosingAfterTheEntryWentAway();
    void dismissedWithoutChoice();
    void popupWhileOpen();
    void withoutItemAtTheMenusParent();
    void destroyedWhileOpen();
    void closeTheSystemsMenu();
    void closeDropsALateChoice();
    void closeWithNothingOpen();
    void closeFromAboutToHide();
    void closeTheQtQuickMenu();

    void qtNativeLeavesOutHiddenItems();
    void qtNativeHidesInAboutToShow();
    void qtNativeThenQtQuick();
    void qtNativeClose();

private:
    PopupMenu *popupMenu() const { return m_root->findChild<PopupMenu *>(); }
    QObject *menu() const { return popupMenu()->menu(); }
    QQuickItem *button() const { return m_root->findChild<QQuickItem *>("button"); }
    bool menuOpened() const { return menu()->property("opened").toBool(); }
    QString log() const { return menu()->property("log").toString(); }
    // a scene of its own in m_view, for the tests of Qt's native menu
    QQuickItem *loadScene(const char *scene);
    // opens the PopupMenu of the scene with the Native backend through `theme`, closes it
    // again and gives what the native menu showed
    QStringList openNatively(TestMenuTheme &theme);
    // the id of the entry with `text` in what the backend was given, -1 without one
    static int idOf(const QList<PopupMenuBackend::Entry> &entries, const QString &text);
    void closeMenu();

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_root = nullptr;
};

static const char *s_scene = R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Menus

Item {
    width: 400
    height: 600

    Button {
        objectName: "button"
        x: 40; y: 100; width: 120; height: 40
    }

    PopupMenu {
        id: popupMenu

        menu: Menu {
            id: menu

            property int shows: 0
            // what happened, in order
            property string log
            // closes the PopupMenu once more from aboutToHide
            property bool closesInAboutToHide: false

            onAboutToShow: {
                shows++;
                late.text = "Shown " + shows;
                log += "aboutToShow;";
            }
            onAboutToHide: {
                log += "aboutToHide;";
                if (closesInAboutToHide)
                    popupMenu.close();
            }
            onClosed: log += "closed;"

            MenuItem {
                text: "Edit"
                icon.name: "pencil"
                onTriggered: menu.log += "Edit;"
            }
            MenuItem {
                id: late

                onTriggered: menu.log += text + ";"
            }
            MenuItem {
                text: "Keep"
                checkable: true
                checked: true
                onTriggered: menu.log += "Keep " + checked + ";"
            }
            MenuSeparator {}
            MenuItem {
                text: "Off"
                enabled: false
                onTriggered: menu.log += "Off;"
            }
            MenuItem {
                text: "Hidden"
                visible: false
            }
            Menu {
                title: "More"

                MenuItem {
                    text: "Inner"
                    onTriggered: menu.log += "Inner;"
                }
                MenuItem {
                    text: "Inner hidden"
                    visible: false
                }
            }
            MenuItem {
                text: "Delete"
                PopupMenu.destructive: true
                onTriggered: menu.log += "Delete;"
            }
            MenuItem {
                action: Action {
                    text: "Act"
                    onTriggered: menu.log += "Action;"
                }
                onTriggered: menu.log += "Act;"
            }
        }
    }
}
)";

void PopupMenuTest::initTestCase()
{
    QQuickStyle::setStyle(QStringLiteral("Basic"));
}

void PopupMenuTest::init()
{
    m_view = std::make_unique<QQuickView>();
    QQmlComponent component(m_view->engine());
    component.setData(s_scene, QUrl(QStringLiteral("menu.qml")));
    m_root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_root, qPrintable(component.errorString()));
    m_view->setContent(QUrl(QStringLiteral("menu.qml")), &component, m_root);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    QVERIFY(popupMenu() && menu() && button());
}

void PopupMenuTest::cleanup()
{
    m_view.reset();
    m_root = nullptr;
}

void PopupMenuTest::closeMenu()
{
    QMetaObject::invokeMethod(menu(), "close");
    QTRY_VERIFY(!menu()->property("visible").toBool());
}

void PopupMenuTest::activeBackend_data()
{
    QTest::addColumn<PopupMenu::Backend>("asked");
    QTest::addColumn<PopupMenu::Backend>("active");
    const PopupMenu::Backend native =
            PopupMenu::nativeAvailable() ? PopupMenu::Native : PopupMenu::QtQuick;
    QTest::newRow("Automatic") << PopupMenu::Automatic << native;
    QTest::newRow("Native") << PopupMenu::Native << native;
    QTest::newRow("QtQuick") << PopupMenu::QtQuick << PopupMenu::QtQuick;
}

void PopupMenuTest::activeBackend()
{
    QFETCH(PopupMenu::Backend, asked);
    QFETCH(PopupMenu::Backend, active);
#if defined(Q_OS_MACOS)
    QVERIFY(PopupMenu::nativeAvailable());
#elif defined(Q_OS_IOS)
    // the menu opens through UIControl.performPrimaryAction
    QCOMPARE(PopupMenu::nativeAvailable(),
             QOperatingSystemVersion::current()
                     >= QOperatingSystemVersion(QOperatingSystemVersion::IOS, 17, 4));
#else
    QVERIFY(!PopupMenu::nativeAvailable());
#endif
    QSignalSpy changed(popupMenu(), &PopupMenu::activeBackendChanged);
    const PopupMenu::Backend before = popupMenu()->activeBackend();
    popupMenu()->setBackend(asked);
    QCOMPARE(popupMenu()->activeBackend(), active);
    QCOMPARE(changed.size(), before == active ? 0 : 1);
}

// as Menu.popup(button, 0, button.height)
void PopupMenuTest::opensBelowTheItem()
{
    popupMenu()->setBackend(PopupMenu::QtQuick);
    popupMenu()->popup(button());
    QTRY_VERIFY(menuOpened());
    auto *menuItem = menu()->property("contentItem").value<QQuickItem *>();
    QVERIFY(menuItem);
    const QPointF top = menuItem->mapToScene({ 0, 0 });
    const QPointF below = button()->mapToScene({ 0, button()->height() });
    QVERIFY2(qAbs(top.x() - below.x()) < 20 && qAbs(top.y() - below.y()) < 20,
             qPrintable(QStringLiteral("menu at %1,%2, button's bottom at %3,%4")
                                .arg(top.x())
                                .arg(top.y())
                                .arg(below.x())
                                .arg(below.y())));
}

// Native asks Qt for Popup.Native; QtQuick gives the menu back the type it had
void PopupMenuTest::popupTypeFollowsTheBackend()
{
    const int before = menu()->property("popupType").toInt();
    QCOMPARE(before, 0); // Popup.Item in the Basic style
    popupMenu()->setBackend(PopupMenu::Native);
    popupMenu()->popup(button());
    QTRY_VERIFY(menuOpened());
    QCOMPARE(menu()->property("popupType").toInt(), PopupMenu::nativeAvailable() ? 2 : before);
    closeMenu();
    popupMenu()->setBackend(PopupMenu::QtQuick);
    popupMenu()->popup(button());
    QTRY_VERIFY(menuOpened());
    QCOMPARE(menu()->property("popupType").toInt(), before);
}

// the Menu's aboutToShow comes first, at every opening
void PopupMenuTest::entriesFilledBeforeShowing()
{
    popupMenu()->setBackend(PopupMenu::QtQuick);
    for (int shows = 1; shows <= 2; ++shows) {
        popupMenu()->popup(button());
        QTRY_VERIFY(menuOpened());
        QCOMPARE(menu()->property("shows").toInt(), shows);
        QQuickItem *late = nullptr;
        QMetaObject::invokeMethod(menu(), "itemAt", Q_RETURN_ARG(QQuickItem *, late),
                                  Q_ARG(int, 1));
        QVERIFY(late);
        QCOMPARE(late->property("text").toString(), QStringLiteral("Shown %1").arg(shows));
        closeMenu();
    }
}

void PopupMenuTest::withoutMenu()
{
    popupMenu()->setMenu(nullptr);
    QTest::ignoreMessage(QtWarningMsg, "PopupMenu: no menu of a QML engine, nothing to open");
    popupMenu()->popup(button());
}

int PopupMenuTest::idOf(const QList<PopupMenuBackend::Entry> &entries, const QString &text)
{
    for (const PopupMenuBackend::Entry &entry : entries) {
        if (entry.kind == PopupMenuBackend::Entry::Item && entry.text == text)
            return entry.id;
        if (const int id = idOf(entry.entries, text); id >= 0)
            return id;
    }
    return -1;
}

// The system's menu gets the entries as the Menu has them after its aboutToShow, without the
// hidden ones; the Menu of Qt Quick Controls stays closed
void PopupMenuTest::nativeReadsTheMenu()
{
    using Entry = PopupMenuBackend::Entry;
    // why PopupMenu cannot go by `visible`: no entry of a closed Menu is
    QQuickItem *edit = nullptr;
    QMetaObject::invokeMethod(menu(), "itemAt", Q_RETURN_ARG(QQuickItem *, edit), Q_ARG(int, 0));
    QVERIFY(edit && !edit->isVisible());
    for (int shows = 1; shows <= 2; ++shows) {
        auto *backend = TestPopupMenuBackend::install(popupMenu());
        popupMenu()->popup(button());
        QCOMPARE(backend->shows, 1);
        QCOMPARE(log(), QStringLiteral("aboutToShow;"));
        QVERIFY(!menu()->property("visible").toBool());
        QCOMPARE(backend->shown.anchor, button());

        const QList<Entry> &entries = backend->shown.entries;
        QStringList texts;
        for (const Entry &entry : entries)
            texts.append(entry.kind == Entry::Separator ? QStringLiteral("-") : entry.text);
        QCOMPARE(texts,
                 QStringList({ "Edit", QStringLiteral("Shown %1").arg(shows), "Keep", "-", "Off",
                               "More", "Delete", "Act" }));
        QCOMPARE(entries.at(0).iconName, QStringLiteral("pencil"));
        QVERIFY(entries.at(0).enabled && !entries.at(0).checkable && !entries.at(0).destructive);
        QVERIFY(entries.at(2).checkable && entries.at(2).checked);
        QVERIFY(!entries.at(4).enabled);
        QCOMPARE(entries.at(5).kind, Entry::Submenu);
        QCOMPARE(entries.at(5).entries.size(), 1);
        QCOMPARE(entries.at(5).entries.at(0).text, QStringLiteral("Inner"));
        QVERIFY(entries.at(6).destructive);
        QVERIFY(entries.at(7).enabled);

        QList<int> ids;
        for (const QString &text : { "Edit", "Keep", "Off", "Inner", "Delete", "Act" })
            ids.append(idOf(entries, text));
        for (int id : ids)
            QVERIFY(id >= 0 && ids.count(id) == 1);

        backend->dismiss();
        menu()->setProperty("log", QString());
    }
}

// as Qt's own native menu does: a checkable entry toggles, then the MenuItem is clicked, and
// an Action's entry triggers the Action. The Menu's aboutToHide and closed follow.
void PopupMenuTest::choosingTriggersTheEntry_data()
{
    QTest::addColumn<QString>("entry");
    QTest::addColumn<QString>("expected");
    QTest::newRow("plain") << "Edit" << "Edit;";
    QTest::newRow("filled in aboutToShow") << "Shown 1" << "Shown 1;";
    QTest::newRow("checkable") << "Keep" << "Keep false;";
    QTest::newRow("in a submenu") << "Inner" << "Inner;";
    QTest::newRow("destructive") << "Delete" << "Delete;";
    QTest::newRow("action") << "Act" << "Action;Act;";
}

void PopupMenuTest::choosingTriggersTheEntry()
{
    QFETCH(QString, entry);
    QFETCH(QString, expected);
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    popupMenu()->popup(button());
    const int id = idOf(backend->shown.entries, entry);
    QVERIFY(id >= 0);
    backend->choose(id);
    QCOMPARE(log(), "aboutToShow;" + expected + "aboutToHide;closed;");
}

// an entry that was disabled or deleted while the menu was open does nothing
void PopupMenuTest::choosingAfterTheEntryWentAway()
{
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    popupMenu()->popup(button());
    QQuickItem *edit = nullptr;
    QMetaObject::invokeMethod(menu(), "itemAt", Q_RETURN_ARG(QQuickItem *, edit), Q_ARG(int, 0));
    QVERIFY(edit);
    edit->setEnabled(false);
    backend->choose(idOf(backend->shown.entries, "Edit"));
    QCOMPARE(log(), QStringLiteral("aboutToShow;aboutToHide;closed;"));

    backend = TestPopupMenuBackend::install(popupMenu());
    menu()->setProperty("log", QString());
    popupMenu()->popup(button());
    const int id = idOf(backend->shown.entries, "Delete");
    QQuickItem *remove = nullptr;
    QMetaObject::invokeMethod(menu(), "itemAt", Q_RETURN_ARG(QQuickItem *, remove), Q_ARG(int, 7));
    QVERIFY(remove);
    QCOMPARE(remove->property("text").toString(), QStringLiteral("Delete"));
    delete remove;
    backend->choose(id);
    QCOMPARE(log(), QStringLiteral("aboutToShow;aboutToHide;closed;"));
}

void PopupMenuTest::dismissedWithoutChoice()
{
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    popupMenu()->popup(button());
    backend->dismiss();
    QCOMPARE(log(), QStringLiteral("aboutToShow;aboutToHide;closed;"));
}

// the system's menu is open: a second popup() does nothing
void PopupMenuTest::popupWhileOpen()
{
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    popupMenu()->popup(button());
    auto *second = TestPopupMenuBackend::install(popupMenu());
    popupMenu()->popup(button());
    QCOMPARE(second->shows, 0);
    QCOMPARE(log(), QStringLiteral("aboutToShow;"));
    backend->dismiss();
    popupMenu()->popup(button());
    QCOMPARE(second->shows, 1);
    second->dismiss();
}

// without an item the system's menu opens at the Menu's parent, as Menu.popup() does where
// there is no mouse
void PopupMenuTest::withoutItemAtTheMenusParent()
{
    auto *parent = menu()->property("parent").value<QQuickItem *>();
    QVERIFY(parent);
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    popupMenu()->popup();
    QCOMPARE(backend->shows, 1);
    QCOMPARE(backend->shown.anchor, parent);
    backend->dismiss();
}

// the system's menu goes with the PopupMenu (and the Menu it holds)
void PopupMenuTest::destroyedWhileOpen()
{
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    const std::shared_ptr<int> hides = backend->hides;
    popupMenu()->popup(button());
    QCOMPARE(*hides, 0);
    delete popupMenu();
    QCOMPARE(*hides, 1);
}

QQuickItem *PopupMenuTest::loadScene(const char *scene)
{
    m_view = std::make_unique<QQuickView>();
    QQmlComponent component(m_view->engine());
    component.setData(scene, QUrl(QStringLiteral("native.qml")));
    m_root = qobject_cast<QQuickItem *>(component.create());
    if (!m_root) {
        qWarning() << component.errorString();
        return nullptr;
    }
    m_view->setContent(QUrl(QStringLiteral("native.qml")), &component, m_root);
    m_view->show();
    return QTest::qWaitForWindowExposed(m_view.get()) ? m_root : nullptr;
}

QStringList PopupMenuTest::openNatively(TestMenuTheme &theme)
{
    popupMenu()->setBackend(PopupMenu::Native);
    popupMenu()->popup(button());
    if (theme.menus.isEmpty() || !menu()->property("visible").toBool())
        return { QStringLiteral("(not opened natively)") };
    const QStringList shown = theme.menus.first()->shown;
    QMetaObject::invokeMethod(menu(), "close");
    if (!QTest::qWaitFor([this] { return !menu()->property("visible").toBool(); }))
        return { QStringLiteral("(not closed)") };
    return shown;
}

static const char *s_threeItems = R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Menus

Item {
    width: 400
    height: 600

    Button {
        objectName: "button"
        x: 40; y: 100; width: 120; height: 40
    }

    PopupMenu {
        menu: Menu {
            id: menu

            property bool showTwo: false

            MenuItem { text: "One" }
            MenuItem { text: "Two"; visible: menu.showTwo }
            MenuItem { text: "Three" }
        }
    }
}
)";

// Qt's own native menu (macOS) does not hand an item's visible to the system (Qt 6.11.3,
// qquicknativemenuitem.cpp, QQuickNativeMenuItem::sync): PopupMenu leaves the hidden ones out,
// at every opening
void PopupMenuTest::qtNativeLeavesOutHiddenItems()
{
#if !defined(Q_OS_MACOS)
    QSKIP("Qt's own native menu is PopupMenu's Native backend on macOS only");
#endif
    TestMenuTheme theme;
    QVERIFY(loadScene(s_threeItems));
    QCOMPARE(openNatively(theme), QStringList({ "One", "Three" }));
    menu()->setProperty("showTwo", true);
    QCOMPARE(openNatively(theme), QStringList({ "One", "Two", "Three" }));
    menu()->setProperty("showTwo", false);
    QCOMPARE(openNatively(theme), QStringList({ "One", "Three" }));
}

static const char *s_hiddenInAboutToShow = R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Menus

Item {
    width: 400
    height: 600

    Button {
        objectName: "button"
        x: 40; y: 100; width: 120; height: 40
    }

    PopupMenu {
        menu: Menu {
            id: menu

            property bool showThree: true
            property string log

            onAboutToShow: three.visible = menu.showThree

            MenuItem { text: "One" }
            MenuSeparator {}
            MenuItem { text: "Two"; visible: false }
            MenuSeparator {}
            MenuItem {
                id: three

                text: "Three"
                onTriggered: menu.log += "Three;"
            }
            Menu {
                title: "More"

                MenuItem { text: "Inner" }
                MenuItem { text: "Inner hidden"; visible: false }
            }
        }
    }
}
)";

// visibility the app sets in aboutToShow counts; separators stay as in the Menu of Qt Quick
// Controls; a submenu's hidden items are left out, too; a shown item still triggers
void PopupMenuTest::qtNativeHidesInAboutToShow()
{
#if !defined(Q_OS_MACOS)
    QSKIP("Qt's own native menu is PopupMenu's Native backend on macOS only");
#endif
    TestMenuTheme theme;
    QVERIFY(loadScene(s_hiddenInAboutToShow));
    QCOMPARE(openNatively(theme), QStringList({ "One", "-", "-", "Three", "More[Inner]" }));
    menu()->setProperty("showThree", false);
    QCOMPARE(openNatively(theme), QStringList({ "One", "-", "-", "More[Inner]" }));
    menu()->setProperty("showThree", true);

    popupMenu()->popup(button());
    QVERIFY(menu()->property("visible").toBool());
    auto *three = static_cast<TestPlatformMenuItem *>(theme.menus.first()->menuItemAt(4));
    QVERIFY(three);
    QCOMPARE(three->m_text, QStringLiteral("Three"));
    emit three->activated();
    QCOMPARE(menu()->property("log").toString(), QStringLiteral("Three;"));
}

// A Menu that was shown natively opens as the Menu of Qt Quick Controls once the backend is
// QtQuick: Qt 6.11.3 keeps a Menu native once it has a native menu (qquickmenu.cpp,
// QQuickMenuPrivate::resolvedPopupType), whatever its popupType says
void PopupMenuTest::qtNativeThenQtQuick()
{
#if !defined(Q_OS_MACOS)
    QSKIP("Qt's own native menu is PopupMenu's Native backend on macOS only");
#endif
    TestMenuTheme theme;
    QVERIFY(loadScene(s_threeItems));
    const int shows = s_testPlatformMenuShows;
    const int deleted = s_testPlatformMenusDeleted;
    QCOMPARE(openNatively(theme), QStringList({ "One", "Three" }));
    QCOMPARE(s_testPlatformMenuShows, shows + 1);

    popupMenu()->setBackend(PopupMenu::QtQuick);
    popupMenu()->popup(button());
    QTRY_VERIFY(menuOpened());
    // no native menu was shown again, its native menu is gone, and the Menu of Qt Quick
    // Controls is on the screen
    QCOMPARE(s_testPlatformMenuShows, shows + 1);
    QCOMPARE(s_testPlatformMenusDeleted, deleted + 1);
    auto *content = menu()->property("contentItem").value<QQuickItem *>();
    QVERIFY(content && content->isVisible());
    closeMenu();

    // and back: native again, with a new native menu
    popupMenu()->setBackend(PopupMenu::Native);
    popupMenu()->popup(button());
    QCOMPARE(s_testPlatformMenuShows, shows + 2);
    QCOMPARE(theme.menus.last()->shown, QStringList({ "One", "Three" }));
    closeMenu();
}

// close() takes the system's menu away; the Menu hears aboutToHide and closed, as after a
// dismissal by the user, and nothing is triggered
void PopupMenuTest::closeTheSystemsMenu()
{
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    const std::shared_ptr<int> hides = backend->hides;
    popupMenu()->popup(button());
    QCOMPARE(log(), QStringLiteral("aboutToShow;"));
    popupMenu()->close();
    QCOMPARE(*hides, 1);
    QCOMPARE(log(), QStringLiteral("aboutToShow;aboutToHide;closed;"));
    // open again: a new menu
    auto *next = TestPopupMenuBackend::install(popupMenu());
    popupMenu()->popup(button());
    QCOMPARE(next->shows, 1);
    next->dismiss();
}

// a choice or a dismissal that the system sends after close() does nothing
void PopupMenuTest::closeDropsALateChoice()
{
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    backend->keepsListenerOnHide = true;
    popupMenu()->popup(button());
    const int edit = idOf(backend->shown.entries, "Edit");
    QVERIFY(edit >= 0);
    popupMenu()->close();
    backend->choose(edit);
    QCOMPARE(log(), QStringLiteral("aboutToShow;aboutToHide;closed;"));
}

void PopupMenuTest::closeWithNothingOpen()
{
    popupMenu()->close();
    QCOMPARE(log(), QString());
}

// a close() from the Menu's aboutToHide finds no menu open
void PopupMenuTest::closeFromAboutToHide()
{
    auto *backend = TestPopupMenuBackend::install(popupMenu());
    const std::shared_ptr<int> hides = backend->hides;
    menu()->setProperty("closesInAboutToHide", true);
    popupMenu()->popup(button());
    popupMenu()->close();
    QCOMPARE(*hides, 1);
    QCOMPARE(log(), QStringLiteral("aboutToShow;aboutToHide;closed;"));
}

// the QtQuick backend: close() closes the Menu itself
void PopupMenuTest::closeTheQtQuickMenu()
{
    popupMenu()->setBackend(PopupMenu::QtQuick);
    popupMenu()->popup(button());
    QTRY_VERIFY(menuOpened());
    popupMenu()->close();
    QTRY_VERIFY(!menu()->property("visible").toBool());
    QTRY_COMPARE(log(), QStringLiteral("aboutToShow;aboutToHide;closed;"));
}

// macOS: close() closes Qt's own native menu, as the Menu's close() does (the NSMenu's
// cancelTracking, Qt 6.11.3 qcocoamenu.mm, QCocoaMenu::dismiss)
void PopupMenuTest::qtNativeClose()
{
#if !defined(Q_OS_MACOS)
    QSKIP("Qt's own native menu is PopupMenu's Native backend on macOS only");
#endif
    TestMenuTheme theme;
    QVERIFY(loadScene(s_threeItems));
    popupMenu()->setBackend(PopupMenu::Native);
    popupMenu()->popup(button());
    QVERIFY(menu()->property("visible").toBool());
    QSignalSpy closed(menu(), SIGNAL(closed()));
    popupMenu()->close();
    QTRY_VERIFY(!menu()->property("visible").toBool());
    QTRY_COMPARE(closed.size(), 1);
}

QTEST_MAIN(PopupMenuTest)
#include "popupmenutest.moc"
