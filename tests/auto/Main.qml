// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import NativeExtras.Core
import NativeExtras.Media
import NativeExtras.Navigation
import NativeExtras.Physics
import NativeExtrasTestHost

// Host app of the automated tests: two tabs, each a PageNavigator with a long list page
// whose rows open a detail page. tools/compare_physics.py and tools/compare_route.py start
// it with a test switch; without one it can be used by hand.
//
// Switches: --physics-test=<scenario|all|live-fling> [--physics-out=<file or directory>]
//           [--physics-dpr=<x>]  --route-test=<scenario|all> [--route-out=<file or directory>]
//           --frame-log (frame episodes on the console)  --back-swipe (opens an item and
//           swipes back in real time)  --media (logs SystemMedia.available)
Window {
    id: win

    readonly property list<string> args: Qt.application.arguments
    readonly property int itemCount: 400
    // the list's margins: the bars below cover them (and give the physics tests the content
    // extent their reference numbers were recorded with)
    readonly property real topInset: 88
    readonly property real bottomInset: 146

    property int currentTab: 0
    readonly property list<PageNavigator> stacks: [stack0, stack1]
    readonly property PageNavigator stack: stacks[currentTab]

    // Bar model: what an app with a navigation bar outside the navigator (e.g. a native
    // one) would forward to it. A push is reported in openItem, a pop in goBack and when
    // the navigator's back swipe decided to pop (gesturePopped). The route test checks that
    // each page change is reported exactly once (tests/auto/routetest.cpp).
    property int barPushes: 0
    property int barPops: 0
    property list<int> barDepths: [0, 0]

    function argValue(name: string): string {
        const prefix = "--" + name + "=";
        for (const arg of args) {
            if (arg.startsWith(prefix))
                return arg.slice(prefix.length);
        }
        return "";
    }

    function changeBarDepth(tab: int, delta: int) {
        const depths = [barDepths[0], barDepths[1]];
        depths[tab] = Math.max(0, depths[tab] + delta);
        barDepths = depths;
    }

    function resetBars() {
        barDepths = [0, 0];
    }

    // immediate: without the transition, like an initial page. Untyped parameters: the
    // route test calls this with QVariant arguments.
    function openItem(index, immediate) {
        stack.push(detailPage, { item: index }, immediate === true);
        barPushes++;
        changeBarDepth(currentTab, 1);
    }

    // The back button. It belongs to the page in Flutter's terms, and a page ignores
    // touches while a back swipe runs.
    function goBack() {
        if (stack.userGestureInProgress || !stack.pop())
            return;
        reportPop(currentTab);
    }

    function reportPop(tab: int) {
        barPops++;
        changeBarDepth(tab, -1);
    }

    // the route test uses the reference's 430 lp (iPhone 15 Pro Max)
    width: argValue("route-test") !== "" ? 430 : 420
    height: 860
    visible: true
    color: "#0b0b0f"
    title: "NativeExtras test host"

    Component.onCompleted: {
        FrameLog.window = win;
        if (args.includes("--media"))
            console.log("SystemMedia.available:", SystemMedia.available);
    }

    // scroll physics test on the current page's scroller (physicstest.cpp), then quit
    Timer {
        interval: 600
        running: win.argValue("physics-test") !== ""
        onTriggered: {
            const page = win.stack.currentItem as ScrollPage;
            const name = win.argValue("physics-test");
            const scroller = page ? page.scroller : null;
            const ok = TestDriver.runPhysicsTest(scroller, name, win.argValue("physics-out"));
            if (!ok || name !== "live-fling") // live-fling quits when it is done
                Qt.exit(ok ? 0 : 1);
        }
    }

    // page transition test on the current tab's navigator (routetest.cpp), then quit
    Timer {
        interval: 600
        running: win.argValue("route-test") !== ""
        onTriggered: {
            const ok = TestDriver.runRouteTest(win.stack, win.argValue("route-test"),
                                               win.argValue("route-out"));
            Qt.exit(ok ? 0 : 1);
        }
    }

    // --back-swipe: open an item, then swipe back in real time
    Timer {
        interval: 1000
        running: win.args.includes("--back-swipe")
        onTriggered: {
            win.openItem(5, false);
            swipeTimer.start();
        }
    }
    Timer {
        id: swipeTimer

        interval: 1000
        onTriggered: TestDriver.backSwipe(win.stack)
    }

    component ItemRow: Item {
        id: row

        required property int index

        width: ListView.view ? ListView.view.width : 0
        height: 76

        Rectangle {
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            width: 60
            height: 60
            radius: 8
            color: Qt.hsla((row.index * 37 % 360) / 360, 0.5, 0.45, 1)
        }
        Text {
            x: 90
            anchors.verticalCenter: parent.verticalCenter
            text: "Item " + (row.index + 1)
            color: "white"
            font.pixelSize: 17
        }
    }

    // A page: a ListView scrolled by a BouncingScroller, so the ListView itself is not
    // interactive. PageNavigator finds the scroller through the property of that name.
    component ScrollPage: ListView {
        id: page

        readonly property BouncingScroller scroller: BouncingScroller {
            target: page
        }

        interactive: false
        // no current item: a ListView keeps it alive however far it scrolled away
        currentIndex: -1
        topMargin: win.topInset
        bottomMargin: win.bottomInset
    }

    component BarButton: Rectangle {
        id: button

        property alias text: label.text
        property bool highlighted: false

        signal clicked

        width: label.implicitWidth + 28
        height: 36
        radius: 18
        color: highlighted ? "#40ffffff" : "#20ffffff"

        Text {
            id: label

            anchors.centerIn: parent
            color: "white"
            font.pixelSize: 15
        }
        TapHandler {
            onTapped: button.clicked()
        }
    }

    // The list page: row taps come from the scroller, which takes every touch.
    Component {
        id: listPage

        ScrollPage {
            id: list

            scroller.tapEnabled: true
            model: win.itemCount
            delegate: ItemRow {}

            Connections {
                target: list.scroller

                function onTapped(x: real, y: real) {
                    const row = list.itemAt(x, y) as ItemRow;
                    if (row)
                        win.openItem(row.index, false);
                }
            }
        }
    }

    // The detail page: a header and a short list. Nothing to tap, so a drag starts at touch
    // down; in the back swipe strip it competes with the navigator's edge drag.
    Component {
        id: detailPage

        ScrollPage {
            id: detail

            property int item: 0

            model: 24
            header: Item {
                width: detail.width
                height: 260

                Rectangle {
                    anchors.centerIn: parent
                    width: 200
                    height: 200
                    radius: 16
                    color: Qt.hsla((detail.item * 37 % 360) / 360, 0.5, 0.45, 1)

                    Text {
                        anchors.centerIn: parent
                        text: "Item " + (detail.item + 1)
                        color: "white"
                        font.pixelSize: 24
                        font.bold: true
                    }
                }
            }
            delegate: Item {
                id: line

                required property int index

                width: ListView.view ? ListView.view.width : 0
                height: 52

                Text {
                    x: 24
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Line " + (line.index + 1)
                    color: "white"
                    font.pixelSize: 17
                }
            }
        }
    }

    // one page stack per tab
    PageNavigator {
        id: stack0

        property int tab: 0

        anchors.fill: parent
        visible: win.currentTab === tab
        pageColor: win.color
        initialPage: listPage
        onGesturePopped: win.reportPop(tab)
    }
    PageNavigator {
        id: stack1

        property int tab: 1

        anchors.fill: parent
        visible: win.currentTab === tab
        pageColor: win.color
        initialPage: listPage
        onGesturePopped: win.reportPop(tab)
    }

    // top bar: back button, title and the frame rate of the last frame episode
    Rectangle {
        width: win.width
        height: win.topInset
        color: "#c0101016"

        BarButton {
            x: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            visible: win.stack.depth > 1
            text: "Back"
            onClicked: win.goBack()
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            text: win.stack.depth > 1 ? "Detail" : "Tab " + (win.currentTab + 1)
            color: "white"
            font.pixelSize: 17
            font.bold: true
        }
        Text {
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            text: FrameLog.fps + " fps"
            color: "#a0a0aa"
            font.pixelSize: 14
        }
    }

    // bottom bar: the tabs
    Rectangle {
        y: win.height - height
        width: win.width
        height: win.bottomInset
        color: "#c0101016"

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 16
            spacing: 12

            Repeater {
                model: 2

                BarButton {
                    required property int index

                    text: "Tab " + (index + 1)
                    highlighted: win.currentTab === index
                    onClicked: win.currentTab = index
                }
            }
        }
    }
}
