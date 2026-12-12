// SPDX-License-Identifier: BSD-3-Clause
// Tests of PlatformScroller's pressThrough mode through real events in a window: rows that
// are Qt Quick Controls get their presses (held for the press timeout under a finger, at
// once from a mouse) and lose them when the scroller's drag wins. Runs offscreen.
#include "flutterphysics.h"
#include "platformscroller.h"

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>

#include <memory>

namespace NativeExtras {

// Two lists of the same rows, the second one closed (a page that is pushed over the first
// one in the two-page case), something below them that takes presses, and two popups.
// Row i lies at y = 60 i - contentY; its button (with a smaller button inside) spans x 20 to
// 320, a slider x 340 to 580; x 325 to 335 is blank.
static const char *const kScene = R"(
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    property alias list: list
    property alias upper: upper
    property alias below: below
    property alias popup: popup
    property alias popupButton: popupButton

    component Row: Item {
        id: row

        required property int index

        width: ListView.view ? ListView.view.width : 0
        height: 60

        Button {
            objectName: "button"
            x: 20
            y: 5
            width: 300
            height: 50
            text: "Row " + row.index
            focusPolicy: Qt.StrongFocus

            property var pressLog: []
            property int clicks: 0
            property int cancels: 0
            property int holds: 0

            onPressedChanged: pressLog.push(pressed)
            onClicked: clicks++
            onCanceled: cancels++
            onPressAndHold: holds++

            Button {
                objectName: "inner"
                x: 220
                y: 5
                width: 60
                height: 40

                property int clicks: 0

                onClicked: clicks++
            }
        }
        Slider {
            objectName: "slider"
            x: 340
            y: 5
            width: 240
            height: 50
        }
    }

    width: 600
    height: 600

    MouseArea {
        id: below

        property int presses: 0

        anchors.fill: parent
        onPressed: presses++
    }
    ListView {
        id: list

        width: 600
        height: 600
        model: 100
        delegate: Row {}
        ScrollIndicator.vertical: ScrollIndicator {}
    }
    // a page in the middle of its push: over the first list, offset to the right
    ListView {
        id: upper

        x: 150
        width: 450
        height: 600
        visible: false
        model: 100
        delegate: Row {}
    }
    Popup {
        id: popup

        x: 100
        y: 100
        width: 300
        height: 300
        closePolicy: Popup.NoAutoClose

        Button {
            id: popupButton

            width: 200
            height: 200

            property var pressLog: []
            property int clicks: 0
            property int cancels: 0

            onPressedChanged: pressLog.push(pressed)
            onClicked: clicks++
            onCanceled: cancels++
        }
    }
}
)";

class PressThroughTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void touchTapIsDelayed();
    void touchLiftBeforeTimeout();
    void touchDragBeforeTimeoutDropsPress();
    void touchDragAfterTimeoutCancels();
    void touchPressAndHold();
    void touchDuringFlingStopsIt();
    void touchNestedButton();
    void touchBlankRowStaysInList();
    void keptGrabIsNotStolen();
    void indicatorWhileScrolling();
    void mouseTapIsImmediate();
    void mouseDragCancels();
    void mouseBlankRowStaysInList();
    void popupGetsPressesAtOnce_data();
    void popupGetsPressesAtOnce();
    void onlyTheHitScrollerTakesTheTouch();
    void edgeDragInsideWins();
    void edgeDragOutsideWins();
    void contentIgnoredSwallowsPresses();
    void oldModeUnchanged();

private:
    QQuickItem *rowItem(QQuickItem *list, int index, const char *name) const;
    QQuickItem *button(int index) const { return rowItem(m_list, index, "button"); }
    PlatformScroller *addScroller(QQuickItem *list);
    double contentY(QQuickItem *list) const { return list->property("contentY").toDouble(); }
    static int count(QObject *o, const char *name) { return o->property(name).toInt(); }
    static QVariantList pressLog(QObject *o) { return o->property("pressLog").toList(); }
    static bool pressed(QObject *o) { return o->property("pressed").toBool(); }
    // the center of row index's button (x 100: left of its inner button)
    QPoint onButton(int index, int x = 100) const
    {
        return QPoint(x, int(index * 60 + 30 - contentY(m_list)));
    }
    void touchPress(QPoint p) { QTest::touchEvent(m_view.get(), m_touch).press(0, p); }
    void touchMove(QPoint p) { QTest::touchEvent(m_view.get(), m_touch).move(0, p); }
    void touchRelease(QPoint p) { QTest::touchEvent(m_view.get(), m_touch).release(0, p); }
    // n moves of `step` 8 ms apart (a finger at 120 Hz); returns the end point
    QPoint touchDrag(QPoint from, QPoint step, int n);
    bool tracking(PlatformScroller *s) const
    {
        return s->m_touch.state != PlatformScroller::Touch::None;
    }
    bool dragging(PlatformScroller *s) const
    {
        return s->m_touch.state == PlatformScroller::Touch::Dragging;
    }
    bool flinging(PlatformScroller *s) const
    {
        return s->m_activity == PlatformScroller::Activity::Ballistic;
    }

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_root = nullptr;
    QQuickItem *m_list = nullptr;
    PlatformScroller *m_scroller = nullptr;
    QPointingDevice *m_touch = nullptr;
};

void PressThroughTest::initTestCase()
{
    m_touch = QTest::createTouchDevice();
}

void PressThroughTest::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->resize(600, 600);
    QQmlComponent component(m_view->engine());
    component.setData(kScene, QUrl("pressthroughtest.qml"));
    m_root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_root, qPrintable(component.errorString()));
    m_root->setParentItem(m_view->contentItem());
    m_list = m_root->property("list").value<QQuickItem *>();
    m_scroller = addScroller(m_list);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
}

void PressThroughTest::cleanup()
{
    delete m_root;
    m_root = nullptr;
    m_view.reset();
}

PlatformScroller *PressThroughTest::addScroller(QQuickItem *list)
{
    auto *scroller = new PlatformScroller;
    scroller->setParent(list);
    scroller->setPhysics(PlatformScroller::Bouncing);
    scroller->setTarget(list);
    scroller->setPressThrough(true);
    return scroller;
}

QQuickItem *PressThroughTest::rowItem(QQuickItem *list, int index, const char *name) const
{
    QQuickItem *row = nullptr;
    QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row),
                              Q_ARG(int, index));
    return row ? row->findChild<QQuickItem *>(QLatin1String(name)) : nullptr;
}

QPoint PressThroughTest::touchDrag(QPoint from, QPoint step, int n)
{
    QPoint p = from;
    for (int i = 0; i < n; ++i) {
        QTest::qWait(8);
        p += step;
        touchMove(p);
    }
    return p;
}

// ---------------------------------------------------------------- touch

void PressThroughTest::touchTapIsDelayed()
{
    QQuickItem *b = button(2);
    QVERIFY(b);
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    touchPress(onButton(2));
    QVERIFY(!pressed(b));
    QTest::qWait(int(flutter::kPressTimeoutMs / 2));
    QVERIFY(!pressed(b)); // not before the press timeout
    QTRY_VERIFY(pressed(b));
    touchMove(onButton(2) + QPoint(0, 4)); // within the slop: still a tap
    touchRelease(onButton(2) + QPoint(0, 4));
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 1);
    QCOMPARE(count(b, "cancels"), 0);
    QVERIFY(b->hasActiveFocus()); // Qt.StrongFocus: a press focuses
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(!tracking(m_scroller));
}

void PressThroughTest::touchLiftBeforeTimeout()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QVERIFY(!pressed(b));
    touchRelease(onButton(2));
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 1);
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5)); // nothing more when the timeout passes
    QCOMPARE(pressLog(b).size(), 2);
    QCOMPARE(count(b, "clicks"), 1);
}

void PressThroughTest::touchDragBeforeTimeoutDropsPress()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    const QPoint end = touchDrag(onButton(2), QPoint(0, -10), 4);
    QVERIFY(dragging(m_scroller));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(end);
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 0);
    QVERIFY(contentY(m_list) > 0.0);
}

void PressThroughTest::touchDragAfterTimeoutCancels()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QTRY_VERIFY(pressed(b));
    const QPoint end = touchDrag(onButton(2), QPoint(0, -12), 12);
    QVERIFY(dragging(m_scroller));
    QVERIFY(!pressed(b));
    QCOMPARE(count(b, "cancels"), 1);
    touchRelease(end);
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 1);
    QVERIFY(contentY(m_list) > 0.0);
    QVERIFY(flinging(m_scroller));
}

void PressThroughTest::touchPressAndHold()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    // counted by the button from the replayed press, with the style's interval
    const int hold = QGuiApplication::styleHints()->mousePressAndHoldInterval();
    QTRY_COMPARE_WITH_TIMEOUT(count(b, "holds"), 1, hold + 2000);
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 0); // a handled press and hold is no click
}

void PressThroughTest::touchDuringFlingStopsIt()
{
    const QPoint start = onButton(8);
    touchPress(start);
    touchRelease(touchDrag(start, QPoint(0, -15), 10));
    QVERIFY(flinging(m_scroller));
    // the middle of the button of the row that lies 5 rows below the window's top now
    const int top = int(contentY(m_list));
    const QPoint p(100, 5 * 60 + 30 - top % 60);
    QQuickItem *b = button(top / 60 + 5);
    QVERIFY(b);
    touchPress(p);
    const double atPress = contentY(m_list);
    QVERIFY(!flinging(m_scroller)); // held
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    QVERIFY(pressLog(b).isEmpty());
    touchRelease(p);
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QVERIFY(std::abs(contentY(m_list) - atPress) < 1.0);
}

void PressThroughTest::touchNestedButton()
{
    QQuickItem *outer = button(3);
    QQuickItem *inner = rowItem(m_list, 3, "inner");
    QVERIFY(inner);
    touchPress(onButton(3, 270));
    touchRelease(onButton(3, 270));
    QCOMPARE(count(inner, "clicks"), 1);
    QCOMPARE(count(outer, "clicks"), 0);
}

// a press no row takes stops in the list, as on Flutter's opaque Scrollable
void PressThroughTest::touchBlankRowStaysInList()
{
    QObject *below = m_root->property("below").value<QObject *>();
    touchPress(onButton(2, 330));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(onButton(2, 330));
    QCOMPARE(count(below, "presses"), 0);
    // nothing in the arena but the drag: it takes the first move
    touchPress(onButton(2, 330));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchMove(onButton(2, 330) + QPoint(0, -2));
    QVERIFY(dragging(m_scroller));
    touchRelease(onButton(2, 330) + QPoint(0, -2));
}

// a control that keeps its grab (a slider after its own drag threshold) keeps the touch
void PressThroughTest::keptGrabIsNotStolen()
{
    QQuickItem *slider = rowItem(m_list, 2, "slider");
    QVERIFY(slider);
    const QPoint start(400, 150);
    touchPress(start);
    QTRY_VERIFY(pressed(slider));
    QPoint p = touchDrag(start, QPoint(4, 0), 10);
    QVERIFY(slider->keepTouchGrab() || slider->keepMouseGrab());
    const double value = slider->property("value").toDouble();
    QVERIFY(value > 0.0);
    p = touchDrag(p, QPoint(0, -10), 6);
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(pressed(slider));
    touchRelease(p);
}

void PressThroughTest::indicatorWhileScrolling()
{
    QQuickItem *indicator = nullptr;
    for (QQuickItem *child : m_list->childItems()) {
        if (child->inherits("QQuickScrollIndicator"))
            indicator = child;
    }
    QVERIFY(indicator);
    QVERIFY(!indicator->property("active").toBool());
    touchPress(onButton(2));
    const QPoint end = touchDrag(onButton(2), QPoint(0, -12), 12);
    QVERIFY(indicator->property("active").toBool());
    touchRelease(end);
    QVERIFY(flinging(m_scroller));
    QVERIFY(indicator->property("active").toBool());
    QTRY_VERIFY_WITH_TIMEOUT(!flinging(m_scroller), 10000);
    QVERIFY(!indicator->property("active").toBool());
}

// ---------------------------------------------------------------- mouse

void PressThroughTest::mouseTapIsImmediate()
{
    QQuickItem *b = button(2);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QVERIFY(pressed(b)); // no press timeout for the mouse
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QCOMPARE(pressLog(b), (QVariantList { true, false }));
    QCOMPARE(count(b, "clicks"), 1);
}

void PressThroughTest::mouseDragCancels()
{
    QQuickItem *b = button(2);
    const QPoint start = onButton(2);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, start);
    QVERIFY(pressed(b));
    QTest::mouseMove(m_view.get(), start + QPoint(0, -10));
    QVERIFY(pressed(b));
    QTest::mouseMove(m_view.get(), start + QPoint(0, -30));
    QVERIFY(dragging(m_scroller));
    QVERIFY(!pressed(b));
    QCOMPARE(count(b, "cancels"), 1);
    QTest::mouseMove(m_view.get(), start + QPoint(0, -60));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, start + QPoint(0, -60));
    QCOMPARE(count(b, "clicks"), 0);
    QVERIFY(contentY(m_list) > 0.0);
}

void PressThroughTest::mouseBlankRowStaysInList()
{
    QObject *below = m_root->property("below").value<QObject *>();
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, onButton(2, 330));
    QCOMPARE(count(below, "presses"), 0);
}

// ---------------------------------------------------------------- what lies above

void PressThroughTest::popupGetsPressesAtOnce_data()
{
    QTest::addColumn<bool>("modal");
    QTest::newRow("non-modal") << false;
    QTest::newRow("modal") << true;
}

void PressThroughTest::popupGetsPressesAtOnce()
{
    QFETCH(bool, modal);
    QObject *popup = m_root->property("popup").value<QObject *>();
    QObject *b = m_root->property("popupButton").value<QObject *>();
    popup->setProperty("modal", modal);
    QMetaObject::invokeMethod(popup, "open");
    QTRY_VERIFY(popup->property("opened").toBool());
    const QPoint start(200, 200); // on the popup's button
    touchPress(start);
    QVERIFY(pressed(b)); // nothing held
    QVERIFY(!tracking(m_scroller));
    const QPoint end = touchDrag(start, QPoint(0, -8), 8);
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);
    QCOMPARE(count(b, "cancels"), 0);
    touchRelease(end);
    QCOMPARE(contentY(m_list), 0.0);

    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, start);
    QVERIFY(pressed(b));
    QTest::mouseMove(m_view.get(), start + QPoint(0, -40));
    QVERIFY(!tracking(m_scroller));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, start + QPoint(0, -40));
    QCOMPARE(contentY(m_list), 0.0);
    QCOMPARE(count(b, "cancels"), 0);
}

// a page pushed over another, both with a scroller in the same window
void PressThroughTest::onlyTheHitScrollerTakesTheTouch()
{
    auto *upper = m_root->property("upper").value<QQuickItem *>();
    upper->setVisible(true);
    PlatformScroller *upperScroller = addScroller(upper);
    QTRY_VERIFY(rowItem(upper, 2, "button"));
    QQuickItem *upperButton = rowItem(upper, 2, "button");
    QQuickItem *lowerButton = button(2);
    // x 250 in the window: on both lists' row 2 buttons, the upper one on top
    const QPoint p(250, 150);
    touchPress(p);
    QVERIFY(tracking(upperScroller));
    QVERIFY(!tracking(m_scroller));
    touchRelease(p);
    QCOMPARE(pressLog(upperButton), (QVariantList { true, false }));
    QCOMPARE(count(upperButton, "clicks"), 1);
    QVERIFY(pressLog(lowerButton).isEmpty());
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5)); // no second replay
    QCOMPARE(pressLog(upperButton).size(), 2);

    touchPress(p);
    QTRY_VERIFY(pressed(upperButton));
    const QPoint end = touchDrag(p, QPoint(0, -12), 10);
    QVERIFY(dragging(upperScroller));
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(count(upperButton, "cancels"), 1);
    touchRelease(end);
    QVERIFY(contentY(upper) > 0.0);
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(pressLog(lowerButton).isEmpty());
    QCOMPARE(pressLog(upperButton).size(), 4);
}

// ---------------------------------------------------------------- edge strip

void PressThroughTest::edgeDragInsideWins()
{
    m_scroller->setEdgeGesture(true, 40);
    QSignalSpy started(m_scroller, &PlatformScroller::edgeDragStarted);
    QQuickItem *b = button(2);
    const QPoint start(30, 150); // on the button, in the strip
    touchPress(start);
    QTRY_VERIFY(pressed(b));
    const QPoint end = touchDrag(start, QPoint(8, 0), 5);
    QCOMPARE(started.size(), 1);
    QVERIFY(m_scroller->edgeDragging());
    QVERIFY(!pressed(b));
    QCOMPARE(count(b, "cancels"), 1);
    touchRelease(end);
    QCOMPARE(count(b, "clicks"), 0);
    QVERIFY(!m_scroller->edgeDragging());
}

void PressThroughTest::edgeDragOutsideWins()
{
    m_list->setX(100);
    m_list->setWidth(500);
    m_scroller->setEdgeGesture(true, 20, m_root);
    QSignalSpy started(m_scroller, &PlatformScroller::edgeDragStarted);
    QObject *below = m_root->property("below").value<QObject *>();
    const QPoint start(5, 150); // left of the list: the strip only
    touchPress(start);
    QCOMPARE(count(below, "presses"), 0);
    const QPoint end = touchDrag(start, QPoint(8, 0), 5);
    QCOMPARE(started.size(), 1);
    touchRelease(end);
    QVERIFY(!m_scroller->edgeDragging());
}

// the page ignores pointers (popped, or a back swipe runs): neither the rows nor what lies
// below the list get a press, as under Flutter's IgnorePointer over the page
void PressThroughTest::contentIgnoredSwallowsPresses()
{
    QObject *below = m_root->property("below").value<QObject *>();
    QQuickItem *b = button(2);
    m_scroller->setContentIgnored(true);
    touchPress(onButton(2));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(onButton(2));
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(below, "presses"), 0);
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(contentY(m_list), 0.0);

    m_scroller->setContentIgnored(false);
    touchPress(onButton(2));
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 1);
}

// tapEnabled without pressThrough: tapped(), the rows get nothing
void PressThroughTest::oldModeUnchanged()
{
    m_scroller->setPressThrough(false);
    m_scroller->setProperty("tapEnabled", true);
    QSignalSpy tapped(m_scroller, &PlatformScroller::tapped);
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(onButton(2));
    QCOMPARE(tapped.size(), 1);
    QVERIFY(pressLog(b).isEmpty());
    QCOMPARE(count(b, "clicks"), 0);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, onButton(2));
    QCOMPARE(tapped.size(), 2);
    QVERIFY(pressLog(b).isEmpty());
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    // Qt Quick merges touch moves until the next frame otherwise (see main.cpp)
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::PressThroughTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "pressthroughtest.moc"
