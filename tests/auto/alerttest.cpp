// SPDX-License-Identifier: BSD-3-Clause
// Alert against a recording backend (testalertbackend.h), and its Qt Quick backend in a window
// of the offscreen platform. The system's backends are tested by hand
// (tests/manual/dialogs.md).
#include "alert.h"
#include "testalertbackend.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace NativeExtras;

class AlertTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void openShowsWhatItHolds();
    void choiceClicksTheButton();
    void closeChoosesNothing();
    void openWhileOpen();
    void withoutButtons();
    void secondCancelIsDefault();
    void deletedWhileOpen();
    void activeBackend_data();
    void activeBackend();
    void quickBackendButton();
    void quickBackendWhereDeclared_data();
    void quickBackendWhereDeclared();
    void quickBackendEscape_data();
    void quickBackendEscape();
    void quickBackendActionSheet();

private:
    Alert *alert() const { return m_root->findChild<Alert *>(); }
    QList<AlertButton *> buttons() const { return alert()->buttonList(); }
    QQuickItem *dialogItem() const;
    QQuickItem *buttonInDialog(const QString &text) const;

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_root = nullptr;
};

static const char *s_scene = R"(
import QtQuick
import NativeExtras.Dialogs

Item {
    width: 400
    height: 600

    Item {
        objectName: "place"
        x: 20; y: 500; width: 80; height: 40

        Alert {
            title: "Delete the track?"
            message: "It is removed from the Node."
            AlertButton { text: "Cancel"; role: AlertButton.Cancel }
            AlertButton { text: "Delete"; role: AlertButton.Destructive }
        }
    }
}
)";

void AlertTest::initTestCase()
{
    QQuickStyle::setStyle(QStringLiteral("Basic"));
}

void AlertTest::init()
{
    m_view = std::make_unique<QQuickView>();
    QQmlComponent component(m_view->engine());
    component.setData(s_scene, QUrl(QStringLiteral("alert.qml")));
    m_root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_root, qPrintable(component.errorString()));
    m_view->setContent(QUrl(QStringLiteral("alert.qml")), &component, m_root);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    QVERIFY(alert());
}

void AlertTest::cleanup()
{
    m_view.reset();
    m_root = nullptr;
    // what a test left to be deleted later goes now, not when the program leaves
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// the window's items, through the item tree: a popup's items are not QObject children of the
// window's
static QList<QQuickItem *> itemsIn(QQuickItem *item)
{
    QList<QQuickItem *> items;
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children)
        items << child << itemsIn(child);
    return items;
}

QQuickItem *AlertTest::dialogItem() const
{
    const QList<QQuickItem *> items = itemsIn(m_view->contentItem());
    for (QQuickItem *item : items) {
        if (item->objectName() == QLatin1String("alertContent") && item->isVisible())
            return item;
    }
    return nullptr;
}

QQuickItem *AlertTest::buttonInDialog(const QString &text) const
{
    const QList<QQuickItem *> items = itemsIn(m_view->contentItem());
    for (QQuickItem *item : items) {
        if (item->inherits("QQuickAbstractButton") && item->property("text").toString() == text
            && item->isVisible()) {
            return item;
        }
    }
    return nullptr;
}

void AlertTest::openShowsWhatItHolds()
{
    TestAlertBackend *backend = TestAlertBackend::install(alert());
    alert()->setStyle(Alert::ActionSheet);
    alert()->open();
    QCOMPARE(backend->shows, 1);
    QVERIFY(alert()->isOpened());
    QCOMPARE(backend->shown.title, "Delete the track?");
    QCOMPARE(backend->shown.message, "It is removed from the Node.");
    QCOMPARE(backend->shown.style, Alert::ActionSheet);
    QCOMPARE(backend->shown.buttons.size(), 2);
    QCOMPARE(backend->shown.buttons.at(0).text, "Cancel");
    QCOMPARE(backend->shown.buttons.at(0).role, AlertButton::Cancel);
    QCOMPARE(backend->shown.buttons.at(1).text, "Delete");
    QCOMPARE(backend->shown.buttons.at(1).role, AlertButton::Destructive);
    QCOMPARE(backend->shown.anchor.data(), m_root->findChild<QQuickItem *>("place"));
}

void AlertTest::choiceClicksTheButton()
{
    TestAlertBackend *backend = TestAlertBackend::install(alert());
    QStringList order;
    connect(buttons().at(1), &AlertButton::clicked, this, [&] { order << "clicked"; });
    connect(alert(), &Alert::finished, this,
            [&](int index) { order << QStringLiteral("finished %1").arg(index); });
    QSignalSpy cancel(buttons().at(0), &AlertButton::clicked);
    alert()->open();
    backend->choose(1);
    QCOMPARE(order, QStringList({ "clicked", "finished 1" }));
    QCOMPARE(cancel.size(), 0);
    QVERIFY(!alert()->isOpened());
}

void AlertTest::closeChoosesNothing()
{
    TestAlertBackend *backend = TestAlertBackend::install(alert());
    QSignalSpy finished(alert(), &Alert::finished);
    QSignalSpy clicked(buttons().at(0), &AlertButton::clicked);
    alert()->open();
    alert()->close();
    QCOMPARE(backend->hides, 1);
    QCOMPARE(finished.size(), 1);
    QCOMPARE(finished.at(0).at(0).toInt(), -1);
    QVERIFY(!alert()->isOpened());
    QCOMPARE(clicked.size(), 0);
}

void AlertTest::openWhileOpen()
{
    TestAlertBackend *backend = TestAlertBackend::install(alert());
    alert()->open();
    alert()->open();
    QCOMPARE(backend->shows, 1);
}

void AlertTest::withoutButtons()
{
    TestAlertBackend *backend = TestAlertBackend::install(alert());
    qDeleteAll(buttons());
    QTest::ignoreMessage(QtWarningMsg, "Alert: no buttons, not shown");
    alert()->open();
    QCOMPARE(backend->shows, 0);
    QVERIFY(!alert()->isOpened());
}

void AlertTest::secondCancelIsDefault()
{
    TestAlertBackend *backend = TestAlertBackend::install(alert());
    buttons().at(1)->setRole(AlertButton::Cancel);
    alert()->open();
    QCOMPARE(backend->shown.buttons.at(0).role, AlertButton::Cancel);
    QCOMPARE(backend->shown.buttons.at(1).role, AlertButton::Default);
}

void AlertTest::deletedWhileOpen()
{
    TestAlertBackend::install(alert());
    alert()->open();
    QSignalSpy finished(alert(), &Alert::finished);
    delete alert();
    QCOMPARE(finished.size(), 0);
}

void AlertTest::activeBackend_data()
{
    QTest::addColumn<Alert::Backend>("asked");
    QTest::addColumn<Alert::Backend>("active");
    const Alert::Backend native = Alert::nativeAvailable() ? Alert::Native : Alert::QtQuick;
    QTest::newRow("Automatic") << Alert::Automatic << native;
    QTest::newRow("Native") << Alert::Native << native;
    QTest::newRow("QtQuick") << Alert::QtQuick << Alert::QtQuick;
}

void AlertTest::activeBackend()
{
    QFETCH(Alert::Backend, asked);
    QFETCH(Alert::Backend, active);
#if defined(Q_OS_MACOS) || defined(Q_OS_IOS)
    QVERIFY(Alert::nativeAvailable());
#else
    QVERIFY(!Alert::nativeAvailable());
#endif
    QSignalSpy changed(alert(), &Alert::activeBackendChanged);
    const Alert::Backend before = alert()->activeBackend();
    alert()->setBackend(asked);
    QCOMPARE(alert()->activeBackend(), active);
    QCOMPARE(changed.size(), before == active ? 0 : 1);
}

void AlertTest::quickBackendButton()
{
    alert()->setBackend(Alert::QtQuick);
    QSignalSpy finished(alert(), &Alert::finished);
    QSignalSpy clicked(buttons().at(1), &AlertButton::clicked);
    alert()->open();
    QTRY_VERIFY(dialogItem());
    QVERIFY(buttonInDialog("Cancel"));
    QQuickItem *destroy = buttonInDialog("Delete");
    QVERIFY(destroy);
    QTRY_VERIFY(destroy->isEnabled() && destroy->width() > 0);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {},
                      destroy->mapToScene(destroy->boundingRect().center()).toPoint());
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.at(0).at(0).toInt(), 1);
    QCOMPARE(clicked.size(), 1);
    QVERIFY(!alert()->isOpened());
    QTRY_VERIFY(!dialogItem());
}

// An alert declared in a Page of Qt Quick Controls is a child of the page's content item,
// which Qt Quick Controls makes in C++: it has no QML context. One declared in the content
// of a popup that is closed has ancestors in no window. Both belong to the window further
// up, and the Qt Quick backend's dialog is made by the alert's own engine.
void AlertTest::quickBackendWhereDeclared_data()
{
    QTest::addColumn<QByteArray>("scene");
    QTest::newRow("in a Page") << QByteArray(R"(
import QtQuick
import QtQuick.Controls
import NativeExtras.Dialogs

Page {
    width: 300
    height: 300

    Alert {
        objectName: "declared"
        title: "Declared in a page"
        AlertButton { text: "Fine" }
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
            Alert {
                objectName: "declared"
                title: "Declared in a popup"
                AlertButton { text: "Fine" }
            }
        }
    }
}
)");
}

void AlertTest::quickBackendWhereDeclared()
{
    QFETCH(QByteArray, scene);
    QQmlComponent component(m_view->engine());
    component.setData(scene, QUrl(QStringLiteral("declared.qml")));
    std::unique_ptr<QQuickItem> holder(qobject_cast<QQuickItem *>(component.create()));
    QVERIFY2(holder, qPrintable(component.errorString()));
    holder->setParentItem(m_root);
    auto *declared = holder->findChild<Alert *>(QStringLiteral("declared"));
    QVERIFY(declared);
    declared->setBackend(Alert::QtQuick);
    QSignalSpy finished(declared, &Alert::finished);
    declared->open();
    QVERIFY(declared->isOpened());
    QTRY_VERIFY(dialogItem());
    QQuickItem *fine = buttonInDialog("Fine");
    QVERIFY(fine);
    QTRY_VERIFY(fine->isEnabled() && fine->width() > 0);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {},
                      fine->mapToScene(fine->boundingRect().center()).toPoint());
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.at(0).at(0).toInt(), 0);
    QTRY_VERIFY(!dialogItem());
}

void AlertTest::quickBackendEscape_data()
{
    QTest::addColumn<bool>("withCancel");
    QTest::addColumn<int>("index");
    QTest::newRow("Cancel button") << true << 0;
    QTest::newRow("no Cancel button") << false << -1;
}

// Escape chooses the Cancel button, as on the Mac; without one it closes the alert
void AlertTest::quickBackendEscape()
{
    QFETCH(bool, withCancel);
    QFETCH(int, index);
    if (!withCancel)
        buttons().at(0)->setRole(AlertButton::Default);
    alert()->setBackend(Alert::QtQuick);
    QSignalSpy finished(alert(), &Alert::finished);
    QSignalSpy clicked(buttons().at(0), &AlertButton::clicked);
    alert()->open();
    QTRY_VERIFY(dialogItem());
    QTest::keyClick(m_view.get(), Qt::Key_Escape);
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.at(0).at(0).toInt(), index);
    QCOMPARE(clicked.size(), withCancel ? 1 : 0);
}

void AlertTest::quickBackendActionSheet()
{
    alert()->setBackend(Alert::QtQuick);
    alert()->setStyle(Alert::ActionSheet);
    QSignalSpy finished(alert(), &Alert::finished);
    alert()->open();
    QTRY_VERIFY(dialogItem());
    QQuickItem *cancel = buttonInDialog("Cancel");
    QQuickItem *destroy = buttonInDialog("Delete");
    QVERIFY(cancel && destroy);
    // one under the other, Cancel at the bottom
    QTRY_VERIFY(destroy->width() > 0);
    QVERIFY(cancel->mapToScene({ 0, 0 }).y() > destroy->mapToScene({ 0, 0 }).y());
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {},
                      cancel->mapToScene(cancel->boundingRect().center()).toPoint());
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(finished.at(0).at(0).toInt(), 0);
}

QTEST_MAIN(AlertTest)
#include "alerttest.moc"
