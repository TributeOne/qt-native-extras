// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Physics
import NativeExtras.Shell

// NativeExtras.Physics: three lists side by side, turned by PageScroller. A finger that goes
// sideways turns the page, one that goes up or down scrolls the list; the back swipe from the
// left edge still goes back. The buttons move to a page (goTo), and the bar under them
// follows `page`, also between two pages.
Item {
    id: root

    readonly property list<string> names: [qsTr("One"), qsTr("Two"), qsTr("Three")]

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "sidePagesPage"

    NavigationBar.title: qsTr("Pages side by side")

    Row {
        id: buttons

        y: root.AppShell.topInset

        Repeater {
            model: root.names

            Button {
                required property int index
                required property string modelData

                width: root.width / root.names.length
                flat: true
                text: modelData
                onClicked: scroller.goTo(index, 300)
            }
        }
    }

    Rectangle {
        id: mark

        x: scroller.page * width
        anchors.top: buttons.bottom
        width: root.width / root.names.length
        height: 2
        color: palette.highlight
    }

    PageScroller {
        id: scroller

        anchors.top: mark.bottom
        anchors.bottom: parent.bottom
        width: parent.width
        clip: true
        target: pages

        ListView {
            id: pages

            anchors.fill: parent
            orientation: ListView.Horizontal
            interactive: false
            model: root.names
            delegate: ListView {
                id: list

                required property int index
                required property string modelData
                readonly property PlatformScroller scroller: PlatformScroller {
                    target: list
                    pressThrough: true
                }

                width: ListView.view.width
                height: ListView.view.height
                interactive: false
                bottomMargin: root.AppShell.bottomInset
                model: 100
                delegate: ItemDelegate {
                    required property int index

                    width: list.width
                    text: qsTr("%1, item %2").arg(list.modelData).arg(index + 1)
                }
            }
        }
    }
}
