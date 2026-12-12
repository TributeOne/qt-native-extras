// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Physics
import NativeExtras.Shell

// NativeExtras.Physics on a list like a music app's track list: rows of different heights
// (a title and a subtitle, and every few rows a title or a subtitle that wraps), so the
// ListView estimates the rows it has not created and moves its originY and contentHeight
// while it scrolls; and a header whose resume card appears 600 ms after the page opened, so
// the top bound moves while the list may already be scrolling. The scroller keeps its
// position through the list's own fixups (see PlatformScroller's class comment). The
// scroller runs in the pressThrough mode: the rows, the filter buttons and the rows' "more"
// buttons get their presses, and the "more" button opens a menu over the list.
ListView {
    id: list

    // the resume card is shown (the header grows by its height)
    property bool resumeShown: false

    // PageNavigator looks for a property with this name (the back swipe goes through it)
    readonly property PlatformScroller scroller: PlatformScroller {
        target: list
        pressThrough: true
    }

    function title(index: int): string {
        const number = index + 1;
        return index % 7 === 3
                ? qsTr("Track %1, a long title that takes more than one line in the list").arg(number)
                : qsTr("Track %1").arg(number);
    }

    function subtitle(index: int): string {
        return index % 11 === 6
                ? qsTr("Artist name, second artist name and a third artist name · Album name with a long subtitle")
                : qsTr("Artist name · Album name");
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "trackListPage"
    interactive: false
    currentIndex: -1
    topMargin: AppShell.topInset
    bottomMargin: AppShell.bottomInset
    model: 150
    header: Column {
        width: list.width
        padding: 16
        spacing: 12

        // a filter row like segments; it filters nothing
        Row {
            spacing: 8

            ButtonGroup {
                id: filters
            }
            Repeater {
                model: [qsTr("All"), qsTr("Downloaded"), qsTr("Favorites")]

                Button {
                    required property string modelData
                    required property int index

                    text: modelData
                    checkable: true
                    checked: index === 0
                    ButtonGroup.group: filters
                }
            }
        }

        Loader {
            width: parent.width - parent.leftPadding - parent.rightPadding
            active: list.resumeShown
            sourceComponent: Frame {
                Column {
                    width: parent.width
                    spacing: 4

                    Label {
                        width: parent.width
                        font.bold: true
                        text: qsTr("Resume")
                    }
                    Label {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: qsTr("Track 12 · Artist name. Pick up where you stopped.")
                    }
                }
            }
        }
    }
    delegate: ItemDelegate {
        id: row

        required property int index

        width: ListView.view ? ListView.view.width : 0
        // room for the "more" button at the right
        rightPadding: moreButton.width + 8
        contentItem: Column {
            spacing: 2

            Label {
                width: parent.width
                wrapMode: Text.Wrap
                text: list.title(row.index)
            }
            Label {
                width: parent.width
                wrapMode: Text.Wrap
                opacity: 0.7
                font.pixelSize: 13
                text: list.subtitle(row.index)
            }
        }

        ToolButton {
            id: moreButton

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            // a horizontal ellipsis: the gallery has no icon set of its own
            text: "⋯"
            Accessible.name: qsTr("More")
            onClicked: trackMenu.popup(moreButton, 0, moreButton.height)
        }
    }

    NavigationBar.title: qsTr("Track list")

    Timer {
        interval: 600
        running: true
        onTriggered: list.resumeShown = true
    }

    Menu {
        id: trackMenu

        MenuItem {
            text: qsTr("Play next")
        }
        MenuItem {
            text: qsTr("Add to queue")
        }
        MenuItem {
            text: qsTr("Add to playlist")
        }
        MenuItem {
            text: qsTr("Go to album")
        }
    }
}
