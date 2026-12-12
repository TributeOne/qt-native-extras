// SPDX-License-Identifier: BSD-3-Clause
// Tests of PlatformScroller's pressThrough mode through real events in a window: rows that
// are Qt Quick Controls get their presses (held for the press timeout under a finger, at
// once from a mouse) and lose them when the scroller's drag wins; a drag handle marked with
// PlatformScroller.pressAtOnce gets its press at once. Runs offscreen.
#include "flutterphysics.h"
#include "platformscroller.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlEngineExtensionPlugin>
#include <QQuickView>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>

#include <memory>

// the scene sets PlatformScroller.pressAtOnce in QML
Q_IMPORT_QML_PLUGIN(NativeExtras_PhysicsPlugin)

namespace NativeExtras {

// Two lists of the same rows, the second one closed (a page that is pushed over the first
// one in the two-page case), something below them that takes presses, and two popups.
// Row i lies at y = 60 i - contentY; its button (with a smaller button inside) spans x 20 to
// 320, a slider x 340 to 580, a drag handle (a MouseArea that keeps its grab, marked with
// pressAtOnce) x 584 to 600; x 325 to 335 and 580 to 584 are blank.
static const char *const kScene = R"(
import QtQuick
import QtQuick.Controls.Basic
import NativeExtras.Physics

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
        MouseArea {
            objectName: "handle"
            x: 584
            y: 5
            width: 16
            height: 50
            preventStealing: true
            PlatformScroller.pressAtOnce: true

            property var pressLog: []
            property int moves: 0
            property int cancels: 0
            property int releases: 0

            onPressedChanged: pressLog.push(pressed)
            onPositionChanged: moves++
            onCanceled: cancels++
            onReleased: releases++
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
    void pressAtOnceGoesThroughAtOnce();
    void pressAtOnceOffWaits();
    void pressAtOnceWithoutKeptGrabIsStolen();
    void pressBesideHandleIsHeld();
    void pressAtOnceHiddenOrDisabled_data();
    void pressAtOnceHiddenOrDisabled();
    void pressAtOnceDestroyed();
    void pressAtOnceInRecycledDelegate_data();
    void pressAtOnceInRecycledDelegate();
    void pressAtOnceOutsideTarget();
    void pressAtOnceMouseAndOldMode();

private:
    QQuickItem *rowItem(QQuickItem *list, int index, const char *name) const;
    QQuickItem *button(int index) const { return rowItem(m_list, index, "button"); }
    QQuickItem *handle(int index) const { return rowItem(m_list, index, "handle"); }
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
    QPoint onHandle(int index) const { return onButton(index, 592); }
    static void setPressAtOnce(QObject *item, bool on)
    {
        QObject *attached = qmlAttachedPropertiesObject<PlatformScroller>(item);
        QVERIFY(attached);
        attached->setProperty("pressAtOnce", on);
    }
    // the items marked with pressAtOnce, in every window
    static QList<QQuickItem *> marked()
    {
        QList<QQuickItem *> items;
        for (const PlatformScrollerAttached *a : PlatformScrollerAttached::marked())
            items.append(a->m_item.data());
        return items;
    }
    // the marks of items inside scope, after the deferred deletes ran. Counted per scope:
    // the scene's lists create the rows of their cache buffer after the first frames, so
    // the size of the whole registry depends on timing.
    static int markedIn(const QQuickItem *scope)
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        int n = 0;
        for (const PlatformScrollerAttached *a : PlatformScrollerAttached::marked())
            n += a->m_item && scope->isAncestorOf(a->m_item);
        return n;
    }
    // the attached object is in the registry; compares the pointer only, so it also finds
    // an entry whose object is gone
    static bool isMarked(const PlatformScrollerAttached *attached)
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return PlatformScrollerAttached::marked().contains(attached);
    }
    // the scroller holds a touch press for the press timeout
    bool held() const { return m_scroller->m_heldPress != nullptr; }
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

// ---------------------------------------------------------------- pressAtOnce

// a drag handle in a row (Flutter's ReorderableDragStartListener): the press is not held,
// and the handle that keeps its grab gets the drag; the list does not scroll
void PressThroughTest::pressAtOnceGoesThroughAtOnce()
{
    QQuickItem *h = handle(2);
    QVERIFY(h);
    QVERIFY(marked().contains(h));
    const QPoint start = onHandle(2);
    touchPress(start);
    QVERIFY(!held());
    QVERIFY(pressed(h)); // no press timeout
    QCOMPARE(pressLog(h), (QVariantList { true }));
    const QPoint end = touchDrag(start, QPoint(0, -10), 4); // 40 lp, past the slop
    QVERIFY(count(h, "moves") >= 4);
    QVERIFY(pressed(h));
    QVERIFY(!dragging(m_scroller));
    QCOMPARE(count(h, "cancels"), 0);
    QCOMPARE(contentY(m_list), 0.0);
    touchRelease(end);
    QCOMPARE(pressLog(h), (QVariantList { true, false }));
    QCOMPARE(count(h, "releases"), 1);
    QCOMPARE(count(h, "cancels"), 0);
    QCOMPARE(contentY(m_list), 0.0);
    QVERIFY(!tracking(m_scroller));
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5)); // nothing replayed later
    QCOMPARE(pressLog(h).size(), 2);
}

// the same handle without pressAtOnce waits for the press timeout
void PressThroughTest::pressAtOnceOffWaits()
{
    QQuickItem *h = handle(2);
    QVERIFY(h);
    setPressAtOnce(h, false);
    QVERIFY(!marked().contains(h));
    touchPress(onHandle(2));
    QVERIFY(held());
    QVERIFY(!pressed(h));
    QTest::qWait(int(flutter::kPressTimeoutMs / 2));
    QVERIFY(!pressed(h));
    QTRY_VERIFY(pressed(h));
    touchRelease(onHandle(2));
    QCOMPARE(pressLog(h), (QVariantList { true, false }));
}

// an item that does not keep its grab: pressed at once, and the vertical drag still wins
void PressThroughTest::pressAtOnceWithoutKeptGrabIsStolen()
{
    QQuickItem *b = button(2);
    setPressAtOnce(b, true);
    touchPress(onButton(2));
    QVERIFY(!held());
    QVERIFY(pressed(b));
    const QPoint end = touchDrag(onButton(2), QPoint(0, -12), 12);
    QVERIFY(dragging(m_scroller));
    QVERIFY(!pressed(b));
    QCOMPARE(count(b, "cancels"), 1);
    touchRelease(end);
    QCOMPARE(count(b, "clicks"), 0);
    QCOMPARE(count(b, "cancels"), 1);
    QVERIFY(contentY(m_list) > 0.0);
}

void PressThroughTest::pressBesideHandleIsHeld()
{
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QVERIFY(held());
    QVERIFY(!pressed(b));
    QTRY_VERIFY(pressed(b));
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 1);
    // the blank strip right next to the handle
    touchPress(onButton(2, 582));
    QVERIFY(held());
    QTRY_VERIFY(!held()); // replayed after the timeout
    touchRelease(onButton(2, 582));
    QVERIFY(pressLog(handle(2)).isEmpty());
}

void PressThroughTest::pressAtOnceHiddenOrDisabled_data()
{
    QTest::addColumn<bool>("hidden");
    QTest::newRow("invisible") << true;
    QTest::newRow("disabled") << false;
}

void PressThroughTest::pressAtOnceHiddenOrDisabled()
{
    QFETCH(bool, hidden);
    QQuickItem *h = handle(2);
    if (hidden)
        h->setVisible(false);
    else
        h->setEnabled(false);
    touchPress(onHandle(2));
    QVERIFY(held());
    QTest::qWait(int(flutter::kPressTimeoutMs * 1.5));
    touchRelease(onHandle(2));
    QVERIFY(pressLog(h).isEmpty());
    // shown or enabled again, it goes through at once
    h->setVisible(true);
    h->setEnabled(true);
    touchPress(onHandle(2));
    QVERIFY(!held());
    QVERIFY(pressed(h));
    touchRelease(onHandle(2));
}

void PressThroughTest::pressAtOnceDestroyed()
{
    QQuickItem *row = button(2)->parentItem();
    const int before = markedIn(row);
    QCOMPARE(before, 1); // the row's handle
    auto *cover = new QQuickItem(row); // the whole row
    cover->setSize(row->size());
    setPressAtOnce(cover, true);
    const auto *attached = qobject_cast<PlatformScrollerAttached *>(
            qmlAttachedPropertiesObject<PlatformScroller>(cover, false));
    QVERIFY(attached);
    QVERIFY(isMarked(attached));
    QCOMPARE(markedIn(row), before + 1);
    touchPress(onButton(2));
    QVERIFY(!held());
    QVERIFY(pressed(button(2)));
    touchRelease(onButton(2));
    delete cover;
    QVERIFY(!isMarked(attached)); // no dangling entry
    QCOMPARE(markedIn(row), before);
    touchPress(onButton(2));
    QVERIFY(held());
    touchRelease(onButton(2));
    QCOMPARE(count(button(2), "clicks"), 2);
}

void PressThroughTest::pressAtOnceInRecycledDelegate_data()
{
    QTest::addColumn<bool>("reuse");
    QTest::newRow("destroyed") << false;
    QTest::newRow("reused") << true;
}

// rows that the ListView destroys or puts into its pool while their handles are marked
void PressThroughTest::pressAtOnceInRecycledDelegate()
{
    QFETCH(bool, reuse);
    m_list->setProperty("reuseItems", reuse);
    const QPointer<QQuickItem> h = handle(1);
    QVERIFY(h);
    QVERIFY(marked().contains(h.data()));
    m_list->setProperty("contentY", 3000.0); // row 1 leaves the cache
    QTRY_VERIFY(!handle(1));
    if (!reuse)
        QTRY_VERIFY(h.isNull());
    // every mark belongs to a live item: a destroyed row's handle has left the list
    for (QQuickItem *item : marked())
        QVERIFY(item);
    // a row that came in has its handle marked
    QQuickItem *h51 = handle(51);
    QVERIFY(h51);
    QVERIFY(marked().contains(h51));
    touchPress(onHandle(51));
    QVERIFY(!held());
    QVERIFY(pressed(h51));
    touchRelease(onHandle(51));
    // no rows at all: a press where a handle was is held as usual
    m_list->setProperty("model", 0);
    m_list->setProperty("contentY", 0.0);
    QTRY_VERIFY(!handle(1) && !handle(51));
    touchPress(onHandle(1));
    QVERIFY(held());
    touchRelease(onHandle(1));
    // the other list of the scene has rows with handles too
    const auto inList = [this] {
        int n = 0;
        for (QQuickItem *item : marked())
            n += item && m_list->isAncestorOf(item);
        return n;
    };
    if (!reuse)
        QTRY_COMPARE(inList(), 0);
}

// marked items outside the target: one below the list, one in a popup above it
void PressThroughTest::pressAtOnceOutsideTarget()
{
    auto *below = m_root->property("below").value<QQuickItem *>();
    setPressAtOnce(below, true);
    QQuickItem *b = button(2);
    touchPress(onButton(2));
    QVERIFY(held());
    QVERIFY(!pressed(b));
    touchRelease(onButton(2));
    QCOMPARE(count(b, "clicks"), 1);
    QCOMPARE(count(below, "presses"), 0);

    QObject *popup = m_root->property("popup").value<QObject *>();
    QObject *pb = m_root->property("popupButton").value<QObject *>();
    setPressAtOnce(pb, true);
    QMetaObject::invokeMethod(popup, "open");
    QTRY_VERIFY(popup->property("opened").toBool());
    const QPoint start(200, 200);
    touchPress(start);
    QVERIFY(pressed(pb));
    QVERIFY(!tracking(m_scroller));
    const QPoint end = touchDrag(start, QPoint(0, -8), 8);
    QVERIFY(!tracking(m_scroller));
    QCOMPARE(count(pb, "cancels"), 0);
    touchRelease(end);
    QCOMPARE(contentY(m_list), 0.0);
    QCOMPARE(count(pb, "clicks"), 1);
}

// the mouse reaches the handle at once anyway; without pressThrough the scroller takes all
void PressThroughTest::pressAtOnceMouseAndOldMode()
{
    QQuickItem *h = handle(2);
    const QPoint start = onHandle(2);
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, start);
    QVERIFY(pressed(h));
    QTest::mouseMove(m_view.get(), start + QPoint(0, -20));
    QTest::mouseMove(m_view.get(), start + QPoint(0, -40));
    QVERIFY(pressed(h));
    QVERIFY(!dragging(m_scroller));
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, start + QPoint(0, -40));
    QCOMPARE(pressLog(h), (QVariantList { true, false }));
    QCOMPARE(count(h, "cancels"), 0);
    QCOMPARE(contentY(m_list), 0.0);

    m_scroller->setPressThrough(false);
    m_scroller->setProperty("tapEnabled", true);
    QSignalSpy tapped(m_scroller, &PlatformScroller::tapped);
    touchPress(start);
    QVERIFY(!pressed(h));
    touchRelease(start);
    QCOMPARE(tapped.size(), 1);
    QCOMPARE(pressLog(h).size(), 2);
    touchPress(start);
    const QPoint end = touchDrag(start, QPoint(0, -12), 6);
    QVERIFY(dragging(m_scroller));
    touchRelease(end);
    QVERIFY(contentY(m_list) > 0.0);
    QCOMPARE(pressLog(h).size(), 2);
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
