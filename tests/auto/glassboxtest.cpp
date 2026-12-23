// SPDX-License-Identifier: BSD-3-Clause
// GlassBox against a recording backend (testglassboxbackend.h), its Qt Quick backend in a
// window of the offscreen platform, and the hosting of an item in a window of its own
// (hostedcontent_p.h), which the native backend builds on. The box of the system's glass
// is tested by hand (tests/manual/dialogs.md).
#include "glassbox.h"
#include "hostedcontent_p.h"
#include "testglassboxbackend.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickView>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>

#include <qpa/qwindowsysteminterface.h>

#include <memory>

using namespace NativeExtras;

using Record = TestGlassBoxBackend::Record;

class GlassBoxTest : public QObject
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
    void outsidePress_data();
    void outsidePress();
    void outsidePressWhileClosing();
    void openWhileClosing();
    void openWhileClosingRefused();
    void openWhileClosingWithoutABackend();
    void openFromOpenedChanged_data();
    void openFromOpenedChanged();
    void openFromDismissed();
    void openFromClosed();
    void openFromWithdrawn();
    void closeFromOutsidePressed_data();
    void closeFromOutsidePressed();
    void deletedFromAHandler_data();
    void deletedFromAHandler();
    void openAndCloseInsideShow();
    void goneInsideShow();
    void secondBoxWithTheSameItem();
    void changeSignals();
    void itemDeletedTellsTheProperty();
    void colorSchemeFromQml();
    void countsFromTheNextOpening();
    void withdrawn();
    void itemChangedWhileOpen();
    void deletedWhileOpen();
    void deletedWhileClosing();
    void activeBackend_data();
    void activeBackend();
    void withoutNativeBox_data();
    void withoutNativeBox();

    // the Qt Quick backend
    void quickWhereDeclared_data();
    void quickWhereDeclared();
    void quickWithoutAWindow();
    void quickShowsTheItemInAPane();
    void quickHeightAtEveryOpening();
    void quickFollowsTheItemsHeight();
    void quickTallItemGetsTheRoom();
    void quickNarrowWindow();
    void quickNarrowWindowAtOpen();
    void quickHeightAfterAChangeWhileClosed();
    void quickGivesBackBindingsAndSizes();
    void quickItemWithoutAParent();
    void quickFormerParentDeletedWhileOpen();
    void quickSiblingsChangedWhileOpen();
    void quickItemMovedAwayWhileOpen();
    void quickFormerFocusItemDeletedWhileOpen();
    void quickTabStaysInTheBox();
    void quickCloseInsideOpen();
    void quickGivesTheItemBack();
    void quickFocusInAndBack();
    void quickBringsNoFocusToThePage();
    void quickStaysOpenWhenTheFocusMoves();
    void quickOutsidePress();
    void quickPressOnThePane();
    void quickOpenWhileClosing();
    void quickItemDeletedWhileOpen();
    void quickBoxDeletedWhileOpen();
    void quickWindowDeletedWhileOpen();

    // an item in a window of its own
    void windowHeightAtEveryHosting();
    void windowSizeReachesTheItem();
    void windowGivesTheItemBack();
    void windowFocusInAndBack();
    void windowKeepsTheFocusOfAnotherWindow();
    void windowReturnsTheFocusToTheContainerBelow();
    void windowReturnsTheFocusBelowAContainerThatWent();
    void windowFocusWhenTheLowerContainerGoesFirst();
    void windowFocusWhenBothCloseAtOnce();
    void windowFocusBelowAContainersOwnWindow();
    void windowGivesTheKeysOnWhenItGoes();
    void windowReturnsTheFocusNoWindowHas();
    void windowBringsNoFocusBack();
    void windowIsMarkedAsHosted();

private:
    template <typename T = QQuickItem>
    T *find(const char *name) const
    {
        return m_root->findChild<T *>(QLatin1String(name));
    }
    GlassBox *box() const { return m_root->findChild<GlassBox *>(); }
    QQuickItem *form() const { return find("form"); }
    QQuickItem *pane() const;
    QStringList *follow(GlassBox *box);
    bool stack(struct Stacked *stacked, bool upperOverLower);
    void click(QQuickItem *item, QPointF at);
    // one frame of the view is through: what a polish or a frame would move has moved
    bool aFrame()
    {
        QSignalSpy swapped(m_view.get(), &QQuickWindow::frameSwapped);
        m_view->update();
        return swapped.wait(2000);
    }
    // what the form asks to be high once its header counts
    static constexpr qreal shownHeight = 45 + 40 + 80 + 30;

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_root = nullptr;
    QStringList m_told;
};

// "home" is hidden, as a closed popup is to its item: nothing in it shows before it lies
// in the box, and a Page leaves a header that does not show out of its implicit height.
static const char *s_scene = R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Dialogs

Item {
    id: root

    property int pageClicks: 0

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
        y: 640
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
        Page {
            id: form

            objectName: "form"
            x: 7
            y: 9
            width: home.width
            header: Item {
                objectName: "formHeader"
                implicitHeight: 45
            }
            footer: Item {
                objectName: "formFooter"
                implicitHeight: 30
            }

            Column {
                TextField {
                    objectName: "formField"
                    width: 100
                    height: 40
                    focus: true
                }
                Item {
                    objectName: "formRest"
                    width: 10
                    height: 80
                }
            }
        }
        Item { objectName: "after" }

        GlassBox {
            contentItem: form
        }
    }
}
)";

void GlassBoxTest::initTestCase()
{
    QQuickStyle::setStyle(QStringLiteral("Basic"));
}

void GlassBoxTest::init()
{
    m_view = std::make_unique<QQuickView>();
    QQmlComponent component(m_view->engine());
    component.setData(s_scene, QUrl(QStringLiteral("glassbox.qml")));
    m_root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_root, qPrintable(component.errorString()));
    m_view->setContent(QUrl(QStringLiteral("glassbox.qml")), &component, m_root);
    m_view->show();
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    QVERIFY(box());
    QVERIFY(find("pageField")->hasActiveFocus());
    // hidden, the form leaves its header and its footer out
    QCOMPARE(form()->implicitHeight(), 40.0 + 80.0);
    m_told.clear();
}

void GlassBoxTest::cleanup()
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

QQuickItem *GlassBoxTest::pane() const
{
    return itemNamed(m_view.get(), "glassBoxContainer");
}

// what the box tells, in its order
QStringList *GlassBoxTest::follow(GlassBox *box)
{
    connect(box, &GlassBox::openedChanged, this, [this, box] {
        m_told << (box->isOpened() ? QStringLiteral("opened") : QStringLiteral("not opened"));
    });
    connect(box, &GlassBox::outsidePressed, this, [this] { m_told << QStringLiteral("outside"); });
    connect(box, &GlassBox::dismissed, this, [this](GlassBox::DismissReason reason) {
        m_told << QStringLiteral("dismissed ")
                          + QLatin1String(QMetaEnum::fromType<GlassBox::DismissReason>().valueToKey(
                                  reason));
    });
    connect(box, &GlassBox::closed, this, [this] { m_told << QStringLiteral("closed"); });
    return &m_told;
}

void GlassBoxTest::click(QQuickItem *item, QPointF at)
{
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, item->mapToScene(at).toPoint());
}

void GlassBoxTest::openShowsWhatItHolds()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    QStringList *told = follow(box());
    box()->setColorScheme(Qt::ColorScheme::Dark);
    box()->open();
    QCOMPARE(backend->shows, 1);
    QVERIFY(box()->isOpened());
    QCOMPARE(*told, QStringList({ "opened" }));
    QCOMPARE(backend->shown.content.data(), form());
    QCOMPARE(backend->shown.anchor.data(), find("home"));
    QCOMPARE(backend->shown.colorScheme, Qt::ColorScheme::Dark);
}

// A box declared in its own content, or in a popup that is closed, has ancestors that lie
// in no window.
void GlassBoxTest::anchorIsTheFirstAncestorInAWindow()
{
    QQuickItem loose;
    QQuickItem inLoose(&loose);
    loose.setParent(find("home"));
    GlassBox own(&inLoose);
    own.setContentItem(&loose);
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(&own);
    own.open();
    QCOMPARE(backend->shown.anchor.data(), find("home"));
    loose.setParent(nullptr);
}

void GlassBoxTest::openWhileOpen()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    box()->open();
    QCOMPARE(backend->shows, 1);
    QVERIFY(told->isEmpty());
}

void GlassBoxTest::withoutItem()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->setContentItem(nullptr);
    QTest::ignoreMessage(QtWarningMsg, "GlassBox: no contentItem, not shown");
    box()->open();
    QCOMPARE(backend->shows, 0);
    QVERIFY(!box()->isOpened());
}

void GlassBoxTest::refusedByTheBackend()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    backend->refuse = true;
    QStringList *told = follow(box());
    box()->open();
    QVERIFY(!box()->isOpened());
    QVERIFY(told->isEmpty());
    QVERIFY(backend->dropped);
    // the next one is a new backend
    const std::shared_ptr<Record> next = TestGlassBoxBackend::install(box());
    box()->open();
    QCOMPARE(next->shows, 1);
    QVERIFY(box()->isOpened());
}

void GlassBoxTest::closeTellsInOrder()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    box()->close();
    QVERIFY(!box()->isOpened());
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

void GlassBoxTest::closeWhileClosed()
{
    QStringList *told = follow(box());
    box()->close();
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    box()->close();
    box()->close();
    QCOMPARE(backend->hides, 1);
    QCOMPARE(*told, QStringList({ "opened", "not opened", "dismissed Closed" }));
}

void GlassBoxTest::outsidePress_data()
{
    QTest::addColumn<bool>("dismisses");
    QTest::addColumn<QStringList>("told");
    QTest::newRow("dismissOnOutsidePress")
            << true << QStringList({ "outside", "not opened", "dismissed OutsidePress" });
    QTest::newRow("only told") << false << QStringList({ "outside" });
}

void GlassBoxTest::outsidePress()
{
    QFETCH(bool, dismisses);
    QFETCH(QStringList, told);
    QVERIFY(box()->dismissOnOutsidePress());
    box()->setDismissOnOutsidePress(dismisses);
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *heard = follow(box());
    backend->pressOutside();
    QCOMPARE(*heard, told);
    QCOMPARE(box()->isOpened(), !dismisses);
    QCOMPARE(backend->hides, dismisses ? 1 : 0);
    QCOMPARE(backend->hidesNow, 0);
}

void GlassBoxTest::outsidePressWhileClosing()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    box()->close();
    QStringList *told = follow(box());
    backend->pressOutside();
    QVERIFY(told->isEmpty());
    QCOMPARE(backend->hides, 1);
}

// The box that is on its way out goes at once, without its closed(): the item may be the
// same, and the box is open again.
void GlassBoxTest::openWhileClosing()
{
    const std::shared_ptr<Record> first = TestGlassBoxBackend::install(box());
    box()->open();
    box()->close();
    const std::shared_ptr<Record> second = TestGlassBoxBackend::install(box());
    QStringList *told = follow(box());
    box()->open();
    QCOMPARE(first->hides, 2);
    QCOMPARE(first->hidesNow, 1);
    QVERIFY(first->dropped);
    QCOMPARE(second->shows, 1);
    QCOMPARE(*told, QStringList({ "opened" }));
    box()->close();
    second->go();
    QCOMPARE(*told, QStringList({ "opened", "not opened", "dismissed Closed", "closed" }));
}

// The box on its way out has gone for a new one that the backend then does not show: it is
// closed, and says so.
void GlassBoxTest::openWhileClosingRefused()
{
    const std::shared_ptr<Record> first = TestGlassBoxBackend::install(box());
    box()->open();
    box()->close();
    const std::shared_ptr<Record> second = TestGlassBoxBackend::install(box());
    second->refuse = true;
    QStringList *told = follow(box());
    box()->open();
    QVERIFY(!box()->isOpened());
    QCOMPARE(first->hidesNow, 1);
    QCOMPARE(*told, QStringList({ "closed" }));
    const std::shared_ptr<Record> third = TestGlassBoxBackend::install(box());
    box()->open();
    QCOMPARE(third->shows, 1);
}

// without a backend for the new one, the box on its way out goes on as it was
void GlassBoxTest::openWhileClosingWithoutABackend()
{
    const std::shared_ptr<Record> first = TestGlassBoxBackend::install(box());
    box()->open();
    box()->close();
    QStringList *told = follow(box());
    QTest::ignoreMessage(QtWarningMsg, "GlassBox: the system has no glass box here, not shown");
    box()->open();
    QVERIFY(!box()->isOpened());
    QCOMPARE(first->hides, 1);
    QCOMPARE(first->hidesNow, 0);
    QVERIFY(told->isEmpty());
    first->go();
    QCOMPARE(*told, QStringList({ "closed" }));
}

void GlassBoxTest::openFromOpenedChanged_data()
{
    QTest::addColumn<QString>("by");
    QTest::newRow("close()") << "close";
    QTest::newRow("a press beside it") << "press";
    QTest::newRow("a withdrawal") << "go";
}

// A handler of openedChanged that opens the box again: the box that went is not told any
// further, neither dismissed() nor closed() come after "opened".
void GlassBoxTest::openFromOpenedChanged()
{
    QFETCH(QString, by);
    const std::shared_ptr<Record> first = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    std::shared_ptr<Record> second;
    connect(box(), &GlassBox::openedChanged, this, [&] {
        if (!box()->isOpened() && !second) {
            second = TestGlassBoxBackend::install(box());
            box()->open();
        }
    });
    QStringList expected({ "not opened", "opened" });
    if (by == "close") {
        box()->close();
    } else if (by == "press") {
        first->pressOutside();
        expected.prepend(QStringLiteral("outside"));
    } else {
        first->go();
    }
    QVERIFY(box()->isOpened());
    QCOMPARE(*told, expected);
    QCOMPARE(second->shows, 1);
    QCOMPARE(second->hides, 0);
    QTRY_VERIFY(first->dropped);
    QCOMPARE(*told, expected);
}

void GlassBoxTest::openFromDismissed()
{
    const std::shared_ptr<Record> first = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    std::shared_ptr<Record> second;
    connect(box(), &GlassBox::dismissed, this, [&] {
        if (!second) {
            second = TestGlassBoxBackend::install(box());
            box()->open();
        }
    });
    box()->close();
    QVERIFY(box()->isOpened());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed", "opened" }));
    QCOMPARE(first->hides, 1);
    QCOMPARE(first->hidesNow, 1);
    QVERIFY(first->dropped);
    QCOMPARE(second->shows, 1);
    QCOMPARE(second->hides, 0);
}

// the backend's box went without a hide(): its item or its window was deleted, or the
// system took it away
void GlassBoxTest::withdrawn()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    backend->go();
    QVERIFY(!box()->isOpened());
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "closed" }));
    QCOMPARE(backend->hides, 0);
    QTRY_VERIFY(backend->dropped);
}

void GlassBoxTest::itemChangedWhileOpen()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    box()->setContentItem(find("before"));
    QVERIFY(box()->isOpened());
    QVERIFY(told->isEmpty());
    QCOMPARE(backend->hides, 0);
    QCOMPARE(backend->shown.content.data(), form());
}

void GlassBoxTest::deletedWhileOpen()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    delete box();
    QCOMPARE(backend->hidesNow, 1);
    QVERIFY(backend->dropped);
    QVERIFY(told->isEmpty());
}

void GlassBoxTest::deletedWhileClosing()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    box()->close();
    QStringList *told = follow(box());
    delete box();
    QCOMPARE(backend->hidesNow, 1);
    QVERIFY(backend->dropped);
    QVERIFY(told->isEmpty());
}

void GlassBoxTest::activeBackend_data()
{
    QTest::addColumn<GlassBox::Backend>("asked");
    QTest::addColumn<GlassBox::Backend>("active");
    QTest::newRow("Automatic") << GlassBox::Automatic << GlassBox::Native;
    QTest::newRow("Native") << GlassBox::Native << GlassBox::Native;
    QTest::newRow("QtQuick") << GlassBox::QtQuick << GlassBox::QtQuick;
}

void GlassBoxTest::activeBackend()
{
    QFETCH(GlassBox::Backend, asked);
    QFETCH(GlassBox::Backend, active);
    QCOMPARE(box()->backend(), GlassBox::Automatic);
    QCOMPARE(box()->activeBackend(), GlassBox::Native);
    QSignalSpy changed(box(), &GlassBox::activeBackendChanged);
    box()->setBackend(asked);
    QCOMPARE(box()->activeBackend(), active);
    QCOMPARE(changed.size(), active == GlassBox::Native ? 0 : 1);
}

void GlassBoxTest::withoutNativeBox_data()
{
    QTest::addColumn<GlassBox::Backend>("asked");
    QTest::newRow("Automatic") << GlassBox::Automatic;
    QTest::newRow("Native") << GlassBox::Native;
}

// this test runs on desktops, which have no glass: the app shows its own dialog
void GlassBoxTest::withoutNativeBox()
{
    QFETCH(GlassBox::Backend, asked);
    QVERIFY(!GlassBox::nativeAvailable());
    box()->setBackend(asked);
    QStringList *told = follow(box());
    QTest::ignoreMessage(QtWarningMsg, "GlassBox: the system has no glass box here, not shown");
    box()->open();
    QVERIFY(!box()->isOpened());
    QVERIFY(told->isEmpty());
    QCOMPARE(form()->parentItem(), find("home"));
}

void GlassBoxTest::quickShowsTheItemInAPane()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QVERIFY(box()->isOpened());
    QQuickItem *container = pane();
    QVERIFY(container);
    QVERIFY(itemNamed(m_view.get(), "glassBoxDim"));
    QVERIFY(container->isAncestorOf(form()));
    // as wide as the system's alerts, in the middle of the window
    QCOMPARE(container->width(), 320.0);
    QCOMPARE(container->height(), shownHeight);
    const QPointF middle = container->mapToScene(container->boundingRect().center());
    QVERIFY(qAbs(middle.x() - 200) <= 0.5);
    QVERIFY(qAbs(middle.y() - 350) <= 0.5);
    // the item fills it and shows
    QCOMPARE(form()->size(), container->size());
    QCOMPARE(form()->mapToItem(container, QPointF(0, 0)), QPointF(0, 0));
    QVERIFY(form()->isVisible());
    QCOMPARE(find("formFooter")->y(), shownHeight - 30);
}

// A hidden form asks for less than a shown one (no header, no footer). The pane and the
// item have the height the shown one asks for at every opening, not only at the first.
void GlassBoxTest::quickHeightAtEveryOpening()
{
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    for (int opening = 1; opening <= 4; ++opening) {
        QCOMPARE(form()->implicitHeight(), 40.0 + 80.0);
        box()->open();
        QVERIFY(pane());
        QCOMPARE(pane()->height(), shownHeight);
        QCOMPARE(form()->height(), shownHeight);
        QCOMPARE(find("formFooter")->y(), shownHeight - 30);
        // nor does a frame move it later
        QVERIFY(aFrame());
        QCOMPARE(pane()->height(), shownHeight);
        QCOMPARE(form()->height(), shownHeight);
        box()->close();
        QTRY_COMPARE(closed.size(), opening);
    }
}

void GlassBoxTest::quickFollowsTheItemsHeight()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    find("formRest")->setHeight(133);
    QTRY_COMPARE(pane()->height(), shownHeight + 53);
    QCOMPARE(form()->height(), shownHeight + 53);
    QCOMPARE(form()->width(), 320.0);
    find("formRest")->setHeight(80);
    QTRY_COMPARE(form()->height(), shownHeight);
}

// An item that asks for more than the window has gets the window's height less the margins,
// and has to scroll. At once: what a hidden item has not laid out yet (a Column says what it
// asks for only when it is polished) is settled before the box takes its height.
void GlassBoxTest::quickTallItemGetsTheRoom()
{
    box()->setBackend(GlassBox::QtQuick);
    find("formRest")->setHeight(2000);
    QCOMPARE(form()->implicitHeight(), 40.0 + 80.0);
    box()->open();
    QCOMPARE(pane()->height(), 700.0 - 2 * 16);
    QCOMPARE(form()->height(), 700.0 - 2 * 16);
    QCOMPARE(pane()->mapToScene(QPointF(0, 0)).y(), 16.0);
}

void GlassBoxTest::quickNarrowWindow()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    m_view->resize(300, 700);
    QTRY_COMPARE(pane()->width(), 300.0 - 2 * 16);
    QCOMPARE(form()->width(), 300.0 - 2 * 16);
}

// back to the former parent, before the same sibling, with its place, its size and the
// binding its width had
void GlassBoxTest::quickGivesTheItemBack()
{
    QQuickItem *home = find("home");
    const QList<QQuickItem *> before = home->childItems();
    QCOMPARE(before.indexOf(form()), 1);
    QCOMPARE(form()->size(), QSizeF(300, 120));
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    QCOMPARE(form()->width(), 320.0);
    QVERIFY(form()->parentItem() != home);
    box()->close();
    // still in the box until it has gone
    QVERIFY(form()->parentItem() != home);
    QTRY_COMPARE(closed.size(), 1);
    QCOMPARE(form()->parentItem(), home);
    QCOMPARE(home->childItems(), before);
    QCOMPARE(form()->position(), QPointF(7, 9));
    QCOMPARE(form()->size(), QSizeF(300, 120));
    QVERIFY(!form()->isVisible());
    // the height is the one it asks for again, the width follows its binding
    find("formRest")->setHeight(100);
    QTRY_COMPARE(form()->height(), 140.0);
    home->setWidth(280);
    QCOMPARE(form()->width(), 280.0);
    QTRY_VERIFY(!pane());
}

void GlassBoxTest::quickFocusInAndBack()
{
    QQuickItem *pageField = find("pageField");
    QQuickItem *formField = find("formField");
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    for (int opening = 1; opening <= 2; ++opening) {
        QVERIFY(pageField->hasActiveFocus());
        QVERIFY(!form()->hasFocus());
        box()->open();
        QVERIFY(formField->hasActiveFocus());
        QTest::keyClick(m_view.get(), Qt::Key_A);
        QCOMPARE(formField->property("text").toString(), QString(opening, QLatin1Char('a')));
        box()->close();
        // at once, as a native box gives the keyboard back while it fades
        QVERIFY(pageField->hasActiveFocus());
        QTRY_COMPARE(closed.size(), opening);
        QVERIFY(pageField->hasActiveFocus());
        // the form did not bring a focus of its own to the page
        QVERIFY(!form()->hasFocus());
    }
    QCOMPARE(pageField->property("text").toString(), QString());
}

// where nothing of the page had the focus, the form that comes back does not take it
void GlassBoxTest::quickBringsNoFocusToThePage()
{
    find("pageField")->setFocus(false);
    // a form that shows on the page, too
    find("home")->setVisible(true);
    QCOMPARE(m_view->activeFocusItem(), m_view->contentItem());
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    QVERIFY(find("formField")->hasActiveFocus());
    box()->close();
    QTRY_COMPARE(closed.size(), 1);
    QVERIFY(!form()->hasFocus());
    QCOMPARE(m_view->activeFocusItem(), m_view->contentItem());
}

// nothing but close(), a press beside the box and a loss of the item or the window closes it
void GlassBoxTest::quickStaysOpenWhenTheFocusMoves()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QStringList *told = follow(box());
    find("pageField")->forceActiveFocus();
    QQuickWindow other;
    other.show();
    other.requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(&other));
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    QVERIFY(aFrame());
    QVERIFY(box()->isOpened());
    QVERIFY(told->isEmpty());
    QVERIFY(pane());
    // and the focus is in the box again
    QVERIFY(find("formField")->hasActiveFocus());
}

void GlassBoxTest::quickOutsidePress()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->setDismissOnOutsidePress(false);
    box()->open();
    QStringList *told = follow(box());
    // on the button of the page behind: the page does not hear of it
    QQuickItem *pageButton = find("pageButton");
    click(pageButton, pageButton->boundingRect().center());
    QCOMPARE(*told, QStringList({ "outside" }));
    QCOMPARE(m_root->property("pageClicks").toInt(), 0);
    QVERIFY(box()->isOpened());

    box()->setDismissOnOutsidePress(true);
    click(pageButton, pageButton->boundingRect().center());
    QTRY_COMPARE(*told, QStringList({ "outside", "outside", "not opened",
                                      "dismissed OutsidePress", "closed" }));
    QCOMPARE(form()->parentItem(), find("home"));
    // the page is the page again
    QTRY_VERIFY(!pane());
    click(pageButton, pageButton->boundingRect().center());
    QCOMPARE(m_root->property("pageClicks").toInt(), 1);
}

void GlassBoxTest::quickPressOnThePane()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QStringList *told = follow(box());
    // where the form has nothing that takes a press
    click(pane(), QPointF(300, 100));
    QVERIFY(told->isEmpty());
    QVERIFY(box()->isOpened());
}

void GlassBoxTest::quickOpenWhileClosing()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QStringList *told = follow(box());
    box()->close();
    box()->open();
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed", "opened" }));
    QVERIFY(pane());
    QCOMPARE(pane()->height(), shownHeight);
    QCOMPARE(form()->height(), shownHeight);
    QVERIFY(find("formField")->hasActiveFocus());
    // past the turn of the event loop in which the first box would have told
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents();
    QVERIFY(aFrame());
    // one box, and no closed() of the first
    QCOMPARE(told->size(), 3);
    QVERIFY(box()->isOpened());
    QCOMPARE(pane()->height(), shownHeight);
    QVERIFY(pane()->isAncestorOf(form()));
}

void GlassBoxTest::quickItemDeletedWhileOpen()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QStringList *told = follow(box());
    delete form();
    QTRY_COMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "closed" }));
    QTRY_VERIFY(!pane());
    QVERIFY(find("pageField")->hasActiveFocus());
}

void GlassBoxTest::quickBoxDeletedWhileOpen()
{
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QVERIFY(pane());
    delete box();
    // at once
    QCOMPARE(form()->parentItem(), find("home"));
    QCOMPARE(form()->position(), QPointF(7, 9));
    QVERIFY(find("pageField")->hasActiveFocus());
    QTRY_VERIFY(!pane());
}

// the window the box is shown over goes, the box and its item stay
void GlassBoxTest::quickWindowDeletedWhileOpen()
{
    QQmlComponent component(m_view->engine());
    component.setData(s_scene, QUrl(QStringLiteral("glassbox.qml")));
    const std::unique_ptr<QQuickItem> root(qobject_cast<QQuickItem *>(component.create()));
    QVERIFY2(root, qPrintable(component.errorString()));
    auto window = std::make_unique<QQuickWindow>();
    root->setParentItem(window->contentItem());
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    auto *own = root->findChild<GlassBox *>();
    auto *ownForm = root->findChild<QQuickItem *>("form");
    own->setBackend(GlassBox::QtQuick);
    own->open();
    QVERIFY(own->isOpened());
    QVERIFY(itemNamed(window.get(), "glassBoxContainer"));
    QStringList *told = follow(own);
    window.reset();
    QTRY_COMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "closed" }));
    QCOMPARE(ownForm->parentItem(), root->findChild<QQuickItem *>("home"));
    QCOMPARE(ownForm->position(), QPointF(7, 9));
}

// The native backend's half that runs everywhere: the item in a transparent window of its
// own, which has the height the shown item asks for, at every hosting. (An item hosted a
// second time kept the height it asked for while it was hidden: the window was given the
// right height at once, before its size was connected to the item's.)
void GlassBoxTest::windowHeightAtEveryHosting()
{
    for (int hosting = 1; hosting <= 3; ++hosting) {
        QCOMPARE(form()->implicitHeight(), 40.0 + 80.0);
        HostedContent content(form(), m_view.get());
        QQuickWindow *window = content.moveIntoWindow(320);
        QVERIFY(window);
        QCOMPARE(window->objectName(), "nativeExtrasHostedContent");
        QCOMPARE(window->color(), QColor(Qt::transparent));
        QVERIFY(window->format().alphaBufferSize() > 0);
        QCOMPARE(content.implicitHeight(), shownHeight);
        QCOMPARE(window->size(), QSize(320, int(shownHeight)));
        QCOMPARE(form()->size(), QSizeF(320, shownHeight));
        QCOMPARE(find("formFooter")->y(), shownHeight - 30);
    }
}

// in both directions: the container gives the window a size, the item asks for another
void GlassBoxTest::windowSizeReachesTheItem()
{
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    // a Column says what it asks for when it is polished, which needs a window that shows
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QSignalSpy asked(&content, &HostedContent::implicitHeightChanged);
    window->resize(300, 150);
    QTRY_COMPARE(form()->size(), QSizeF(300, 150));
    QCOMPARE(asked.size(), 0);
    find("formRest")->setHeight(90);
    QTRY_VERIFY(asked.size() > 0);
    QCOMPARE(content.implicitHeight(), shownHeight + 10);
    // the window's size is the container's to set
    QCOMPARE(window->size(), QSize(300, 150));
}

void GlassBoxTest::windowGivesTheItemBack()
{
    QQuickItem *home = find("home");
    const QList<QQuickItem *> before = home->childItems();
    QPointer<QQuickWindow> window;
    {
        HostedContent content(form(), m_view.get());
        window = content.moveIntoWindow(320);
        QCOMPARE(form()->window(), window.data());
    }
    QCOMPARE(form()->parentItem(), home);
    QCOMPARE(home->childItems(), before);
    QCOMPARE(form()->position(), QPointF(7, 9));
    QCOMPARE(form()->size(), QSizeF(300, 120));
    // the window goes when the call has returned to the event loop
    QVERIFY(window);
    QTRY_VERIFY(!window);
}

void GlassBoxTest::openFromClosed()
{
    const std::shared_ptr<Record> first = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    std::shared_ptr<Record> second;
    connect(box(), &GlassBox::closed, this, [&] {
        if (!second) {
            second = TestGlassBoxBackend::install(box());
            box()->open();
        }
    });
    box()->close();
    first->go();
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Closed", "closed", "opened" }));
    QCOMPARE(second->shows, 1);
    QTRY_VERIFY(first->dropped);
    QVERIFY(box()->isOpened());
}

// the box is open again: no closed() for the one that was withdrawn
void GlassBoxTest::openFromWithdrawn()
{
    const std::shared_ptr<Record> first = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    std::shared_ptr<Record> second;
    connect(box(), &GlassBox::dismissed, this, [&](GlassBox::DismissReason reason) {
        if (reason == GlassBox::Withdrawn && !second) {
            second = TestGlassBoxBackend::install(box());
            box()->open();
        }
    });
    first->go();
    QCOMPARE(*told, QStringList({ "not opened", "dismissed Withdrawn", "opened" }));
    QVERIFY(box()->isOpened());
    QCOMPARE(second->shows, 1);
    QTRY_VERIFY(first->dropped);
    QCOMPARE(told->size(), 3);
}

void GlassBoxTest::closeFromOutsidePressed_data()
{
    QTest::addColumn<bool>("dismisses");
    QTest::newRow("dismissOnOutsidePress") << true;
    QTest::newRow("only told") << false;
}

// the app decides in its handler: one dismissal, by close()
void GlassBoxTest::closeFromOutsidePressed()
{
    QFETCH(bool, dismisses);
    box()->setDismissOnOutsidePress(dismisses);
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    box()->open();
    QStringList *told = follow(box());
    connect(box(), &GlassBox::outsidePressed, box(), &GlassBox::close);
    backend->pressOutside();
    QCOMPARE(*told, QStringList({ "outside", "not opened", "dismissed Closed" }));
    QCOMPARE(backend->hides, 1);
    backend->go();
    QCOMPARE(told->last(), "closed");
    QCOMPARE(told->size(), 4);
}

void GlassBoxTest::deletedFromAHandler_data()
{
    QTest::addColumn<QString>("handler");
    QTest::newRow("outsidePressed") << "outsidePressed";
    QTest::newRow("dismissed") << "dismissed";
    QTest::newRow("closed") << "closed";
}

void GlassBoxTest::deletedFromAHandler()
{
    QFETCH(QString, handler);
    QPointer<GlassBox> shown(box());
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(shown);
    shown->open();
    const auto destroy = [shown] { delete shown.data(); };
    if (handler == "outsidePressed")
        connect(shown, &GlassBox::outsidePressed, this, destroy);
    else if (handler == "dismissed")
        connect(shown, &GlassBox::dismissed, this, destroy);
    else
        connect(shown, &GlassBox::closed, this, destroy);
    backend->pressOutside();
    if (handler == "closed") {
        QVERIFY(shown);
        QCOMPARE(backend->hidesNow, 0);
        backend->go();
    } else {
        QCOMPARE(backend->hidesNow, 1);
    }
    QVERIFY(!shown);
    QTRY_VERIFY(backend->dropped);
}

// What runs while the backend shows the box (the item gets the focus there) finds the box
// as good as open: another open() is nothing, a close() closes it.
void GlassBoxTest::openAndCloseInsideShow()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    QStringList *told = follow(box());
    backend->duringShow = [this] { box()->open(); };
    box()->open();
    QCOMPARE(backend->shows, 1);
    QVERIFY(!backend->dropped);
    QVERIFY(box()->isOpened());
    QCOMPARE(*told, QStringList({ "opened" }));
    box()->close();
    backend->go();
    told->clear();

    const std::shared_ptr<Record> second = TestGlassBoxBackend::install(box());
    second->duringShow = [this] { box()->close(); };
    box()->open();
    QVERIFY(!box()->isOpened());
    QCOMPARE(*told, QStringList({ "opened", "not opened", "dismissed Closed" }));
    QCOMPARE(second->hides, 1);
    QCOMPARE(second->hidesNow, 0);
}

// the backend's box went while it was being shown
void GlassBoxTest::goneInsideShow()
{
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    QStringList *told = follow(box());
    backend->duringShow = [backend] { backend->go(); };
    box()->open();
    QVERIFY(!box()->isOpened());
    QVERIFY(told->isEmpty());
    QTRY_VERIFY(backend->dropped);
    // and the item is free for the next opening
    const std::shared_ptr<Record> next = TestGlassBoxBackend::install(box());
    box()->open();
    QCOMPARE(next->shows, 1);
}

// one item is in one container at a time, also while that one is on its way out
void GlassBoxTest::secondBoxWithTheSameItem()
{
    GlassBox other(find("home"));
    other.setContentItem(form());
    const std::shared_ptr<Record> first = TestGlassBoxBackend::install(box());
    const std::shared_ptr<Record> second = TestGlassBoxBackend::install(&other);
    box()->open();
    QTest::ignoreMessage(QtWarningMsg, "GlassBox: contentItem is in another container, not shown");
    other.open();
    QVERIFY(!other.isOpened());
    box()->close();
    QTest::ignoreMessage(QtWarningMsg, "GlassBox: contentItem is in another container, not shown");
    other.open();
    QCOMPARE(second->shows, 0);
    first->go();
    other.open();
    QVERIFY(other.isOpened());
    QCOMPARE(second->shows, 1);
    // and the first one is refused now
    QTest::ignoreMessage(QtWarningMsg, "GlassBox: contentItem is in another container, not shown");
    box()->open();
    QVERIFY(!box()->isOpened());
}

void GlassBoxTest::changeSignals()
{
    QSignalSpy item(box(), &GlassBox::contentItemChanged);
    QSignalSpy backend(box(), &GlassBox::backendChanged);
    QSignalSpy scheme(box(), &GlassBox::colorSchemeChanged);
    QSignalSpy outside(box(), &GlassBox::dismissOnOutsidePressChanged);
    QCOMPARE(box()->colorScheme(), Qt::ColorScheme::Unknown);
    for (int round = 0; round < 2; ++round) {
        box()->setContentItem(find("before"));
        box()->setBackend(GlassBox::QtQuick);
        box()->setColorScheme(Qt::ColorScheme::Light);
        box()->setDismissOnOutsidePress(false);
        QCOMPARE(item.size(), 1);
        QCOMPARE(backend.size(), 1);
        QCOMPARE(scheme.size(), 1);
        QCOMPARE(outside.size(), 1);
    }
    QCOMPARE(box()->contentItem(), find("before"));
    QCOMPARE(box()->colorScheme(), Qt::ColorScheme::Light);
}

void GlassBoxTest::itemDeletedTellsTheProperty()
{
    QSignalSpy changed(box(), &GlassBox::contentItemChanged);
    delete form();
    QCOMPARE(changed.size(), 1);
    QCOMPARE(box()->contentItem(), nullptr);
    // an item that is no longer the box's tells nothing
    QQuickItem *before = find("before");
    box()->setContentItem(before);
    box()->setContentItem(nullptr);
    changed.clear();
    delete before;
    QCOMPARE(changed.size(), 0);
}

void GlassBoxTest::colorSchemeFromQml()
{
    QQmlComponent component(m_view->engine());
    component.setData(R"(
import QtQuick
import NativeExtras.Dialogs

Item {
    GlassBox { objectName: "system" }
    GlassBox { objectName: "dark"; colorScheme: Qt.ColorScheme.Dark }
    GlassBox { objectName: "styleHints"; colorScheme: Application.styleHints.colorScheme }
}
)", QUrl(QStringLiteral("scheme.qml")));
    const std::unique_ptr<QObject> root(component.create());
    QVERIFY2(root, qPrintable(component.errorString()));
    QCOMPARE(root->findChild<GlassBox *>("system")->colorScheme(), Qt::ColorScheme::Unknown);
    QCOMPARE(root->findChild<GlassBox *>("dark")->colorScheme(), Qt::ColorScheme::Dark);
    QCOMPARE(root->findChild<GlassBox *>("styleHints")->colorScheme(),
             QGuiApplication::styleHints()->colorScheme());
}

// a change of the item, the backend or the color scheme while the box is open
void GlassBoxTest::countsFromTheNextOpening()
{
    QQuickItem *other = find("after");
    other->setImplicitHeight(50);
    const std::shared_ptr<Record> backend = TestGlassBoxBackend::install(box());
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    box()->setContentItem(other);
    box()->setColorScheme(Qt::ColorScheme::Dark);
    box()->setBackend(GlassBox::QtQuick);
    QCOMPARE(backend->shown.content.data(), form());
    QCOMPARE(backend->shown.colorScheme, Qt::ColorScheme::Unknown);
    QVERIFY(!pane());
    box()->close();
    backend->go();
    QCOMPARE(closed.size(), 1);
    // the next one is of the Qt Quick backend and shows the other item
    box()->open();
    QVERIFY(box()->isOpened());
    QVERIFY(pane());
    QVERIFY(pane()->isAncestorOf(other));
    QCOMPARE(pane()->height(), 50.0);
    QCOMPARE(form()->parentItem(), find("home"));
}

// A box declared in a Page of Qt Quick Controls is a child of the page's content item, which
// Qt Quick Controls makes in C++ and which has no QML context; one declared in the content of
// a popup that is closed has ancestors in no window. The pane is made by the box's own engine,
// over the window further up.
void GlassBoxTest::quickWhereDeclared_data()
{
    QTest::addColumn<QByteArray>("scene");
    QTest::newRow("in a Page") << QByteArray(R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Dialogs

Page {
    width: 300
    height: 300

    Item {
        visible: false

        Item {
            id: content

            objectName: "declaredContent"
            implicitHeight: 50
        }
    }
    GlassBox {
        objectName: "declared"
        contentItem: content
    }
}
)");
    QTest::newRow("in the content of a closed Popup") << QByteArray(R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Dialogs

Item {
    width: 300
    height: 300

    Popup {
        Item {
            Item {
                id: content

                objectName: "declaredContent"
                implicitHeight: 50
            }
            GlassBox {
                objectName: "declared"
                contentItem: content
            }
        }
    }
}
)");
}

void GlassBoxTest::quickWhereDeclared()
{
    QFETCH(QByteArray, scene);
    QQmlComponent component(m_view->engine());
    component.setData(scene, QUrl(QStringLiteral("declared.qml")));
    std::unique_ptr<QQuickItem> holder(qobject_cast<QQuickItem *>(component.create()));
    QVERIFY2(holder, qPrintable(component.errorString()));
    holder->setParentItem(m_root);
    auto *declared = holder->findChild<GlassBox *>(QStringLiteral("declared"));
    QVERIFY(declared);
    QQuickItem *content = declared->contentItem();
    QVERIFY(content);
    declared->setBackend(GlassBox::QtQuick);
    declared->open();
    QVERIFY(declared->isOpened());
    QVERIFY(pane());
    QVERIFY(pane()->isAncestorOf(content));
    QCOMPARE(content->size(), QSizeF(320, 50));
    declared->close();
    QTRY_VERIFY(!pane());
}

void GlassBoxTest::quickWithoutAWindow()
{
    GlassBox loose;
    loose.setContentItem(form());
    loose.setBackend(GlassBox::QtQuick);
    QStringList *told = follow(&loose);
    QTest::ignoreMessage(QtWarningMsg, "GlassBox: not in a window of a QML engine, not shown");
    loose.open();
    QVERIFY(!loose.isOpened());
    QVERIFY(told->isEmpty());
    QCOMPARE(form()->parentItem(), find("home"));
    // the item is free for a box that has a window
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QVERIFY(box()->isOpened());
}

void GlassBoxTest::quickNarrowWindowAtOpen()
{
    m_view->resize(300, 700);
    QTRY_COMPARE(m_view->contentItem()->width(), 300.0);
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QCOMPARE(pane()->width(), 300.0 - 2 * 16);
    QCOMPARE(form()->width(), 300.0 - 2 * 16);
    QCOMPARE(pane()->height(), shownHeight);
}

// what changed in the item while it lay hidden counts at the next opening, at once
void GlassBoxTest::quickHeightAfterAChangeWhileClosed()
{
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    QCOMPARE(pane()->height(), shownHeight);
    box()->close();
    QTRY_COMPARE(closed.size(), 1);
    find("formRest")->setHeight(133);
    box()->open();
    QCOMPARE(pane()->height(), shownHeight + 53);
    QCOMPARE(form()->height(), shownHeight + 53);
    QVERIFY(aFrame());
    QCOMPARE(pane()->height(), shownHeight + 53);
}

// bindings on x, y and height come back as the one on the width does; an explicit size comes
// back as a size
void GlassBoxTest::quickGivesBackBindingsAndSizes()
{
    QQuickItem *home = find("home");
    QQuickItem *item = find("after");
    item->setImplicitHeight(50);
    item->bindableX().setBinding(
            Qt::makePropertyBinding([home] { return home->bindableWidth().value() / 10; }));
    item->bindableY().setBinding(
            Qt::makePropertyBinding([home] { return home->bindableHeight().value() / 4; }));
    item->bindableHeight().setBinding(
            Qt::makePropertyBinding([home] { return home->bindableHeight().value() / 2; }));
    item->setWidth(77);
    QCOMPARE(item->position(), QPointF(30, 100));
    QCOMPARE(item->size(), QSizeF(77, 200));
    box()->setContentItem(item);
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    QCOMPARE(item->size(), QSizeF(320, 50));
    QCOMPARE(item->mapToItem(pane(), QPointF(0, 0)), QPointF(0, 0));
    box()->close();
    QTRY_COMPARE(closed.size(), 1);
    QCOMPARE(item->position(), QPointF(30, 100));
    QCOMPARE(item->size(), QSizeF(77, 200));
    home->setWidth(200);
    home->setHeight(300);
    QCOMPARE(item->position(), QPointF(20, 75));
    QCOMPARE(item->size(), QSizeF(77, 150));
    // the explicit width is one still: it does not follow what the item asks for
    item->setImplicitWidth(90);
    QCOMPARE(item->width(), 77.0);

    // An explicit size that equals the one the item asks for cannot be told from none
    // (QQuickItem does not say), and comes back as none: it follows the implicit size.
    QQuickItem *same = find("before");
    same->setImplicitWidth(60);
    same->setImplicitHeight(40);
    same->setSize(QSizeF(60, 40));
    {
        HostedContent content(same, m_view.get());
        content.moveIntoWindow(320);
        QCOMPARE(same->size(), QSizeF(320, 40));
    }
    QCOMPARE(same->size(), QSizeF(60, 40));
    same->setImplicitWidth(70);
    same->setImplicitHeight(45);
    QCOMPARE(same->size(), QSizeF(70, 45));
}

void GlassBoxTest::quickItemWithoutAParent()
{
    QQuickItem loose;
    loose.setImplicitHeight(60);
    box()->setContentItem(&loose);
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    QVERIFY(pane()->isAncestorOf(&loose));
    QCOMPARE(loose.size(), QSizeF(320, 60));
    box()->close();
    QTRY_COMPARE(closed.size(), 1);
    QCOMPARE(loose.parentItem(), nullptr);
    QCOMPARE(loose.window(), nullptr);
    box()->setContentItem(nullptr);
}

void GlassBoxTest::quickFormerParentDeletedWhileOpen()
{
    auto *shelf = new QQuickItem(m_root);
    QQuickItem item;
    item.setParentItem(shelf);
    item.setImplicitHeight(60);
    box()->setContentItem(&item);
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    delete shelf;
    QVERIFY(box()->isOpened());
    box()->close();
    QTRY_COMPARE(closed.size(), 1);
    QCOMPARE(item.parentItem(), nullptr);
    box()->setContentItem(nullptr);
}

// the sibling the item lay before is gone, or lies elsewhere: the item comes back as the
// last of its parent
void GlassBoxTest::quickSiblingsChangedWhileOpen()
{
    QQuickItem *home = find("home");
    QQuickItem *after = find("after");
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    after->setParentItem(m_root);
    auto *late = new QQuickItem(home);
    box()->close();
    QTRY_COMPARE(closed.size(), 1);
    QCOMPARE(home->childItems().last(), form());
    QCOMPARE(form()->position(), QPointF(7, 9));

    // now `late` is the next one, and is deleted
    late->stackAfter(form());
    QCOMPARE(home->childItems().last(), late);
    box()->open();
    delete late;
    box()->close();
    QTRY_COMPARE(closed.size(), 2);
    QCOMPARE(home->childItems().last(), form());
    QCOMPARE(form()->parentItem(), home);
}

// an item the app took out of the box itself stays where the app put it
void GlassBoxTest::quickItemMovedAwayWhileOpen()
{
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    form()->setParentItem(m_root);
    form()->setPosition(QPointF(3, 4));
    box()->close();
    QTRY_COMPARE(closed.size(), 1);
    QCOMPARE(form()->parentItem(), m_root);
    QCOMPARE(form()->position(), QPointF(3, 4));
    QTRY_VERIFY(!pane());
}

void GlassBoxTest::quickFormerFocusItemDeletedWhileOpen()
{
    box()->setBackend(GlassBox::QtQuick);
    QSignalSpy closed(box(), &GlassBox::closed);
    box()->open();
    delete find("pageField");
    box()->close();
    QTRY_COMPARE(closed.size(), 1);
    QCOMPARE(form()->parentItem(), find("home"));
    QVERIFY(!find("formField")->hasActiveFocus());
}

// Tab does not walk to the items behind the dim
void GlassBoxTest::quickTabStaysInTheBox()
{
    QQuickItem *formField = find("formField");
    box()->setBackend(GlassBox::QtQuick);
    box()->open();
    QVERIFY(formField->hasActiveFocus());
    QTest::keyClick(m_view.get(), Qt::Key_Tab);
    QTRY_VERIFY(formField->hasActiveFocus());
    QVERIFY(!find("pageField")->hasActiveFocus());
    QVERIFY(!find("pageButton")->hasActiveFocus());
    QTest::keyClick(m_view.get(), Qt::Key_Backtab);
    QTRY_VERIFY(formField->hasActiveFocus());
    QVERIFY(box()->isOpened());
    // the app cannot take it out either, while the box is open
    find("pageField")->forceActiveFocus();
    QTRY_VERIFY(formField->hasActiveFocus());
}

// a close() from a handler that runs while the item gets the focus, inside open()
void GlassBoxTest::quickCloseInsideOpen()
{
    box()->setBackend(GlassBox::QtQuick);
    QStringList *told = follow(box());
    bool once = false;
    connect(find("formField"), &QQuickItem::activeFocusChanged, this, [&] {
        if (!std::exchange(once, true))
            box()->close();
    });
    box()->open();
    QVERIFY(once);
    QVERIFY(!box()->isOpened());
    QCOMPARE(told->mid(0, 3), QStringList({ "opened", "not opened", "dismissed Closed" }));
    QTRY_COMPARE(told->size(), 4);
    QCOMPARE(told->last(), "closed");
    QCOMPARE(form()->parentItem(), find("home"));
}

void GlassBoxTest::windowFocusInAndBack()
{
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    content.takeFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), window);
    QVERIFY(find("formField")->hasActiveFocus());
    content.returnFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
    QVERIFY(find("pageField")->hasActiveFocus());
}

// a window that got the focus in the meantime, a second box's say, keeps it
void GlassBoxTest::windowKeepsTheFocusOfAnotherWindow()
{
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    content.takeFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), window);
    QQuickWindow other;
    other.show();
    other.requestActivate();
    QTRY_COMPARE(QGuiApplication::focusWindow(), &other);
    content.returnFocus();
    QCoreApplication::processEvents();
    QVERIFY(aFrame());
    QCOMPARE(QGuiApplication::focusWindow(), &other);
}

// A container over a container (a picker opened from a form that is itself in a box, a box
// over a sheet): when the upper one goes, the window of the lower one has the keys again,
// not the app's window under both.
void GlassBoxTest::windowReturnsTheFocusToTheContainerBelow()
{
    HostedContent lower(form(), m_view.get());
    QQuickWindow *lowerWindow = lower.moveIntoWindow(320);
    lowerWindow->show();
    QVERIFY(QTest::qWaitForWindowExposed(lowerWindow));
    lower.takeFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), lowerWindow);
    {
        HostedContent upper(find("before"), m_view.get());
        QQuickWindow *upperWindow = upper.moveIntoWindow(320);
        upperWindow->show();
        QVERIFY(QTest::qWaitForWindowExposed(upperWindow));
        upper.takeFocus();
        QTRY_COMPARE(QGuiApplication::focusWindow(), upperWindow);
        upper.returnFocus();
        QTRY_COMPARE(QGuiApplication::focusWindow(), lowerWindow);
        QVERIFY(find("formField")->hasActiveFocus());
    }
    lower.returnFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
    QVERIFY(find("pageField")->hasActiveFocus());
}

// the lower container went while the upper one was open: the app's window has the keys
void GlassBoxTest::windowReturnsTheFocusBelowAContainerThatWent()
{
    auto lower = std::make_unique<HostedContent>(form(), m_view.get());
    QQuickWindow *lowerWindow = lower->moveIntoWindow(320);
    lowerWindow->show();
    QVERIFY(QTest::qWaitForWindowExposed(lowerWindow));
    lower->takeFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), lowerWindow);
    HostedContent upper(find("before"), m_view.get());
    QQuickWindow *upperWindow = upper.moveIntoWindow(320);
    upperWindow->show();
    QVERIFY(QTest::qWaitForWindowExposed(upperWindow));
    upper.takeFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), upperWindow);
    // hidden at once, deleted when the call has returned to the event loop: both cases
    QPointer<QQuickWindow> gone(lowerWindow);
    lower.reset();
    upper.returnFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
    QTRY_VERIFY(!gone);
    upper.takeFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), upperWindow);
    upper.returnFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
}

// two containers, the upper one with the keys, shown in windows of their own
struct Stacked
{
    std::unique_ptr<HostedContent> lower;
    std::unique_ptr<HostedContent> upper;
    QQuickWindow *lowerWindow = nullptr;
    QQuickWindow *upperWindow = nullptr;
};

bool GlassBoxTest::stack(Stacked *stacked, bool upperOverLower)
{
    stacked->lower = std::make_unique<HostedContent>(form(), m_view.get());
    stacked->lowerWindow = stacked->lower->moveIntoWindow(320);
    stacked->lowerWindow->show();
    if (!QTest::qWaitForWindowExposed(stacked->lowerWindow))
        return false;
    stacked->lower->takeFocus();
    if (!QTest::qWaitFor([&] { return QGuiApplication::focusWindow() == stacked->lowerWindow; }))
        return false;
    // an object declared in the lower container's item is shown over that item's window
    stacked->upper = std::make_unique<HostedContent>(
            find("before"), upperOverLower ? stacked->lowerWindow : m_view.get());
    stacked->upperWindow = stacked->upper->moveIntoWindow(320);
    stacked->upperWindow->show();
    if (!QTest::qWaitForWindowExposed(stacked->upperWindow))
        return false;
    stacked->upper->takeFocus();
    return QTest::qWaitFor([&] { return QGuiApplication::focusWindow() == stacked->upperWindow; });
}

// The lower container closes while the upper one is open, and takes the upper one with it
// (a sheet that is closed under a box): the keys end with the app's window, not with the
// lower container's window, which is about to go.
void GlassBoxTest::windowFocusWhenTheLowerContainerGoesFirst()
{
    Stacked stacked;
    QVERIFY(stack(&stacked, false));
    stacked.lower->returnFocus();
    // the upper one has the keys: nothing moves yet
    QCoreApplication::processEvents();
    QCOMPARE(QGuiApplication::focusWindow(), stacked.upperWindow);
    stacked.upper->returnFocus();
    // while both are still there: not to the lower one's window on the way
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
    stacked.upper.reset();
    stacked.lower.reset();
    QVERIFY(aFrame());
    QCOMPARE(QGuiApplication::focusWindow(), m_view.get());
    QVERIFY(find("pageField")->hasActiveFocus());
}

// Both close in one handler, the upper one first: Qt says which window has the keys only
// when the handler has returned, and the lower one must not judge by the old answer.
void GlassBoxTest::windowFocusWhenBothCloseAtOnce()
{
    Stacked stacked;
    QVERIFY(stack(&stacked, false));
    stacked.upper->returnFocus();
    stacked.lower->returnFocus();
    // while both are still there, as they are while they go from the screen
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
    QVERIFY(aFrame());
    QCOMPARE(QGuiApplication::focusWindow(), m_view.get());
    stacked.upper.reset();
    stacked.lower.reset();
    QVERIFY(aFrame());
    QCOMPARE(QGuiApplication::focusWindow(), m_view.get());
}

// the upper container belongs to the lower one's window, which has gone when it closes
void GlassBoxTest::windowFocusBelowAContainersOwnWindow()
{
    Stacked stacked;
    QVERIFY(stack(&stacked, true));
    stacked.lower.reset();
    stacked.upper->returnFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
    QVERIFY(aFrame());
    QCOMPARE(QGuiApplication::focusWindow(), m_view.get());
}

// a window that goes with the keys, without a word before, gives them on
void GlassBoxTest::windowGivesTheKeysOnWhenItGoes()
{
    Stacked stacked;
    QVERIFY(stack(&stacked, false));
    stacked.upper.reset();
    QTRY_COMPARE(QGuiApplication::focusWindow(), stacked.lowerWindow);
    stacked.lower.reset();
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
}

// a container that the system took away has taken the focus with it: no window has it
void GlassBoxTest::windowReturnsTheFocusNoWindowHas()
{
    HostedContent content(form(), m_view.get());
    QQuickWindow *window = content.moveIntoWindow(320);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    content.takeFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), window);
    QWindowSystemInterface::handleFocusWindowChanged(nullptr);
    QCoreApplication::processEvents();
    QCOMPARE(QGuiApplication::focusWindow(), nullptr);
    content.returnFocus();
    QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
}

// The item got `focus` in its own window. Back at a hidden parent in a window where nothing
// had the focus, it must not have the window's keys: a field no one sees would get them.
void GlassBoxTest::windowBringsNoFocusBack()
{
    find("pageField")->setFocus(false);
    QCOMPARE(m_view->activeFocusItem(), m_view->contentItem());
    QVERIFY(!form()->hasFocus());
    {
        HostedContent content(form(), m_view.get());
        QQuickWindow *window = content.moveIntoWindow(320);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        content.takeFocus();
        QTRY_VERIFY(find("formField")->hasActiveFocus());
        content.returnFocus();
        QTRY_COMPARE(QGuiApplication::focusWindow(), m_view.get());
    }
    QVERIFY(!form()->hasFocus());
    QVERIFY(!find("formField")->hasActiveFocus());
    QCOMPARE(m_view->activeFocusItem(), m_view->contentItem());
}

// by which NativeExtras.Shell's Keyboard knows a window that is kept above the keyboard
void GlassBoxTest::windowIsMarkedAsHosted()
{
    HostedContent content(form(), m_view.get());
    QVERIFY(content.moveIntoWindow(320)->property("_nativeextras_hosted").toBool());
    QVERIFY(!m_view->property("_nativeextras_hosted").toBool());
}

QTEST_MAIN(GlassBoxTest)
#include "glassboxtest.moc"
