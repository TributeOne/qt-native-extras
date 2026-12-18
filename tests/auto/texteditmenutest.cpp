// SPDX-License-Identifier: BSD-3-Clause
// TextEditMenu against a recording backend of the system's edit menu, in a window of the
// offscreen platform: what the menu is given, and what the app hears of the user's choice.
// The UIEditMenuInteraction itself is tested by hand (tests/manual/text.md).
#include "testtexteditmenubackend.h"
#include "texteditmenu.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace NativeExtras;

class TextEditMenuTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void supported();
    void actionsInOrder();
    void nothingToShow();
    void choosing_data();
    void choosing();
    void dismissed();
    void hiddenByTheApp();
    void replacedWhileOpen();
    void destroyedWhileOpen();
    void unsupportedShowsNothing();

private:
    TextEditMenu *menu() const { return m_root->findChild<TextEditMenu *>(); }
    QQuickItem *field() const { return m_root->findChild<QQuickItem *>("field"); }
    // shows the menu at the field with the given actions through a new recording backend
    TestTextEditMenuBackend *showWith(const QVariantList &actions);

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_root = nullptr;
};

static const char *s_scene = R"(
import QtQuick
import NativeExtras.Text

Item {
    width: 400
    height: 600

    Rectangle {
        objectName: "field"
        x: 20; y: 100; width: 300; height: 40
    }

    TextEditMenu {}
}
)";

static const QVariantList s_allActions{
    QStringLiteral("cut"),
    QStringLiteral("copy"),
    QStringLiteral("paste"),
    QStringLiteral("select"),
    QStringLiteral("selectAll"),
    QStringLiteral("lookUp"),
    QVariantMap{ { "id", "share" }, { "title", "Teilen" } },
    QVariantMap{ { "id", "translate" }, { "title", "Translate" } },
};

void TextEditMenuTest::init()
{
    m_view = std::make_unique<QQuickView>();
    QQmlComponent component(m_view->engine());
    component.setData(s_scene, QUrl(QStringLiteral("editmenu.qml")));
    m_root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_root, qPrintable(component.errorString()));
    m_view->setContent(QUrl(QStringLiteral("editmenu.qml")), &component, m_root);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    QVERIFY(menu() && field());
}

void TextEditMenuTest::cleanup()
{
    m_view.reset();
    m_root = nullptr;
}

TestTextEditMenuBackend *TextEditMenuTest::showWith(const QVariantList &actions)
{
    auto *backend = TestTextEditMenuBackend::install(menu());
    if (!menu()->show(field(), QRectF(10, 0, 80, 40), actions, QStringLiteral("selected")))
        return nullptr;
    return backend;
}

// iOS 16 or later only; the Mac shows a context menu instead (PopupMenu)
void TextEditMenuTest::supported()
{
    QVERIFY(!TextEditMenu::isSupported());
    QVERIFY(!menu()->isOpened());
}

// the system's own actions keep their kind, the app's get their id and title; Look Up and
// Share have a label of their own unless the app gives one
void TextEditMenuTest::actionsInOrder()
{
    using Action = TextEditMenuBackend::Action;
    QSignalSpy opened(menu(), &TextEditMenu::openedChanged);
    TestTextEditMenuBackend *backend = showWith(s_allActions);
    QVERIFY(backend);
    QCOMPARE(backend->shows, 1);
    QVERIFY(menu()->isOpened());
    QCOMPARE(opened.size(), 1);
    QCOMPARE(backend->shown.item, field());
    QCOMPARE(backend->shown.rect, QRectF(10, 0, 80, 40));
    QCOMPARE(backend->shown.selectedText, QStringLiteral("selected"));
    const QList<Action> &actions = backend->shown.actions;
    QCOMPARE(actions.size(), 8);
    const QList<Action::Kind> kinds{ Action::Cut,    Action::Copy,      Action::Paste,
                                     Action::Select, Action::SelectAll, Action::LookUp,
                                     Action::Share,  Action::Custom };
    for (int i = 0; i < kinds.size(); ++i)
        QCOMPARE(actions.at(i).kind, kinds.at(i));
    QCOMPARE(actions.at(1).id, QStringLiteral("copy"));
    // the system names Select itself, as Select All
    QCOMPARE(actions.at(3).id, QStringLiteral("select"));
    QCOMPARE(actions.at(3).title, QString());
    QCOMPARE(actions.at(5).title, QStringLiteral("Look Up"));
    QCOMPARE(actions.at(6).title, QStringLiteral("Teilen"));
    QCOMPARE(actions.at(7).id, QStringLiteral("translate"));
    QCOMPARE(actions.at(7).title, QStringLiteral("Translate"));
    backend->dismiss();
}

// unknown names and actions of the app's own without a title are left out; with nothing
// left, or without an item, nothing is shown
void TextEditMenuTest::nothingToShow()
{
    QTest::ignoreMessage(QtWarningMsg, "TextEditMenu: unknown action \"bold\", left out");
    QTest::ignoreMessage(QtWarningMsg,
                         "TextEditMenu: an action of the app's own needs an id and a title, "
                         "left out");
    TestTextEditMenuBackend *backend = showWith(
            { QStringLiteral("bold"), QVariantMap{ { "id", "x" } }, QStringLiteral("copy") });
    QVERIFY(backend);
    QCOMPARE(backend->shown.actions.size(), 1);
    backend->dismiss();

    QTest::ignoreMessage(QtWarningMsg, "TextEditMenu: unknown action \"bold\", left out");
    QTest::ignoreMessage(QtWarningMsg, "TextEditMenu: no actions, nothing shown");
    QVERIFY(!showWith({ QStringLiteral("bold") }));
    QVERIFY(!menu()->isOpened());

    TestTextEditMenuBackend::install(menu());
    QTest::ignoreMessage(QtWarningMsg, "TextEditMenu: no item in a window, nothing shown");
    QVERIFY(!menu()->show(nullptr, QRectF(), { QStringLiteral("copy") }));
}

// the app hears the action by its name or id, Paste with the pasteboard's text; then closed
void TextEditMenuTest::choosing_data()
{
    QTest::addColumn<int>("index");
    QTest::addColumn<QString>("pasted");
    QTest::addColumn<QString>("action");
    QTest::newRow("cut") << 0 << QString() << "cut";
    QTest::newRow("copy") << 1 << QString() << "copy";
    QTest::newRow("paste") << 2 << "from the pasteboard" << "paste";
    QTest::newRow("select") << 3 << QString() << "select";
    QTest::newRow("selectAll") << 4 << QString() << "selectAll";
    QTest::newRow("lookUp") << 5 << QString() << "lookUp";
    QTest::newRow("share") << 6 << QString() << "share";
    QTest::newRow("the app's own") << 7 << QString() << "translate";
}

void TextEditMenuTest::choosing()
{
    QFETCH(int, index);
    QFETCH(QString, pasted);
    QFETCH(QString, action);
    TestTextEditMenuBackend *backend = showWith(s_allActions);
    QVERIFY(backend);
    QStringList heard;
    connect(menu(), &TextEditMenu::triggered, this,
            [&](const QString &a, const QString &text) { heard.append(a + u'=' + text); });
    connect(menu(), &TextEditMenu::closed, this, [&] { heard.append(QStringLiteral("closed")); });
    backend->choose(index, pasted);
    QCOMPARE(heard, QStringList({ action + u'=' + pasted, QStringLiteral("closed") }));
    QVERIFY(!menu()->isOpened());
}

void TextEditMenuTest::dismissed()
{
    TestTextEditMenuBackend *backend = showWith(s_allActions);
    QVERIFY(backend);
    QSignalSpy triggered(menu(), &TextEditMenu::triggered);
    QSignalSpy closed(menu(), &TextEditMenu::closed);
    backend->dismiss();
    QCOMPARE(triggered.size(), 0);
    QCOMPARE(closed.size(), 1);
    QVERIFY(!menu()->isOpened());
}

// hide() closes the system's menu, and the app hears closed as after a dismissal
void TextEditMenuTest::hiddenByTheApp()
{
    TestTextEditMenuBackend *backend = showWith(s_allActions);
    QVERIFY(backend);
    const std::shared_ptr<int> hides = backend->hides;
    QSignalSpy closed(menu(), &TextEditMenu::closed);
    menu()->hide();
    QCOMPARE(*hides, 1);
    QCOMPARE(closed.size(), 1);
    QVERIFY(!menu()->isOpened());
    menu()->hide(); // nothing open: nothing happens
    QCOMPARE(closed.size(), 1);
}

// a second show() replaces the open menu, which goes without a word; the menu stays open
void TextEditMenuTest::replacedWhileOpen()
{
    TestTextEditMenuBackend *first = showWith(s_allActions);
    QVERIFY(first);
    const std::shared_ptr<int> hides = first->hides;
    QSignalSpy closed(menu(), &TextEditMenu::closed);
    QSignalSpy opened(menu(), &TextEditMenu::openedChanged);
    TestTextEditMenuBackend *second = showWith({ QStringLiteral("paste") });
    QVERIFY(second);
    QCOMPARE(*hides, 1);
    QCOMPARE(closed.size(), 0);
    QCOMPARE(opened.size(), 0);
    QSignalSpy triggered(menu(), &TextEditMenu::triggered);
    second->choose(0, QStringLiteral("text"));
    QCOMPARE(triggered.size(), 1);
    QCOMPARE(triggered.at(0).at(0).toString(), QStringLiteral("paste"));
    QCOMPARE(closed.size(), 1);
}

void TextEditMenuTest::destroyedWhileOpen()
{
    TestTextEditMenuBackend *backend = showWith(s_allActions);
    QVERIFY(backend);
    const std::shared_ptr<int> hides = backend->hides;
    delete menu();
    QCOMPARE(*hides, 1);
}

// without a backend of the system (not iOS 16 or later) show() does nothing
void TextEditMenuTest::unsupportedShowsNothing()
{
    QTest::ignoreMessage(QtWarningMsg,
                         "TextEditMenu: the system has no edit menu here, nothing shown");
    QVERIFY(!menu()->show(field(), QRectF(0, 0, 10, 10), { QStringLiteral("copy") }));
    QVERIFY(!menu()->isOpened());
}

QTEST_MAIN(TextEditMenuTest)
#include "texteditmenutest.moc"
