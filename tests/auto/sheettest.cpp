// SPDX-License-Identifier: BSD-3-Clause
// Sheet against a recording backend (testsheetbackend.h), its Qt Quick backend in a window
// of the offscreen platform, and what the sheet added to the hosting of an item in a window
// of its own (hostedcontent_p.h): the scale a floating sheet shows it at, and what a drag
// would scroll. The hosting itself is tested with the glass box (glassboxtest.cpp); the
// system's sheet is tested by hand (tests/manual/dialogs.md).
#include "glassbox.h"
#include "hostedcontent_p.h"
#include "sheet.h"
#include "testglassboxbackend.h"
#include "testsheetbackend.h"

#include <QMetaEnum>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickView>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace NativeExtras;

using Record = TestSheetBackend::Record;
using Way = SheetBackend::Way;

class SheetTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    // the interface, against the recording backend
    void openShowsWhatItHolds();
    void anchorIsTheFirstAncestorInAWindow();
    void openWhileOpen();
    void withoutItem();
    void refusedByTheBackend();
    void closeTellsInOrder();
    void closeWhileClosed();
    void personDismisses_data();
    void personDismisses();
    void goneWhileClosing();
    void backendTellsBoth();
    void openWhileClosing();
    void openWhileClosingRefused();
    void openWhileClosingWithoutABackend();
    void openFromDismissed_data();
    void openFromDismissed();
    void openFromOpenedChanged_data();
    void openFromOpenedChanged();
    void openFromClosed();
    void closeFromAHandler_data();
    void closeFromAHandler();
    void openFromWithdrawn();
    void deletedFromAHandler_data();
    void deletedFromAHandler();
    void deletedInsideShow();
    void openAndCloseInsideShow();
    void goneInsideShow();
    void dismissibleReachesTheOpenSheet();
    void dismissibleInsideShow();
    void itemInAnotherContainer();
    void changeSignals();
    void itemDeletedTellsTheProperty();
    void itemDeletedThenANewOne();
    void fromQml();
    void countsFromTheNextOpening();
    void withdrawn();
    void itemChangedWhileOpen();
    void deletedWhileOpen();
    void deletedWhileClosing();
    void activeBackend_data();
    void activeBackend();
    void withoutNativeSheet_data();
    void withoutNativeSheet();

    // the Qt Quick backend
    void quickWithoutAWindow();
    void quickShowsTheItemAtTheLowerEdge();
    void quickHeightAtEveryOpening();
    void quickFollowsTheItemsHeight();
    void quickTallItemGetsTheWindow();
    void quickGivesTheItemBack();
    void quickFocusInAndBack();
    void quickOutsidePress();
    void quickHeldOpen();
    void quickPressOnThePane();
    void quickCloseInsideOpen();
    void quickOpenWhileClosing();
    void quickOpenFromDismissed();
    void quickDeletedFromDismissed();
    void quickItemDeletedWhileOpen();
    void quickSheetDeletedWhileOpen();
    void quickWindowDeletedWhileOpen();
    void quickWindowDeletedUnderASheetThatStays();
    void quickItemDeletedWhileClosing();
    void quickBoxOverASheet();
    void quickSheetOverABox();

    // an item in a window of its own: shown at a scale, and what a drag would scroll
    void windowShowsTheItemAtAScale();
    void windowLaysTheItemOutBeforeItHasTheSize();
    void windowLeavesTheItemsOwnScale();
    void scrollAt_data();
    void scrollAt();
    void scrollAtAScale();
    void scrollAtAListThatGoesSideways();
    void scrollWhereTheListLies_data();
    void scrollWhereTheListLies();
    void scrollOfNestedLists();

private:
    template <typename T = QQuickItem>
    T *find(const char *name) const
    {
        return m_root->findChild<T *>(QLatin1String(name));
    }
    Sheet *sheet() const { return m_root->findChild<Sheet *>(); }
    QQuickItem *form() const { return find("form"); }
    QQuickItem *pane() const;
    QStringList *follow(Sheet *sheet);
    void click(QQuickItem *item, QPointF at);
    QQuickItem *make(const QByteArray &qml);
    // what is posted has run and one frame of the view is through
    bool settled()
    {
        QCoreApplication::sendPostedEvents();
        QSignalSpy swapped(m_view.get(), &QQuickWindow::frameSwapped);
        m_view->update();
        return swapped.wait(2000);
    }

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_root = nullptr;
    QStringList m_told;
};

// "home" is hidden, as a closed popup is to its item. The form is a field over a list; it
// asks to be as high as both.
static const char *s_scene = R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Dialogs

Item {
    id: root

    property int pageClicks: 0
    property bool busy: false
    property bool dark: false
    property int lastReason: -1
    property bool swiped: false

    width: 400
    height: 700

    TextField {
        objectName: "pageField"
        y: 10
        width: 200
        focus: true
    }
    Button {
        objectName: "pageButton"
        x: 10
        y: 60
        text: "Behind"
        onClicked: ++root.pageClicks
    }
    Item {
        id: home

        objectName: "home"
        x: 30
        y: 100
        width: 300
        height: 400
        visible: false

        Item { objectName: "before" }
        FocusScope {
            id: form

            property real rows: 80

            objectName: "form"
            x: 7
            y: 9
            width: home.width
            implicitHeight: 40 + rows

            TextField {
                objectName: "formField"
                width: 100
                height: 40
                focus: true
            }
            Flickable {
                objectName: "formList"
                y: 40
                width: parent.width
                height: parent.height - 40
                contentWidth: width
                contentHeight: form.rows

                Item {
                    objectName: "formRows"
                    width: 10
                    height: form.rows
                }
            }
        }
        Item { objectName: "after" }
        FocusScope {
            objectName: "otherForm"
            implicitHeight: 60

            TextField {
                objectName: "otherField"
                width: 100
                height: 40
                focus: true
            }
        }

        Sheet {
            contentItem: form
            dismissible: !root.busy
            colorScheme: root.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Unknown
            onDismissed: reason => {
                root.lastReason = reason;
                root.swiped = reason === Sheet.Swipe;
            }
        }
    }
}
)";

void SheetTest::initTestCase()
{
    QQuickStyle::setStyle(QStringLiteral("Basic"));
}

void SheetTest::init()
{
    m_view = std::make_unique<QQuickView>();
    QQmlComponent component(m_view->engine());
    component.setData(s_scene, QUrl(QStringLiteral("sheet.qml")));
    m_root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_root, qPrintable(component.errorString()));
    m_view->setContent(QUrl(QStringLiteral("sheet.qml")), &component, m_root);
    m_view->show();
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    QVERIFY(sheet());
    QVERIFY(find("pageField")->hasActiveFocus());
    QCOMPARE(form()->implicitHeight(), 120.0);
    m_told.clear();
}

void SheetTest::cleanup()
{
    m_view.reset();
    m_root = nullptr;
    // what a test left to be deleted later goes now, not when the program leaves
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// the window's items, through the item tree
static QList<QQuickItem *> itemsIn(QQuickItem *item)
{
    QList<QQuickItem *> items;
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children)
        items << child << itemsIn(child);
    return items;
}

static QQuickItem *itemNamed(QQuickWindow *window, const char *name)
{
    const QList<QQuickItem *> items = itemsIn(window->contentItem());
    for (QQuickItem *item : items) {
        if (item->objectName() == QLatin1String(name) && item->isVisible())
            return item;
    }
    return nullptr;
}

QQuickItem *SheetTest::pane() const
{
    return itemNamed(m_view.get(), "sheetContainer");
}

// what the sheet tells, in its order
QStringList *SheetTest::follow(Sheet *sheet)
{
    connect(sheet, &Sheet::openedChanged, this, [this, sheet] {
        m_told << (sheet->isOpened() ? QStringLiteral("opened") : QStringLiteral("not opened"));
    });
    connect(sheet, &Sheet::dismissed, this, [this](Sheet::DismissReason reason) {
        m_told << QStringLiteral("dismissed ")
                          + QLatin1String(QMetaEnum::fromType<Sheet::DismissReason>().valueToKey(
                                  reason));
    });
    connect(sheet, &Sheet::closed, this, [this] { m_told << QStringLiteral("closed"); });
    return &m_told;
}

void SheetTest::click(QQuickItem *item, QPointF at)
{
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, item->mapToScene(at).toPoint());
}

// an item of its own, in the hidden home
QQuickItem *SheetTest::make(const QByteArray &qml)
{
    QQmlComponent component(m_view->engine());
    component.setData(qml, QUrl(QStringLiteral("made.qml")));
    auto *item = qobject_cast<QQuickItem *>(component.create());
    if (!item) {
        qWarning("%s", qPrintable(component.errorString()));
        return nullptr;
    }
    item->setParent(find("home"));
    item->setParentItem(find("home"));
    return item;
}

void SheetTest::openShowsWhatItHolds()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    QStringList *told = follow(sheet());
    sheet()->setColorScheme(Qt::ColorScheme::Dark);
    sheet()->setDismissible(false);
    sheet()->open();
    QCOMPARE(backend->shows, 1);
    QVERIFY(sheet()->isOpened());
    QCOMPARE(*told, QStringList({ "opened" }));
    QCOMPARE(backend->shown.content.data(), form());
    QCOMPARE(backend->shown.anchor.data(), find("home"));
    QCOMPARE(backend->shown.colorScheme, Qt::ColorScheme::Dark);
    QVERIFY(!backend->shown.dismissible);
    QCOMPARE(backend->dismissibleTold, 0);
}

// A sheet declared in its own content, or in a popup that is closed, has ancestors that lie
// in no window.
void SheetTest::anchorIsTheFirstAncestorInAWindow()
{
    QQuickItem loose;
    QQuickItem inLoose(&loose);
    loose.setParent(find("home"));
    Sheet own(&inLoose);
    own.setContentItem(&loose);
    const std::shared_ptr<Record> backend = TestSheetBackend::install(&own);
    own.open();
    QCOMPARE(backend->shown.anchor.data(), find("home"));
    loose.setParent(nullptr);
}

void SheetTest::openWhileOpen()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    sheet()->open();
    QCOMPARE(backend->shows, 1);
    QVERIFY(told->isEmpty());
}

void SheetTest::withoutItem()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->setContentItem(nullptr);
    QTest::ignoreMessage(QtWarningMsg, "Sheet: no contentItem, not shown");
    sheet()->open();
    QCOMPARE(backend->shows, 0);
    QVERIFY(!sheet()->isOpened());
}

void SheetTest::refusedByTheBackend()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    backend->refuse = true;
    QStringList *told = follow(sheet());
    sheet()->open();
    QVERIFY(!sheet()->isOpened());
    QVERIFY(told->isEmpty());
    QVERIFY(backend->dropped);
    // the item is free, also for another sheet
    Sheet other(find("home"));
    other.setContentItem(form());
    const std::shared_ptr<Record> next = TestSheetBackend::install(&other);
    other.open();
    QCOMPARE(next->shows, 1);
    QVERIFY(other.isOpened());
}

void SheetTest::closeTellsInOrder()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    sheet()->close();
    QVERIFY(!sheet()->isOpened());
    QCOMPARE(backend->hides, 1);
    QCOMPARE(backend->hidesNow, 0);
    // on its way out
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed" }));
    backend->go();
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed", "closed" }));
    // the backend goes when the call has returned to the event loop
    QVERIFY(!backend->dropped);
    QTRY_VERIFY(backend->dropped);
    QCOMPARE(backend->hides, 1);
}

void SheetTest::closeWhileClosed()
{
    QStringList *told = follow(sheet());
    sheet()->close();
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    sheet()->close();
    sheet()->close();
    QCOMPARE(backend->hides, 1);
    QCOMPARE(*told, QStringList({ "opened", "not opened", "dismissed Closed" }));
}

void SheetTest::personDismisses_data()
{
    QTest::addColumn<Way>("way");
    QTest::addColumn<QString>("reason");
    QTest::newRow("swipe") << Way::Swipe << "dismissed Swipe";
    QTest::newRow("press beside it") << Way::OutsidePress << "dismissed OutsidePress";
}

// The backend tells a person's dismissal when the sheet has gone: all of it in a row, and
// nothing is asked of the backend any more. The backend's side is played by the test: a
// swipe exists in the system's sheet only, which no automated test shows.
void SheetTest::personDismisses()
{
    QFETCH(Way, way);
    QFETCH(QString, reason);
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    backend->dismiss(way);
    QVERIFY(!sheet()->isOpened());
    QCOMPARE(*told, QStringList({ "not opened", reason, "closed" }));
    QCOMPARE(backend->hides, 0);
    QVERIFY(!backend->dropped);
    QTRY_VERIFY(backend->dropped);
    // and the item is free for the next opening
    const std::shared_ptr<Record> next = TestSheetBackend::install(sheet());
    sheet()->open();
    QCOMPARE(next->shows, 1);
}

// after close() the sheet is closed, by whatever word the backend says that it has gone
void SheetTest::goneWhileClosing()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    sheet()->close();
    QStringList *told = follow(sheet());
    backend->dismiss(Way::Swipe);
    QCOMPARE(*told, QStringList({ "closed" }));
    QCOMPARE(backend->hides, 1);
}

// a backend that says both where one is its part: the second word finds a sheet that has gone
void SheetTest::backendTellsBoth()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    backend->dismiss(Way::OutsidePress);
    backend->go();
    backend->dismiss(Way::Swipe);
    QCOMPARE(*told, QStringList({ "not opened", "dismissed OutsidePress", "closed" }));
    QTRY_VERIFY(backend->dropped);
}

// The sheet that is on its way out goes at once, without its closed(): the item may be the
// same, and the sheet is open again.
void SheetTest::openWhileClosing()
{
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    sheet()->close();
    const std::shared_ptr<Record> second = TestSheetBackend::install(sheet());
    QStringList *told = follow(sheet());
    sheet()->open();
    QCOMPARE(first->hides, 2);
    QCOMPARE(first->hidesNow, 1);
    QVERIFY(first->dropped);
    QCOMPARE(second->shows, 1);
    QCOMPARE(*told, QStringList({ "opened" }));
    sheet()->close();
    second->go();
    QCOMPARE(*told, QStringList({ "opened", "not opened", "dismissed Closed", "closed" }));
}

// The sheet on its way out has gone for a new one that the backend then does not show: it is
// closed, and says so.
void SheetTest::openWhileClosingRefused()
{
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    sheet()->close();
    const std::shared_ptr<Record> second = TestSheetBackend::install(sheet());
    second->refuse = true;
    QStringList *told = follow(sheet());
    sheet()->open();
    QVERIFY(!sheet()->isOpened());
    QCOMPARE(first->hidesNow, 1);
    QCOMPARE(*told, QStringList({ "closed" }));
    QVERIFY(second->dropped);
    // free for the next one
    const std::shared_ptr<Record> third = TestSheetBackend::install(sheet());
    sheet()->open();
    QCOMPARE(third->shows, 1);
}

// without a backend for the new one, the sheet on its way out goes on as it was
void SheetTest::openWhileClosingWithoutABackend()
{
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    sheet()->close();
    QStringList *told = follow(sheet());
    QTest::ignoreMessage(QtWarningMsg, "Sheet: the system has no sheet here, not shown");
    sheet()->open();
    QVERIFY(!sheet()->isOpened());
    QCOMPARE(first->hides, 1);
    QCOMPARE(first->hidesNow, 0);
    QVERIFY(told->isEmpty());
    first->go();
    QCOMPARE(*told, QStringList({ "closed" }));
}

void SheetTest::openFromDismissed_data()
{
    QTest::addColumn<QString>("by");
    QTest::addColumn<QStringList>("told");
    QTest::newRow("close()") << "close"
                             << QStringList({ "not opened", "dismissed Closed", "opened" });
    QTest::newRow("a swipe") << "swipe"
                             << QStringList({ "not opened", "dismissed Swipe", "opened" });
}

// no closed() for the sheet that went: the sheet is open again
void SheetTest::openFromDismissed()
{
    QFETCH(QString, by);
    QFETCH(QStringList, told);
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *heard = follow(sheet());
    std::shared_ptr<Record> second;
    connect(sheet(), &Sheet::dismissed, this, [&] {
        if (!second) {
            second = TestSheetBackend::install(sheet());
            sheet()->open();
        }
    });
    if (by == "close")
        sheet()->close();
    else
        first->dismiss(Way::Swipe);
    QVERIFY(sheet()->isOpened());
    QCOMPARE(*heard, told);
    // the closing one went at once; the one a person sent away had gone
    QCOMPARE(first->hidesNow, by == "close" ? 1 : 0);
    QTRY_VERIFY(first->dropped);
    QCOMPARE(second->shows, 1);
    QCOMPARE(second->hides, 0);
    QCOMPARE(second->shown.content.data(), form());
}

void SheetTest::openFromOpenedChanged_data()
{
    QTest::addColumn<QString>("by");
    QTest::newRow("close()") << "close";
    QTest::newRow("a swipe") << "swipe";
    QTest::newRow("a withdrawal") << "go";
}

// A handler of openedChanged that opens the sheet again: the sheet that went is not told any
// further, neither dismissed() nor closed() come after "opened".
void SheetTest::openFromOpenedChanged()
{
    QFETCH(QString, by);
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    std::shared_ptr<Record> second;
    connect(sheet(), &Sheet::openedChanged, this, [&] {
        if (!sheet()->isOpened() && !second) {
            second = TestSheetBackend::install(sheet());
            sheet()->open();
        }
    });
    if (by == "close")
        sheet()->close();
    else if (by == "swipe")
        first->dismiss(Way::Swipe);
    else
        first->go();
    QVERIFY(sheet()->isOpened());
    QCOMPARE(*told, QStringList({ "not opened", "opened" }));
    QCOMPARE(second->shows, 1);
    QCOMPARE(second->hides, 0);
    QTRY_VERIFY(first->dropped);
    QCOMPARE(*told, QStringList({ "not opened", "opened" }));
}

void SheetTest::closeFromAHandler_data()
{
    QTest::addColumn<QString>("handler");
    QTest::addColumn<QString>("by");
    QTest::newRow("dismissed, close()") << "dismissed" << "close";
    QTest::newRow("dismissed, a swipe") << "dismissed" << "swipe";
    QTest::newRow("closed, close()") << "closed" << "close";
    QTest::newRow("closed, a swipe") << "closed" << "swipe";
}

// close() for a sheet that is closing or has gone is nothing
void SheetTest::closeFromAHandler()
{
    QFETCH(QString, handler);
    QFETCH(QString, by);
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    if (handler == "dismissed")
        connect(sheet(), &Sheet::dismissed, this, [this] { sheet()->close(); });
    else
        connect(sheet(), &Sheet::closed, this, [this] { sheet()->close(); });
    if (by == "swipe") {
        backend->dismiss(Way::Swipe);
        QCOMPARE(*told, QStringList({ "not opened", "dismissed Swipe", "closed" }));
        QCOMPARE(backend->hides, 0);
    } else {
        sheet()->close();
        backend->go();
        QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed", "closed" }));
        QCOMPARE(backend->hides, 1);
    }
}

void SheetTest::openFromClosed()
{
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    std::shared_ptr<Record> second;
    connect(sheet(), &Sheet::closed, this, [&] {
        if (!second) {
            second = TestSheetBackend::install(sheet());
            sheet()->open();
        }
    });
    sheet()->close();
    first->go();
    QVERIFY(sheet()->isOpened());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed", "closed", "opened" }));
    QCOMPARE(second->shows, 1);
    QTRY_VERIFY(first->dropped);
    QVERIFY(!second->dropped);
}

void SheetTest::openFromWithdrawn()
{
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    std::shared_ptr<Record> second;
    connect(sheet(), &Sheet::dismissed, this, [&] {
        if (!second) {
            second = TestSheetBackend::install(sheet());
            sheet()->open();
        }
    });
    first->go();
    QVERIFY(sheet()->isOpened());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "opened" }));
    QCOMPARE(second->shows, 1);
}

void SheetTest::deletedFromAHandler_data()
{
    QTest::addColumn<QString>("handler");
    QTest::addColumn<QString>("by");
    QTest::newRow("dismissed, close()") << "dismissed" << "close";
    QTest::newRow("dismissed, a swipe") << "dismissed" << "swipe";
    QTest::newRow("closed, close()") << "closed" << "close";
    QTest::newRow("closed, a swipe") << "closed" << "swipe";
    QTest::newRow("openedChanged, a swipe") << "openedChanged" << "swipe";
    QTest::newRow("openedChanged, close()") << "openedChanged" << "close";
    QTest::newRow("openedChanged, at open()") << "openedChanged" << "open";
}

void SheetTest::deletedFromAHandler()
{
    QFETCH(QString, handler);
    QFETCH(QString, by);
    QPointer<Sheet> shown(sheet());
    const std::shared_ptr<Record> backend = TestSheetBackend::install(shown);
    const auto destroy = [shown] { delete shown.data(); };
    if (by == "open") {
        connect(shown, &Sheet::openedChanged, this, destroy);
        shown->open();
        QVERIFY(!shown);
        QCOMPARE(backend->hidesNow, 1);
        QVERIFY(backend->dropped);
        // the item is free again
        Sheet other(find("home"));
        other.setContentItem(form());
        const std::shared_ptr<Record> next = TestSheetBackend::install(&other);
        other.open();
        QCOMPARE(next->shows, 1);
        return;
    }
    shown->open();
    if (handler == "dismissed")
        connect(shown, &Sheet::dismissed, this, destroy);
    else if (handler == "closed")
        connect(shown, &Sheet::closed, this, destroy);
    else
        connect(shown, &Sheet::openedChanged, this, destroy);
    if (by == "swipe") {
        backend->dismiss(Way::Swipe);
    } else {
        shown->close();
        if (handler == "closed") {
            QVERIFY(shown);
            backend->go();
        }
    }
    QVERIFY(!shown);
    QTRY_VERIFY(backend->dropped);
}

// deleted by what runs while the backend shows the sheet
void SheetTest::deletedInsideShow()
{
    QPointer<Sheet> shown(sheet());
    const std::shared_ptr<Record> backend = TestSheetBackend::install(shown);
    backend->duringShow = [shown] { delete shown.data(); };
    shown->open();
    QVERIFY(!shown);
    QCOMPARE(backend->hidesNow, 1);
    QVERIFY(backend->dropped);
    Sheet other(find("home"));
    other.setContentItem(form());
    const std::shared_ptr<Record> next = TestSheetBackend::install(&other);
    other.open();
    QCOMPARE(next->shows, 1);
}

// What runs while the backend shows the sheet (the item gets the focus there) finds the
// sheet as good as open: another open() is nothing, a close() closes it.
void SheetTest::openAndCloseInsideShow()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    QStringList *told = follow(sheet());
    backend->duringShow = [this] { sheet()->open(); };
    sheet()->open();
    QCOMPARE(backend->shows, 1);
    QVERIFY(!backend->dropped);
    QVERIFY(sheet()->isOpened());
    QCOMPARE(*told, QStringList({ "opened" }));
    sheet()->close();
    backend->go();
    told->clear();

    const std::shared_ptr<Record> second = TestSheetBackend::install(sheet());
    second->duringShow = [this] { sheet()->close(); };
    sheet()->open();
    QVERIFY(!sheet()->isOpened());
    QCOMPARE(*told, QStringList({ "opened", "not opened", "dismissed Closed" }));
    QCOMPARE(second->hides, 1);
    QCOMPARE(second->hidesNow, 0);
}

// the backend's sheet went while it was being shown
void SheetTest::goneInsideShow()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    QStringList *told = follow(sheet());
    backend->duringShow = [backend] { backend->go(); };
    sheet()->open();
    QVERIFY(!sheet()->isOpened());
    QVERIFY(told->isEmpty());
    QTRY_VERIFY(backend->dropped);
    // and the item is free for the next opening
    const std::shared_ptr<Record> next = TestSheetBackend::install(sheet());
    sheet()->open();
    QCOMPARE(next->shows, 1);
}

// a form holds its sheet open while its call runs, and lets it go afterwards
void SheetTest::dismissibleReachesTheOpenSheet()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    QSignalSpy changed(sheet(), &Sheet::dismissibleChanged);
    sheet()->open();
    QVERIFY(backend->dismissible);
    sheet()->setDismissible(false);
    QVERIFY(!backend->dismissible);
    sheet()->setDismissible(false);
    QCOMPARE(backend->dismissibleTold, 1);
    QCOMPARE(changed.size(), 1);
    sheet()->setDismissible(true);
    QVERIFY(backend->dismissible);
    // not a sheet that is on its way out
    sheet()->close();
    sheet()->setDismissible(false);
    QCOMPARE(backend->dismissibleTold, 2);
    QVERIFY(!sheet()->isDismissible());
}

// set by a handler that runs while the backend shows the sheet: the backend hears of it
void SheetTest::dismissibleInsideShow()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    backend->duringShow = [this] { sheet()->setDismissible(false); };
    sheet()->open();
    QVERIFY(sheet()->isOpened());
    QVERIFY(!backend->dismissible);
}

// one item is in one container at a time, also while that one is on its way out, and
// whatever the container is
void SheetTest::itemInAnotherContainer()
{
    Sheet other(find("home"));
    other.setContentItem(form());
    GlassBox box(find("home"));
    box.setContentItem(form());
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    const std::shared_ptr<Record> second = TestSheetBackend::install(&other);
    const std::shared_ptr<TestGlassBoxBackend::Record> third = TestGlassBoxBackend::install(&box);
    sheet()->open();
    QTest::ignoreMessage(QtWarningMsg, "Sheet: contentItem is in another container, not shown");
    other.open();
    QVERIFY(!other.isOpened());
    QTest::ignoreMessage(QtWarningMsg, "GlassBox: contentItem is in another container, not shown");
    box.open();
    QVERIFY(!box.isOpened());
    sheet()->close();
    QTest::ignoreMessage(QtWarningMsg, "Sheet: contentItem is in another container, not shown");
    other.open();
    QCOMPARE(second->shows, 0);
    first->go();
    // free again: the box takes it, and the sheets are refused now
    box.open();
    QVERIFY(box.isOpened());
    QCOMPARE(third->shows, 1);
    QTest::ignoreMessage(QtWarningMsg, "Sheet: contentItem is in another container, not shown");
    sheet()->open();
    QVERIFY(!sheet()->isOpened());
}

void SheetTest::changeSignals()
{
    QSignalSpy item(sheet(), &Sheet::contentItemChanged);
    QSignalSpy backend(sheet(), &Sheet::backendChanged);
    QSignalSpy scheme(sheet(), &Sheet::colorSchemeChanged);
    QSignalSpy dismissible(sheet(), &Sheet::dismissibleChanged);
    QCOMPARE(sheet()->colorScheme(), Qt::ColorScheme::Unknown);
    QVERIFY(sheet()->isDismissible());
    sheet()->setContentItem(form());
    sheet()->setBackend(Sheet::Automatic);
    sheet()->setColorScheme(Qt::ColorScheme::Unknown);
    sheet()->setDismissible(true);
    QCOMPARE(item.size() + backend.size() + scheme.size() + dismissible.size(), 0);
    sheet()->setContentItem(find("before"));
    sheet()->setBackend(Sheet::Native);
    sheet()->setColorScheme(Qt::ColorScheme::Light);
    sheet()->setDismissible(false);
    QCOMPARE(item.size(), 1);
    QCOMPARE(backend.size(), 1);
    QCOMPARE(scheme.size(), 1);
    QCOMPARE(dismissible.size(), 1);
}

void SheetTest::itemDeletedTellsTheProperty()
{
    auto *item = new QQuickItem(find("home"));
    sheet()->setContentItem(item);
    QSignalSpy changed(sheet(), &Sheet::contentItemChanged);
    delete item;
    QCOMPARE(changed.size(), 1);
    QVERIFY(!sheet()->contentItem());
}

// the item of an open sheet is deleted (the backend says that its sheet went); the sheet
// then shows another item
void SheetTest::itemDeletedThenANewOne()
{
    auto *item = new QQuickItem(find("home"));
    sheet()->setContentItem(item);
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    delete item;
    QVERIFY(!sheet()->contentItem());
    first->go();
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "closed" }));
    sheet()->setContentItem(form());
    const std::shared_ptr<Record> second = TestSheetBackend::install(sheet());
    sheet()->open();
    QVERIFY(sheet()->isOpened());
    QCOMPARE(second->shown.content.data(), form());
}

// bound in QML: dismissible to something of the app, colorScheme, and the reason as the
// handler's parameter
void SheetTest::fromQml()
{
    m_root->setProperty("dark", true);
    QCOMPARE(sheet()->colorScheme(), Qt::ColorScheme::Dark);
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QCOMPARE(backend->shown.colorScheme, Qt::ColorScheme::Dark);
    QVERIFY(backend->dismissible);
    m_root->setProperty("busy", true);
    QVERIFY(!sheet()->isDismissible());
    QVERIFY(!backend->dismissible);
    m_root->setProperty("busy", false);
    QVERIFY(backend->dismissible);
    backend->dismiss(Way::Swipe);
    QCOMPARE(m_root->property("lastReason").toInt(), int(Sheet::Swipe));
    QVERIFY(m_root->property("swiped").toBool());

    const std::shared_ptr<Record> second = TestSheetBackend::install(sheet());
    sheet()->open();
    sheet()->close();
    QCOMPARE(m_root->property("lastReason").toInt(), int(Sheet::Closed));
    QVERIFY(!m_root->property("swiped").toBool());
}

void SheetTest::countsFromTheNextOpening()
{
    const std::shared_ptr<Record> first = TestSheetBackend::install(sheet());
    sheet()->open();
    sheet()->setColorScheme(Qt::ColorScheme::Dark);
    sheet()->setBackend(Sheet::QtQuick);
    QCOMPARE(first->shown.colorScheme, Qt::ColorScheme::Unknown);
    QCOMPARE(first->hides, 0);
    sheet()->close();
    first->go();
    const std::shared_ptr<Record> second = TestSheetBackend::install(sheet());
    sheet()->open();
    QCOMPARE(second->shown.colorScheme, Qt::ColorScheme::Dark);
    sheet()->close();
    second->go();
    // and the backend that was asked for while the first was open: the Qt Quick one
    sheet()->open();
    QVERIFY(sheet()->isOpened());
    QVERIFY(pane());
}

// the backend's sheet went without a hide() and without a person: its item or its window
// was deleted, or the system took it away
void SheetTest::withdrawn()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    backend->go();
    QVERIFY(!sheet()->isOpened());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "closed" }));
    QCOMPARE(backend->hides, 0);
    QTRY_VERIFY(backend->dropped);
}

void SheetTest::itemChangedWhileOpen()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    sheet()->setContentItem(find("before"));
    QVERIFY(sheet()->isOpened());
    QVERIFY(told->isEmpty());
    QCOMPARE(backend->hides, 0);
    QCOMPARE(backend->shown.content.data(), form());
}

void SheetTest::deletedWhileOpen()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QStringList *told = follow(sheet());
    delete sheet();
    QCOMPARE(backend->hidesNow, 1);
    QVERIFY(backend->dropped);
    QVERIFY(told->isEmpty());
}

void SheetTest::deletedWhileClosing()
{
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    sheet()->close();
    QStringList *told = follow(sheet());
    delete sheet();
    QCOMPARE(backend->hidesNow, 1);
    QVERIFY(backend->dropped);
    QVERIFY(told->isEmpty());
}

void SheetTest::activeBackend_data()
{
    QTest::addColumn<Sheet::Backend>("asked");
    QTest::addColumn<Sheet::Backend>("active");
    QTest::newRow("Automatic") << Sheet::Automatic << Sheet::Native;
    QTest::newRow("Native") << Sheet::Native << Sheet::Native;
    QTest::newRow("QtQuick") << Sheet::QtQuick << Sheet::QtQuick;
}

void SheetTest::activeBackend()
{
    QFETCH(Sheet::Backend, asked);
    QFETCH(Sheet::Backend, active);
    QCOMPARE(sheet()->backend(), Sheet::Automatic);
    QCOMPARE(sheet()->activeBackend(), Sheet::Native);
    QSignalSpy changed(sheet(), &Sheet::activeBackendChanged);
    sheet()->setBackend(asked);
    QCOMPARE(sheet()->activeBackend(), active);
    QCOMPARE(changed.size(), active == Sheet::Native ? 0 : 1);
    sheet()->setBackend(Sheet::Automatic);
    QCOMPARE(sheet()->activeBackend(), Sheet::Native);
    QCOMPARE(changed.size(), active == Sheet::Native ? 0 : 2);
}

void SheetTest::withoutNativeSheet_data()
{
    QTest::addColumn<Sheet::Backend>("asked");
    QTest::newRow("Automatic") << Sheet::Automatic;
    QTest::newRow("Native") << Sheet::Native;
}

// this test runs on desktops, which have no native sheet: the app shows its own
void SheetTest::withoutNativeSheet()
{
    QFETCH(Sheet::Backend, asked);
    QVERIFY(!Sheet::nativeAvailable());
    sheet()->setBackend(asked);
    QStringList *told = follow(sheet());
    QTest::ignoreMessage(QtWarningMsg, "Sheet: the system has no sheet here, not shown");
    sheet()->open();
    QVERIFY(!sheet()->isOpened());
    QVERIFY(told->isEmpty());
    QCOMPARE(form()->parentItem(), find("home"));
    // and the item is not held
    const std::shared_ptr<Record> backend = TestSheetBackend::install(sheet());
    sheet()->open();
    QCOMPARE(backend->shows, 1);
}

void SheetTest::quickWithoutAWindow()
{
    QQuickItem loose;
    Sheet own;
    own.setBackend(Sheet::QtQuick);
    own.setContentItem(&loose);
    QTest::ignoreMessage(QtWarningMsg, "Sheet: not in a window of a QML engine, not shown");
    own.open();
    QVERIFY(!own.isOpened());
}

void SheetTest::quickShowsTheItemAtTheLowerEdge()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QVERIFY(sheet()->isOpened());
    QQuickItem *container = pane();
    QVERIFY(container);
    // as wide as the window, as high as the form asks to be, on the window's lower edge
    QCOMPARE(container->mapRectToScene(container->boundingRect()), QRectF(0, 580, 400, 120));
    QCOMPARE(form()->window(), m_view.get());
    QVERIFY(container->isAncestorOf(form()));
    QCOMPARE(form()->mapRectToScene(form()->boundingRect()), QRectF(0, 580, 400, 120));
    QVERIFY(itemNamed(m_view.get(), "sheetDim"));
    QCOMPARE(find("formList")->height(), 80.0);
}

void SheetTest::quickHeightAtEveryOpening()
{
    sheet()->setBackend(Sheet::QtQuick);
    for (int opening = 1; opening <= 3; ++opening) {
        sheet()->open();
        QCOMPARE(form()->size(), QSizeF(400, 120));
        QCOMPARE(pane()->mapRectToScene(pane()->boundingRect()), QRectF(0, 580, 400, 120));
        QCOMPARE(find("formList")->mapRectToScene(find("formList")->boundingRect()),
                 QRectF(0, 620, 400, 80));
        sheet()->close();
        QTRY_VERIFY(!pane());
        QCOMPARE(form()->size(), QSizeF(300, 120));
    }
}

void SheetTest::quickFollowsTheItemsHeight()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    form()->setProperty("rows", 200);
    QTRY_COMPARE(pane()->height(), 240.0);
    QCOMPARE(pane()->y(), 460.0);
    QCOMPARE(form()->height(), 240.0);
    form()->setProperty("rows", 80);
    QTRY_COMPARE(pane()->height(), 120.0);
}

// an item that asks for more than the window has gets the window, and scrolls
void SheetTest::quickTallItemGetsTheWindow()
{
    sheet()->setBackend(Sheet::QtQuick);
    form()->setProperty("rows", 2000);
    sheet()->open();
    QCOMPARE(pane()->mapRectToScene(pane()->boundingRect()), QRectF(0, 0, 400, 700));
    QCOMPARE(form()->height(), 700.0);
    QCOMPARE(find("formList")->height(), 660.0);
    QVERIFY(!find("formList")->property("atYEnd").toBool());
}

void SheetTest::quickGivesTheItemBack()
{
    QQuickItem *home = find("home");
    const QList<QQuickItem *> before = home->childItems();
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QStringList *told = follow(sheet());
    sheet()->close();
    // the pane goes when the call has returned to the event loop
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed" }));
    QTRY_COMPARE(*told, QStringList({ "not opened", "dismissed Closed", "closed" }));
    QCOMPARE(form()->parentItem(), home);
    QCOMPARE(home->childItems(), before);
    QCOMPARE(form()->position(), QPointF(7, 9));
    QCOMPARE(form()->size(), QSizeF(300, 120));
    QCOMPARE(form()->scale(), 1.0);
    QVERIFY(!form()->isVisible());
    QTRY_VERIFY(!pane());
}

void SheetTest::quickFocusInAndBack()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QVERIFY(find("formField")->hasActiveFocus());
    sheet()->close();
    QVERIFY(find("pageField")->hasActiveFocus());
    QTRY_VERIFY(!pane());
    QVERIFY(!find("formField")->hasActiveFocus());
}

// a person sends the Qt Quick backend's sheet away with a press beside it: it has gone when
// that is told
void SheetTest::quickOutsidePress()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QStringList *told = follow(sheet());
    // on the button of the page behind: the page does not hear of it
    QQuickItem *pageButton = find("pageButton");
    click(pageButton, pageButton->boundingRect().center());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed OutsidePress", "closed" }));
    QCOMPARE(m_root->property("pageClicks").toInt(), 0);
    QCOMPARE(form()->parentItem(), find("home"));
    QVERIFY(find("pageField")->hasActiveFocus());
    // the page is the page again
    QTRY_VERIFY(!pane());
    click(pageButton, pageButton->boundingRect().center());
    QCOMPARE(m_root->property("pageClicks").toInt(), 1);
}

void SheetTest::quickHeldOpen()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QStringList *told = follow(sheet());
    // held while it is open
    sheet()->setDismissible(false);
    QQuickItem *pageButton = find("pageButton");
    click(pageButton, pageButton->boundingRect().center());
    QVERIFY(told->isEmpty());
    QVERIFY(sheet()->isOpened());
    QCOMPARE(m_root->property("pageClicks").toInt(), 0);
    // and let go
    sheet()->setDismissible(true);
    click(pageButton, pageButton->boundingRect().center());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed OutsidePress", "closed" }));
}

void SheetTest::quickPressOnThePane()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QStringList *told = follow(sheet());
    // where the form has nothing that takes a press
    click(pane(), QPointF(300, 20));
    QVERIFY(told->isEmpty());
    QVERIFY(sheet()->isOpened());
}

// close() from a handler that runs while the sheet is being shown: the item gets the focus
// inside open()
void SheetTest::quickCloseInsideOpen()
{
    sheet()->setBackend(Sheet::QtQuick);
    QStringList *told = follow(sheet());
    connect(find("formField"), &QQuickItem::activeFocusChanged, this, [this] {
        if (find("formField")->hasActiveFocus())
            sheet()->close();
    });
    sheet()->open();
    QVERIFY(!sheet()->isOpened());
    QTRY_COMPARE(*told, QStringList({ "opened", "not opened", "dismissed Closed", "closed" }));
    QCOMPARE(form()->parentItem(), find("home"));
}

void SheetTest::quickOpenWhileClosing()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    sheet()->close();
    QStringList *told = follow(sheet());
    sheet()->open();
    QCOMPARE(*told, QStringList({ "opened" }));
    QVERIFY(pane());
    QVERIFY(pane()->isAncestorOf(form()));
    QCOMPARE(form()->size(), QSizeF(400, 120));
    // the pane of the first sheet is on its way out, and takes nothing with it
    QVERIFY(settled());
    QVERIFY(sheet()->isOpened());
    QVERIFY(pane()->isAncestorOf(form()));
    QCOMPARE(*told, QStringList({ "opened" }));
}

// from the handler of a person's dismissal: the item is back by then, and goes into the
// new sheet
void SheetTest::quickOpenFromDismissed()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QStringList *told = follow(sheet());
    bool again = false;
    connect(sheet(), &Sheet::dismissed, this, [&] {
        if (!std::exchange(again, true)) {
            QCOMPARE(form()->parentItem(), find("home"));
            sheet()->open();
        }
    });
    QQuickItem *pageButton = find("pageButton");
    click(pageButton, pageButton->boundingRect().center());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed OutsidePress", "opened" }));
    QVERIFY(sheet()->isOpened());
    QVERIFY(settled());
    QVERIFY(pane());
    QVERIFY(pane()->isAncestorOf(form()));
    QCOMPARE(form()->size(), QSizeF(400, 120));
}

void SheetTest::quickDeletedFromDismissed()
{
    QPointer<Sheet> shown(sheet());
    shown->setBackend(Sheet::QtQuick);
    shown->open();
    connect(shown, &Sheet::dismissed, this, [shown] { delete shown.data(); });
    QQuickItem *pageButton = find("pageButton");
    click(pageButton, pageButton->boundingRect().center());
    QVERIFY(!shown);
    QCOMPARE(form()->parentItem(), find("home"));
    QTRY_VERIFY(!pane());
}

void SheetTest::quickItemDeletedWhileOpen()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QStringList *told = follow(sheet());
    delete form();
    QTRY_COMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "closed" }));
    QTRY_VERIFY(!pane());
}

void SheetTest::quickSheetDeletedWhileOpen()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QStringList *told = follow(sheet());
    delete sheet();
    QVERIFY(told->isEmpty());
    QCOMPARE(form()->parentItem(), find("home"));
    QCOMPARE(form()->size(), QSizeF(300, 120));
    QTRY_VERIFY(!pane());
}

void SheetTest::quickWindowDeletedWhileOpen()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QPointer<Sheet> shown(sheet());
    QPointer<QQuickItem> root(m_root);
    // the view deletes the scene with it
    m_view.reset();
    m_root = nullptr;
    QVERIFY(!shown);
    QVERIFY(!root);
    QCoreApplication::processEvents();
}

// The window goes and the sheet stays (one that the app made in C++ and keeps): it could not
// stay open, and says so. (A sheet declared in QML goes with its scene.)
void SheetTest::quickWindowDeletedUnderASheetThatStays()
{
    Sheet kept(find("home"));
    kept.setBackend(Sheet::QtQuick);
    kept.setContentItem(form());
    kept.open();
    QVERIFY(kept.isOpened());
    QVERIFY(pane());
    QStringList *told = follow(&kept);
    // out of the scene, which the view deletes
    kept.setParent(nullptr);
    m_view.reset();
    m_root = nullptr;
    QTRY_COMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "closed" }));
    QVERIFY(!kept.isOpened());
    QVERIFY(!kept.contentItem());
}

void SheetTest::quickItemDeletedWhileClosing()
{
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QStringList *told = follow(sheet());
    sheet()->close();
    delete form();
    QTRY_COMPARE(*told, QStringList({ "not opened", "dismissed Closed", "closed" }));
    QVERIFY(settled());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed", "closed" }));
    QVERIFY(!pane());
}

// A box over a sheet: a press beside the box, also where the sheet lies, is the box's; when
// the box has gone the sheet is as it was and its field has the keys again.
void SheetTest::quickBoxOverASheet()
{
    GlassBox box(find("home"));
    box.setBackend(GlassBox::QtQuick);
    box.setContentItem(find("otherForm"));
    sheet()->setBackend(Sheet::QtQuick);
    sheet()->open();
    QVERIFY(find("formField")->hasActiveFocus());
    QStringList *told = follow(sheet());
    QSignalSpy boxDismissed(&box, &GlassBox::dismissed);
    QSignalSpy boxClosed(&box, &GlassBox::closed);
    box.open();
    QVERIFY(box.isOpened());
    QVERIFY(find("otherField")->hasActiveFocus());
    // on the sheet's pane, which lies under the box's dim
    click(pane(), QPointF(300, 100));
    QCOMPARE(boxDismissed.size(), 1);
    QCOMPARE(boxDismissed.at(0).at(0).toInt(), int(GlassBox::OutsidePress));
    QTRY_COMPARE(boxClosed.size(), 1);
    QVERIFY(told->isEmpty());
    QVERIFY(sheet()->isOpened());
    QVERIFY(find("formField")->hasActiveFocus());
    QCOMPARE(pane()->mapRectToScene(pane()->boundingRect()), QRectF(0, 580, 400, 120));
    // and the sheet is a sheet again: a press beside it sends it away
    QQuickItem *pageButton = find("pageButton");
    click(pageButton, pageButton->boundingRect().center());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed OutsidePress", "closed" }));
    QVERIFY(find("pageField")->hasActiveFocus());
}

void SheetTest::quickSheetOverABox()
{
    GlassBox box(find("home"));
    box.setBackend(GlassBox::QtQuick);
    box.setContentItem(find("otherForm"));
    box.open();
    QVERIFY(find("otherField")->hasActiveFocus());
    QSignalSpy boxDismissed(&box, &GlassBox::dismissed);
    sheet()->setBackend(Sheet::QtQuick);
    QStringList *told = follow(sheet());
    sheet()->open();
    QVERIFY(find("formField")->hasActiveFocus());
    // beside the sheet, on the box's pane
    QQuickItem *boxPane = itemNamed(m_view.get(), "glassBoxContainer");
    QVERIFY(boxPane);
    click(boxPane, QPointF(10, 10));
    QCOMPARE(*told, QStringList({ "opened", "not opened", "dismissed OutsidePress", "closed" }));
    QCOMPARE(boxDismissed.size(), 0);
    QVERIFY(box.isOpened());
    QVERIFY(find("otherField")->hasActiveFocus());
    box.close();
    QVERIFY(find("pageField")->hasActiveFocus());
}

// A sheet of the system that floats is shown smaller than it is laid out: the item is laid
// out for the window's size divided by the scale and drawn at the scale, which an item
// between the window and the app's item carries.
void SheetTest::windowShowsTheItemAtAScale()
{
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(400);
    QCOMPARE(window->size(), QSize(400, 120));
    QCOMPARE(form()->size(), QSizeF(400, 120));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->resize(200, 60);
    QTRY_COMPARE(form()->size(), QSizeF(200, 60));
    content.setShown(QSizeF(200, 60), 0.5);
    QCOMPARE(form()->size(), QSizeF(400, 120));
    QCOMPARE(form()->scale(), 1.0);
    QCOMPARE(form()->parentItem()->scale(), 0.5);
    QCOMPARE(form()->parentItem()->transformOrigin(), QQuickItem::TopLeft);
    // it covers the window, and its items lie where they show
    QCOMPARE(form()->mapRectToScene(form()->boundingRect()), QRectF(0, 0, 200, 60));
    QCOMPARE(find("formList")->mapRectToScene(find("formList")->boundingRect()),
             QRectF(0, 20, 200, 40));
    // a size the window gets later still reaches it, at the scale
    window->resize(300, 150);
    QTRY_COMPARE(form()->size(), QSizeF(600, 300));
    content.setShown(QSizeF(300, 150), 1);
    QCOMPARE(form()->size(), QSizeF(300, 150));
    QCOMPARE(content.implicitHeight(), 120.0);
}

// A native container sets its view's frame and says so at once; Qt's window hears of its new
// size when the call has returned to the event loop. The item is laid out for the size that
// was said, not once for the old window at the new scale and then again.
void SheetTest::windowLaysTheItemOutBeforeItHasTheSize()
{
    // outlives the hosting, which gives the item its former size back
    QList<QSizeF> sizes;
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(400);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    connect(form(), &QQuickItem::widthChanged, this, [&] { sizes << form()->size(); });
    connect(form(), &QQuickItem::heightChanged, this, [&] { sizes << form()->size(); });
    // the window is 400 x 120 still
    content.setShown(QSizeF(380, 114), 0.95);
    QCOMPARE(form()->size(), QSizeF(400, 120));
    QVERIFY(sizes.isEmpty());
    // the size arrives: nothing moves
    window->resize(380, 114);
    QVERIFY(settled());
    QCOMPARE(form()->size(), QSizeF(400, 120));
    QVERIFY(sizes.isEmpty());
    // to full size, said before the window has it
    content.setShown(QSizeF(400, 300), 1);
    QCOMPARE(form()->size(), QSizeF(400, 300));
    window->resize(400, 300);
    QVERIFY(settled());
    QCOMPARE(form()->size(), QSizeF(400, 300));
    QCOMPARE(sizes, QList<QSizeF>({ QSizeF(400, 300) }));
}

// the app's item keeps its own scale, while it is shown and afterwards
void SheetTest::windowLeavesTheItemsOwnScale()
{
    form()->setScale(1.5);
    form()->setTransformOrigin(QQuickItem::Bottom);
    {
        HostedContent content(form(), m_view.get());
        content.moveIntoWindow(400);
        content.setShown(QSizeF(360, 108), 0.9);
        QCOMPARE(form()->scale(), 1.5);
        QCOMPARE(form()->transformOrigin(), QQuickItem::Bottom);
        QCOMPARE(form()->parentItem()->scale(), 0.9);
    }
    QCOMPARE(form()->scale(), 1.5);
    QCOMPARE(form()->transformOrigin(), QQuickItem::Bottom);
    QCOMPARE(form()->parentItem(), find("home"));
    QCOMPARE(form()->size(), QSizeF(300, 120));
}

void SheetTest::scrollAt_data()
{
    QTest::addColumn<int>("windowHeight");
    QTest::addColumn<qreal>("contentY");
    QTest::addColumn<QPointF>("at");
    QTest::addColumn<int>("scroll");
    const int scrolls = HostedContent::Scrolls, back = HostedContent::ScrollsBack;
    // the form is a field 40 high over a list of 80; in a window 100 high the list has 60
    QTest::newRow("on the field") << 100 << 0.0 << QPointF(50, 20) << 0;
    QTest::newRow("list at its beginning") << 100 << 0.0 << QPointF(50, 70) << scrolls;
    QTest::newRow("list in the middle") << 100 << 10.0 << QPointF(50, 70) << (scrolls | back);
    QTest::newRow("list at its end") << 100 << 20.0 << QPointF(50, 70) << (scrolls | back);
    QTest::newRow("a list that fits") << 120 << 0.0 << QPointF(50, 70) << 0;
    QTest::newRow("beside the item") << 100 << 0.0 << QPointF(500, 70) << 0;
}

void SheetTest::scrollAt()
{
    QFETCH(int, windowHeight);
    QFETCH(qreal, contentY);
    QFETCH(QPointF, at);
    QFETCH(int, scroll);
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->resize(320, windowHeight);
    QTRY_COMPARE(form()->height(), qreal(windowHeight));
    find("formList")->setProperty("contentY", contentY);
    QTRY_COMPARE(find("formList")->property("contentY").toReal(), contentY);
    QCOMPARE(content.scrollAt(at), scroll);
}

// the point is one of the window, the list is laid out at the item's scale
void SheetTest::scrollAtAScale()
{
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    content.setShown(QSizeF(320, 50), 0.5);
    // laid out 640 x 100: the field down to 40 (20 in the window), the list has 60 for 80
    QCOMPARE(form()->size(), QSizeF(640, 100));
    QCOMPARE(find("formList")->height(), 60.0);
    QCOMPARE(content.scrollAt(QPointF(30, 10)), 0);
    QCOMPARE(content.scrollAt(QPointF(30, 30)), int(HostedContent::Scrolls));
    QCOMPARE(content.scrollAt(QPointF(30, 19)), 0);
    QCOMPARE(content.scrollAt(QPointF(30, 21)), int(HostedContent::Scrolls));
}

void SheetTest::scrollAtAListThatGoesSideways()
{
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->resize(320, 100);
    QTRY_COMPARE(form()->height(), 100.0);
    QQuickItem *list = find("formList");
    QCOMPARE(content.scrollAt(QPointF(50, 70)), int(HostedContent::Scrolls));
    const QMetaProperty direction =
            list->metaObject()->property(list->metaObject()->indexOfProperty("flickableDirection"));
    QVERIFY(direction.write(list, direction.enumerator().keyToValue("HorizontalFlick")));
    QCOMPARE(content.scrollAt(QPointF(50, 70)), 0);
}

// Where a list lies in what an app gives a sheet. Each item asks to be 200 high, is shown
// 320 x 200 and holds a list of 50 rows of 40; (160, 150) is on the list.
void SheetTest::scrollWhereTheListLies_data()
{
    QTest::addColumn<QByteArray>("qml");
    QTest::addColumn<int>("onTheList");
    const int scrolls = HostedContent::Scrolls;
    const QByteArray head = "import QtQuick\nimport QtQuick.Controls\nimport QtQuick.Layouts\n";
    const QByteArray rows = "model: 50; delegate: Item { width: 10; height: 40 }";
    // a Page holds its background after its content
    QTest::newRow("in a Page") << head + "Page { implicitHeight: 200; background: Rectangle {}\n"
            "ListView { anchors.fill: parent; " + rows + " } }" << scrolls;
    QTest::newRow("in a layout in a Pane")
            << head + "Pane { implicitHeight: 200; padding: 0; background: Rectangle {}\n"
            "ColumnLayout { anchors.fill: parent; spacing: 0\n"
            "Label { text: \"Title\"; Layout.preferredHeight: 40 }\n"
            "ListView { Layout.fillWidth: true; Layout.fillHeight: true; " + rows + " } } }"
            << scrolls;
    QTest::newRow("under a later sibling") << head + "Item { implicitHeight: 200\n"
            "ListView { anchors.fill: parent; " + rows + " }\n"
            "Rectangle { anchors.fill: parent; color: \"transparent\" } }" << scrolls;
    QTest::newRow("under a sibling with a higher z") << head + "Item { implicitHeight: 200\n"
            "Rectangle { anchors.fill: parent; z: 1; color: \"transparent\" }\n"
            "ListView { anchors.fill: parent; " + rows + " } }" << scrolls;
    QTest::newRow("in an item without a size") << head + "Item { implicitHeight: 200\n"
            "Item { ListView { width: 320; height: 200; " + rows + " } } }" << scrolls;
    QTest::newRow("a list that is hidden") << head + "Item { implicitHeight: 200\n"
            "ListView { anchors.fill: parent; visible: false; " + rows + " } }" << 0;
    QTest::newRow("a list in an item that clips, elsewhere")
            << head + "Item { implicitHeight: 200\n"
            "Item { width: 320; height: 100; clip: true\n"
            "ListView { width: 320; height: 200; " + rows + " } } }" << 0;
    QTest::newRow("a list that fits") << head + "Item { implicitHeight: 200\n"
            "ListView { anchors.fill: parent; model: 3\n"
            "delegate: Item { width: 10; height: 40 } } }"
            << 0;
}

void SheetTest::scrollWhereTheListLies()
{
    QFETCH(QByteArray, qml);
    QFETCH(int, onTheList);
    QQuickItem *item = make(qml);
    QVERIFY(item);
    HostedContent content(item, m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QTRY_COMPARE(item->size(), QSizeF(320, 200));
    QVERIFY(settled());
    QCOMPARE(content.scrollAt(QPointF(160, 150)), onTheList);
}

// a list in a page that scrolls itself: the drag would scroll one of them, and can go back
// while either of them can
void SheetTest::scrollOfNestedLists()
{
    QQuickItem *item = make("import QtQuick\n"
                            "Flickable { implicitHeight: 200; contentHeight: 1000\n"
                            "Flickable { objectName: \"inner\"; width: 320; height: 100\n"
                            "contentHeight: 500 }\n"
                            "Item { y: 100; width: 320; height: 900 } }");
    QVERIFY(item);
    QQuickItem *inner = item->findChild<QQuickItem *>(QStringLiteral("inner"));
    QVERIFY(inner);
    HostedContent content(item, m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QTRY_COMPARE(item->size(), QSizeF(320, 200));
    const int scrolls = HostedContent::Scrolls, back = HostedContent::ScrollsBack;
    QCOMPARE(content.scrollAt(QPointF(160, 50)), scrolls);
    inner->setProperty("contentY", 20);
    QCOMPARE(content.scrollAt(QPointF(160, 50)), scrolls | back);
    // below the inner one only the outer one scrolls
    QCOMPARE(content.scrollAt(QPointF(160, 150)), scrolls);
    inner->setProperty("contentY", 0);
    item->setProperty("contentY", 30);
    // the inner one has moved up with the outer one's content, and is still under the point
    QCOMPARE(content.scrollAt(QPointF(160, 50)), scrolls | back);
    QCOMPARE(content.scrollAt(QPointF(160, 150)), scrolls | back);
}

QTEST_MAIN(SheetTest)
#include "sheettest.moc"
