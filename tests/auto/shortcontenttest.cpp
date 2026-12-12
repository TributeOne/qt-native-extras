// SPDX-License-Identifier: BSD-3-Clause
// Tests of PlatformScroller.alwaysScrollable: content that fits into its list bounces by
// default; with false it refuses the drag, as Flutter's Scrollable without
// AlwaysScrollableScrollPhysics, until it no longer fits. Real touches in a window; runs
// offscreen.
#include "platformscroller.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>
#include <QWheelEvent>

#include <cmath>
#include <memory>

namespace NativeExtras {

// rows of 60 with a button at x 20 to 320, in a list of 400; `outer` scrolls what is around it
static const char *const kScene = R"(
import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: outer

    property alias list: list

    width: 600
    height: 600
    contentHeight: 2000
    boundsBehavior: Flickable.StopAtBounds

    ListView {
        id: list

        width: 600
        height: 400
        model: 3
        delegate: Item {
            width: 600
            height: 60

            Button {
                objectName: "button"
                x: 20
                width: 300
                height: 60

                property int clicks: 0

                onClicked: clicks++
            }
        }
    }
}
)";

class ShortContentTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { m_device = QTest::createTouchDevice(); }
    void init();
    void cleanup();

    void bouncesByDefault();
    void refusesDrag_data();
    void refusesDrag();
    void pressIsImmediate();
    void refusedDragScrollsAround();
    void longContentScrolls();
    void marginsCount();
    void growsDuringTouch();
    void shrinksDuringDrag();
    void shrinksDuringOverscroll();
    void switchedOffDuringDrag();
    void refusesWheelAndTrackpad();
    void wheelGoesAround_data();
    void wheelGoesAround();
    void dragGoesAroundFromFirstMove_data();
    void dragGoesAroundFromFirstMove();
    void edgeSwipeStillWins();

private:
    static constexpr QPoint kBlank { 450, 90 };
    static constexpr QPoint kButton { 100, 90 };

    void press(QPoint p) { QTest::touchEvent(m_view.get(), m_device).press(0, p); }
    void release(QPoint p) { QTest::touchEvent(m_view.get(), m_device).release(0, p); }
    QPoint drag(QPoint p, QPoint step, int n)
    {
        for (int i = 0; i < n; ++i) {
            QTest::qWait(8);
            QTest::touchEvent(m_view.get(), m_device).move(0, p += step);
        }
        return p;
    }
    double contentY() const { return m_list->property("contentY").toDouble(); }
    void setRows(int n)
    {
        m_list->setProperty("model", n);
        m_list->ensurePolished();
    }
    bool dragging() const { return m_s->m_touch.state == PlatformScroller::Touch::Dragging; }
    bool tracking() const { return m_s->m_touch.state != PlatformScroller::Touch::None; }
    QQuickItem *button() const
    {
        QQuickItem *row = nullptr;
        QMetaObject::invokeMethod(m_list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row),
                                  Q_ARG(int, 1));
        return row ? row->findChild<QQuickItem *>("button") : nullptr;
    }
    // a drag from the blank strip moves the list
    bool scrolls()
    {
        const double before = contentY();
        press(kBlank);
        const QPoint end = drag(kBlank, QPoint(0, -10), 5);
        const bool moved = contentY() != before;
        release(end);
        return moved;
    }

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_outer = nullptr;
    QQuickItem *m_list = nullptr;
    PlatformScroller *m_s = nullptr;
    QPointingDevice *m_device = nullptr;
};

void ShortContentTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(600, 600);
    QQmlComponent component(m_view->engine());
    component.setData(kScene, QUrl("shortcontenttest.qml"));
    m_outer = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_outer, qPrintable(component.errorString()));
    m_outer->setParentItem(m_view->contentItem());
    m_list = m_outer->property("list").value<QQuickItem *>();
    m_s = new PlatformScroller;
    m_s->setParent(m_list);
    m_s->setPhysics(PlatformScroller::Bouncing);
    m_s->setTarget(m_list);
    m_s->setPressThrough(true);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    QTRY_VERIFY(button());
}

void ShortContentTest::cleanup()
{
    delete m_outer;
    m_outer = nullptr;
    m_view.reset();
}

void ShortContentTest::bouncesByDefault()
{
    QVERIFY(m_s->alwaysScrollable());
    QVERIFY(scrolls());
}

void ShortContentTest::refusesDrag_data()
{
    QTest::addColumn<bool>("pressThrough");
    QTest::addColumn<QPoint>("start");
    QTest::newRow("blank") << true << kBlank;
    QTest::newRow("button") << true << kButton;
    QTest::newRow("blank, without pressThrough") << false << kBlank;
    QTest::newRow("button, without pressThrough") << false << kButton;
}

void ShortContentTest::refusesDrag()
{
    QFETCH(bool, pressThrough);
    QFETCH(QPoint, start);
    QSignalSpy changed(m_s, &PlatformScroller::alwaysScrollableChanged);
    m_s->setPressThrough(pressThrough);
    m_s->setProperty("tapEnabled", true);
    m_s->setAlwaysScrollable(false);
    QCOMPARE(changed.size(), 1);
    QSignalSpy moves(m_list, SIGNAL(contentYChanged()));
    press(start);
    const QPoint end = drag(start, QPoint(0, 10), 6);
    QVERIFY(!dragging());
    release(end);
    QCOMPARE(moves.size(), 0);
    QVERIFY(!tracking());
    QVERIFY(!m_s->scrolling());
}

// no drag competes, so the tap has nothing to wait for
void ShortContentTest::pressIsImmediate()
{
    m_s->setAlwaysScrollable(false);
    press(kButton);
    QVERIFY(button()->property("pressed").toBool());
    release(kButton);
    QCOMPARE(button()->property("clicks").toInt(), 1);
    QVERIFY(!tracking());
}

void ShortContentTest::refusedDragScrollsAround()
{
    m_s->setAlwaysScrollable(false);
    press(kBlank);
    const QPoint end = drag(kBlank, QPoint(0, -12), 6);
    QVERIFY(m_outer->property("contentY").toDouble() > 0.0);
    QCOMPARE(contentY(), 0.0);
    release(end);
}

void ShortContentTest::longContentScrolls()
{
    m_s->setAlwaysScrollable(false);
    setRows(100);
    QVERIFY(scrolls());
}

// the margins are part of the scrolled content, as Flutter's padding
void ShortContentTest::marginsCount()
{
    m_s->setAlwaysScrollable(false);
    m_list->setProperty("topMargin", 50.0); // 230 of 400
    QCOMPARE(contentY(), -50.0);
    QVERIFY(!m_s->acceptsUserOffset());
    m_list->setProperty("bottomMargin", 300.0); // 530 of 400
    QVERIFY(m_s->acceptsUserOffset());
    QVERIFY(scrolls());
}

// the drag recognizer Flutter adds then has not seen the touch down
void ShortContentTest::growsDuringTouch()
{
    m_s->setAlwaysScrollable(false);
    press(kBlank);
    setRows(100);
    const QPoint end = drag(kBlank, QPoint(0, 10), 5);
    QCOMPARE(contentY(), 0.0);
    release(end);
    QVERIFY(scrolls());
}

void ShortContentTest::shrinksDuringDrag()
{
    m_s->setAlwaysScrollable(false);
    setRows(100);
    press(kBlank);
    // `outer` competes for the touch, so the drag wins with the first move and drops it
    const QPoint up = drag(kBlank, QPoint(0, -40), 2);
    QVERIFY(dragging());
    QVERIFY(contentY() > 0.0);
    const QPoint back = drag(up, QPoint(0, 40), 1);
    QCOMPARE(contentY(), 0.0);
    setRows(3);
    QVERIFY(!dragging());
    const QPoint end = drag(back, QPoint(0, 40), 2);
    QCOMPARE(contentY(), 0.0);
    release(end);
    QVERIFY(!tracking()); // the next touch is followed again
    setRows(100);
    QVERIFY(scrolls());
}

// off its start the position still accepts the drag, which goes on and springs back
void ShortContentTest::shrinksDuringOverscroll()
{
    m_s->setAlwaysScrollable(false);
    setRows(100);
    press(kBlank);
    const QPoint p = drag(kBlank, QPoint(0, 40), 2);
    QVERIFY(contentY() < 0.0);
    setRows(3);
    QVERIFY(dragging());
    const double before = contentY();
    const QPoint end = drag(p, QPoint(0, 40), 1);
    QVERIFY(contentY() < before);
    release(end);
    QTRY_VERIFY(!m_s->scrolling());
    QVERIFY(std::abs(contentY()) < 0.5);
}

void ShortContentTest::switchedOffDuringDrag()
{
    press(kBlank);
    const QPoint p = drag(kBlank, QPoint(0, 40), 1); // wins and moves nothing yet
    QVERIFY(dragging());
    m_s->setAlwaysScrollable(false);
    QVERIFY(!dragging());
    const QPoint end = drag(p, QPoint(0, 40), 2);
    QCOMPARE(contentY(), 0.0);
    release(end);
    QVERIFY(!tracking());
}

void ShortContentTest::refusesWheelAndTrackpad()
{
    const auto wheel = [this](Qt::ScrollPhase phase) {
        QWheelEvent event(kBlank, kBlank, QPoint(0, 20), QPoint(0, 20), Qt::NoButton,
                          Qt::NoModifier, phase, false);
        m_s->wheelEvent(&event);
        return event.isAccepted();
    };
    QVERIFY(wheel(Qt::NoScrollPhase));
    QVERIFY(wheel(Qt::ScrollBegin));
    QVERIFY(wheel(Qt::ScrollEnd));
    QTRY_VERIFY(!m_s->scrolling());
    m_s->setAlwaysScrollable(false);
    QVERIFY(!wheel(Qt::NoScrollPhase));
    QVERIFY(!wheel(Qt::ScrollBegin));
    QVERIFY(!wheel(Qt::ScrollUpdate));
    QVERIFY(!wheel(Qt::ScrollEnd));
    QVERIFY(!m_s->scrolling());
    QCOMPARE(contentY(), 0.0);
}

void ShortContentTest::wheelGoesAround_data()
{
    QTest::addColumn<bool>("phases"); // a trackpad's gesture, else a mouse wheel
    QTest::addColumn<bool>("always");
    QTest::newRow("wheel") << false << false;
    QTest::newRow("trackpad") << true << false;
    QTest::newRow("wheel, always scrollable") << false << true;
    QTest::newRow("trackpad, always scrollable") << true << true;
}

// through the window: what the list refuses scrolls the Flickable around it
void ShortContentTest::wheelGoesAround()
{
    QFETCH(bool, phases);
    QFETCH(bool, always);
    m_s->setAlwaysScrollable(always);
    const auto send = [this](Qt::ScrollPhase phase, int dy) {
        QWheelEvent event(kBlank, m_view->mapToGlobal(kBlank), QPoint(0, dy), QPoint(0, dy),
                          Qt::NoButton, Qt::NoModifier, phase, false);
        QCoreApplication::sendEvent(m_view.get(), &event);
        QTest::qWait(8);
    };
    if (phases)
        send(Qt::ScrollBegin, 0);
    for (int i = 0; i < 8; ++i)
        send(phases ? Qt::ScrollUpdate : Qt::NoScrollPhase, -30);
    const double inner = contentY();
    if (phases)
        send(Qt::ScrollEnd, 0);
    if (always) {
        QCOMPARE(m_outer->property("contentY").toDouble(), 0.0);
        return;
    }
    QCOMPARE(inner, 0.0);
    QTRY_VERIFY(m_outer->property("contentY").toDouble() > 0.0);
}

void ShortContentTest::dragGoesAroundFromFirstMove_data()
{
    QTest::addColumn<QByteArray>("around");
    QTest::addColumn<int>("x"); // blank or on a row's button
    // a sheet 400 high at the bottom, with a grip of 60 above the list; `offset` is how far
    // its own drag has moved it
    const QByteArray drawer = "Drawer {\n"
                              "    id: sheet\n"
                              "    readonly property real offset: 1 - position\n"
                              "    edge: Qt.BottomEdge; width: 600; height: 400; dragMargin: 0\n"
                              "    topPadding: 0; bottomPadding: 0\n"
                              "    leftPadding: 0; rightPadding: 0\n";
    // Flutter's slop, as the list has it: with Qt's smaller default the handler would win
    // over a list that scrolls, too
    const QByteArray handler = "Item {\n"
                               "    id: sheet\n"
                               "    readonly property bool opened: true\n"
                               "    readonly property real offset: drag.translation.y\n"
                               "    function open() {}\n"
                               "    y: 200; width: 600; height: 400\n"
                               "    DragHandler { id: drag; target: null; dragThreshold: 18;\n"
                               "                  xAxis.enabled: false }\n";
    // as a Popup whose background has the handler: not around the list, but below it
    const QByteArray below = "Item {\n"
                             "    id: sheet\n"
                             "    readonly property bool opened: true\n"
                             "    readonly property real offset: drag.translation.y\n"
                             "    function open() {}\n"
                             "    y: 200; width: 600; height: 400\n"
                             "    Rectangle {\n"
                             "        anchors.fill: parent\n"
                             "        DragHandler { id: drag; target: null; dragThreshold: 18;\n"
                             "                      xAxis.enabled: false }\n"
                             "    }\n";
    QTest::newRow("Drawer, blank") << drawer << 450;
    QTest::newRow("Drawer, on a button") << drawer << 100;
    QTest::newRow("DragHandler, blank") << handler << 450;
    QTest::newRow("DragHandler, on a button") << handler << 100;
    QTest::newRow("DragHandler below, blank") << below << 450;
    QTest::newRow("DragHandler below, on a button") << below << 100;
}

// The same finger at the same place of the sheet's short list, without a scroller and with
// one: the sheet follows alike at every move, so the scroller keeps nothing of the drag and
// adds no slop of its own. With alwaysScrollable the list has the drag.
void ShortContentTest::dragGoesAroundFromFirstMove()
{
    QFETCH(QByteArray, around);
    QFETCH(int, x);
    m_outer->setVisible(false); // it would take the touch the sheet leaves
    enum class Scroller { None, Refuses, Always };
    const auto offsets = [&](Scroller mode) {
        QList<double> result;
        QQmlComponent component(m_view->engine());
        component.setData("import QtQuick\nimport QtQuick.Controls.Basic\n" + around
                                  + "    property alias list: list\n"
                                    "    ListView {\n"
                                    "        id: list\n"
                                    "        y: 60; width: 600; height: 340; model: 2\n"
                                    "        interactive: false\n"
                                    "        delegate: Item {\n"
                                    "            width: 600; height: 60\n"
                                    "            Button { x: 20; width: 300; height: 60 }\n"
                                    "        }\n"
                                    "    }\n"
                                    "}\n",
                          QUrl("sheet.qml"));
        std::unique_ptr<QObject> sheet(component.createWithInitialProperties(
                { { "parent", QVariant::fromValue(m_view->contentItem()) } }));
        if (!sheet) {
            qWarning("%s", qPrintable(component.errorString()));
            return result;
        }
        if (mode != Scroller::None) {
            auto *list = sheet->property("list").value<QQuickItem *>();
            auto *scroller = new PlatformScroller;
            scroller->setParent(list);
            scroller->setPhysics(PlatformScroller::Bouncing);
            scroller->setTarget(list);
            scroller->setPressThrough(true);
            scroller->setAlwaysScrollable(mode == Scroller::Always);
        }
        QMetaObject::invokeMethod(sheet.get(), "open");
        if (!QTest::qWaitFor([&] { return sheet->property("opened").toBool(); }))
            return result;
        QPoint p(x, 290); // the list's first row
        press(p);
        // without waits: the press timeout must not run out on a busy machine
        for (int i = 0; i < 12; ++i) {
            QTest::touchEvent(m_view.get(), m_device).move(0, p += QPoint(0, 5));
            result.append(sheet->property("offset").toDouble());
        }
        release(p);
        return result;
    };
    const QList<double> plain = offsets(Scroller::None);
    const QList<double> refused = offsets(Scroller::Refuses);
    QCOMPARE(plain.size(), 12);
    QVERIFY(plain.last() > 0.0);
    QCOMPARE(refused.size(), plain.size());
    for (qsizetype i = 0; i < plain.size(); ++i) {
        const QString values = QStringLiteral("move %1: %2, without a scroller %3")
                                       .arg(i).arg(refused[i]).arg(plain[i]);
        QVERIFY2(std::abs(refused[i] - plain[i]) < 1e-6, qPrintable(values));
    }
    QCOMPARE(offsets(Scroller::Always).last(), 0.0);
}

void ShortContentTest::edgeSwipeStillWins()
{
    m_s->setAlwaysScrollable(false);
    m_s->setEdgeGesture(true, 20);
    QSignalSpy started(m_s, &PlatformScroller::edgeDragStarted);
    const QPoint p(10, 90);
    press(p);
    release(drag(p, QPoint(10, 0), 5));
    QCOMPARE(started.size(), 1);
    QVERIFY(!tracking());
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // as the apps do: every move on its own, not merged until the next frame
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::ShortContentTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "shortcontenttest.moc"
