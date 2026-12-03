// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Core
import NativeExtras.Physics
import NativeExtras.Shell

// NativeExtras.Physics: a long list scrolled by PlatformScroller (drag, fling, and at both
// ends the bounce of iOS or the stretch of Android). The button in the bar switches between
// the two behaviors, so both can be tried on one device; "Platform" is the default.
// The ListView itself is not interactive; its margins are the shell's insets,
// so the rows scroll under the bars. The label in the corner shows the frame rate of the
// last run of frames (FrameLog.fps), e.g. 120 while scrolling on a 120 Hz display.
ListView {
    id: list

    readonly property PlatformScroller scroller: PlatformScroller {
        target: list
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "scrollPhysicsPage"
    interactive: false
    currentIndex: -1
    topMargin: AppShell.topInset
    bottomMargin: AppShell.bottomInset
    model: 400
    delegate: ItemDelegate {
        required property int index

        width: ListView.view ? ListView.view.width : 0
        text: qsTr("Item %1").arg(index + 1)
    }

    NavigationBar.title: qsTr("Scroll physics")
    NavigationBar.trailingActions: [physicsAction]

    ShellAction {
        id: physicsAction

        // in the order of PlatformScroller.Physics
        readonly property list<string> names: [qsTr("Platform"), qsTr("Bouncing"), qsTr("Clamping")]

        text: names[list.scroller.physics]
        onTriggered: list.scroller.physics = (list.scroller.physics + 1) % 3
    }

    // FrameLog measures the window it is given; only while this page exists
    Binding {
        target: FrameLog
        property: "window"
        value: list.Window.window
    }

    Label {
        id: fpsLabel

        // not a row: a child of a ListView would scroll with its content otherwise
        parent: list
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.rightMargin: 8
        anchors.topMargin: list.AppShell.topInset + 8
        z: 2
        padding: 4
        text: qsTr("%1 fps").arg(FrameLog.fps)
        Accessible.ignored: true
        background: Rectangle {
            color: fpsLabel.palette.window
            opacity: 0.8
            radius: 4
        }
    }
}
