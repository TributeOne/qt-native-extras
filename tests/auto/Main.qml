// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Core
import NativeExtras.Navigation
import NativeExtras.Physics
import NativeExtras.Shell
import NativeExtrasTestHost

// Host app of the automated tests: an AppShell with two tabs, each a PageNavigator with a
// long list page whose rows open a detail page, and a search tab. Two more pages exist for
// the route test's shell checks only (openInsetPage).
// tools/compare_physics.py and tools/compare_route.py start it with a test switch; without
// one it can be used by hand.
//
// Switches: --physics-test=<scenario|all|live-fling|clamping-live-fling>
//           [--physics-out=<file or directory>]
//           [--physics-dpr=<x>]  --route-test=<scenario|all> [--route-out=<file or directory>]
//           --frame-log (frame episodes on the console)  --back-swipe (opens an item and
//           swipes back in real time)
//           --shell=native|qtquick (the shell's backend; default: native where available)
//           --tab=<index> --open=<item> --accessory (start in that tab, with that item's
//           page open, with the accessory bar: for screenshots of a device, which cannot
//           be tapped from a script)
Window {
    id: win

    readonly property list<string> args: Qt.application.arguments
    readonly property int itemCount: 400
    // a test runs: the list's margins are fixed (the content extent the physics tests'
    // reference numbers were recorded with); else they are what the shell's bars cover
    readonly property bool testing: argValue("physics-test") !== "" || argValue("route-test") !== ""
    readonly property real topInset: testing ? 88 : shell.topInset
    readonly property real bottomInset: testing ? 146 : shell.bottomInset

    property int currentTab: 0
    readonly property list<PageNavigator> stacks: [stack0, stack1]
    readonly property PageNavigator stack: stacks[currentTab]

    function argValue(name: string): string {
        const prefix = "--" + name + "=";
        for (const arg of args) {
            if (arg.startsWith(prefix))
                return arg.slice(prefix.length);
        }
        return "";
    }

    // immediate: without the transition, like an initial page. Untyped parameters: the
    // route test calls this with QVariant arguments.
    function openItem(index, immediate) {
        stack.push(detailPage, { item: index }, immediate === true);
    }

    // a page of controls, without a scroller
    function openControls(immediate) {
        stack.push(controlsPage, {}, immediate === true);
    }

    // A list page whose margins are the insets the shell gives it (AppShell.topInset), also
    // while a test runs: a plain ListView, or one with a PlatformScroller. It sets no
    // NavigationBar property.
    function openInsetPage(plain) {
        stack.push(plain === true ? plainPage : insetPage, {}, true);
    }

    // NavigationBar properties of the top page, set for the first time after its push
    function setTopTitle(title) {
        (stack.currentItem as Item).NavigationBar.title = title;
    }

    function addTopAction() {
        (stack.currentItem as Item).NavigationBar.trailingActions.push(lateAction);
    }

    // A back button inside the page, in Flutter's terms: a page ignores touches while a
    // back swipe runs. (The shell's own back button waits for the swipe's end instead.)
    function goBack() {
        if (!stack.userGestureInProgress)
            stack.pop();
    }

    // the route test uses the reference's 430 lp (iPhone 15 Pro Max)
    width: argValue("route-test") !== "" ? 430 : 420
    height: 860
    visible: true
    color: "#0b0b0f"
    // not on iOS: Qt's VoiceOver bridge reads a window title as an element over everything
    title: Qt.platform.os === "ios" ? "" : "NativeExtras test host"
    // the content extends under the status bar and the home indicator or gesture bar
    flags: Qt.platform.os === "ios" || Qt.platform.os === "android"
           ? Qt.Window | Qt.ExpandedClientAreaHint : Qt.Window

    Component.onCompleted: {
        FrameLog.window = win;
        if (argValue("tab") !== "")
            currentTab = parseInt(argValue("tab"));
        if (argValue("open") !== "")
            openItem(parseInt(argValue("open")), true);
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
            if (!ok || !name.endsWith("live-fling")) // the live flings quit when they are done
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
        // one pixel high: the thinnest thing a page can scroll under the bars, for the
        // route test's check of the drawn scroll edge effect
        Rectangle {
            x: 16
            y: parent.height - height
            width: parent.width - 16
            height: 1 / Screen.devicePixelRatio
            color: "#48484a"
        }
    }

    // A page: a ListView scrolled by a PlatformScroller, so the ListView itself is not
    // interactive. PageNavigator finds the scroller through the property of that name.
    component ScrollPage: ListView {
        id: page

        readonly property PlatformScroller scroller: PlatformScroller {
            target: page
        }

        interactive: false
        // no current item: a ListView keeps it alive however far it scrolled away
        currentIndex: -1
        topMargin: win.topInset
        bottomMargin: win.bottomInset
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

            NavigationBar.title: "Item " + (item + 1)
            NavigationBar.trailingActions: [
                ShellAction {
                    text: "Back"
                    icon.name: "arrow.uturn.backward"
                    onTriggered: win.goBack()
                }
            ]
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

    // A page of plain controls: no scroller, so the back swipe is the navigator's own edge
    // strip. The button lies inside the strip (the route test taps and drags it at y = 400).
    Component {
        id: controlsPage

        Item {
            id: controls

            property int clicks: 0

            NavigationBar.title: "Controls"

            Button {
                x: 4
                y: 380
                width: 160
                height: 40
                text: "Clicked " + controls.clicks
                onClicked: controls.clicks++
            }
        }
    }

    // The pages of openInsetPage(): their margins follow the shell's insets
    Component {
        id: plainPage

        ListView {
            currentIndex: -1
            topMargin: AppShell.topInset
            bottomMargin: AppShell.bottomInset
            model: 60
            delegate: ItemRow {}
        }
    }

    Component {
        id: insetPage

        ScrollPage {
            topMargin: AppShell.topInset
            bottomMargin: AppShell.bottomInset
            model: 60
            delegate: ItemRow {}
        }
    }

    ShellAction {
        id: lateAction

        text: "Late"
    }

    AppShell {
        id: shell

        anchors.fill: parent
        backend: win.argValue("shell") === "qtquick" ? AppShell.QtQuick
                 : win.argValue("shell") === "native" ? AppShell.Native : AppShell.Automatic
        currentIndex: win.currentTab
        onCurrentIndexChanged: win.currentTab = currentIndex
        accessory: ShellAccessory {
            visible: win.args.includes("--accessory")
            title: "Test host"
            // the frame rate of the last frame episode
            subtitle: FrameLog.fps + " fps"
            actions: [
                ShellAction {
                    text: "Open item"
                    icon.name: "plus"
                    onTriggered: win.openItem(0, false)
                }
            ]
        }

        // one page stack per tab
        ShellTab {
            title: "Tab 1"
            icon.name: "1.circle"

            PageNavigator {
                id: stack0

                property int tab: 0

                pageColor: win.color
                initialPage: listPage
            }
        }
        ShellTab {
            title: "Tab 2"
            icon.name: "2.circle"

            PageNavigator {
                id: stack1

                property int tab: 1

                pageColor: win.color
                initialPage: listPage
            }
        }
        ShellTab {
            id: searchTab

            title: "Search"
            role: ShellTab.Search

            Text {
                x: 24
                y: shell.topInset + 24
                text: "Search text: \"" + searchTab.searchText + "\""
                color: "white"
                font.pixelSize: 17
            }
        }
    }
}
