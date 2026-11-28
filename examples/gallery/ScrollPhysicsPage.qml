// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Core
import NativeExtras.Physics
import NativeExtras.Shell

// NativeExtras.Physics: a long list scrolled by BouncingScroller (drag, fling, bounce at
// both ends). The ListView itself is not interactive; its margins are the shell's insets,
// so the rows scroll under the bars. The label in the corner shows the frame rate of the
// last run of frames (FrameLog.fps), e.g. 120 while scrolling on a 120 Hz display.
ListView {
    id: list

    readonly property BouncingScroller scroller: BouncingScroller {
        target: list
    }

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
