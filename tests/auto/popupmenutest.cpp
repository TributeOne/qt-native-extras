// SPDX-License-Identifier: BSD-3-Clause
// PopupMenu with a Menu of Qt Quick Controls in a window of the offscreen platform, which has no
// native menus: there Qt opens a menu with popupType Popup.Native as an ordinary one. The NSMenu
// itself is tested by hand (tests/manual/menus.md).
#include "popupmenu.h"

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

private:
    PopupMenu *popupMenu() const { return m_root->findChild<PopupMenu *>(); }
    QObject *menu() const { return popupMenu()->menu(); }
    QQuickItem *button() const { return m_root->findChild<QQuickItem *>("button"); }
    bool menuOpened() const { return menu()->property("opened").toBool(); }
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
        menu: Menu {
            property int shows: 0

            onAboutToShow: {
                shows++;
                late.text = "Shown " + shows;
            }

            MenuItem { text: "Edit" }
            MenuItem { id: late }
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
#ifdef Q_OS_MACOS
    QVERIFY(PopupMenu::nativeAvailable());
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

QTEST_MAIN(PopupMenuTest)
#include "popupmenutest.moc"
