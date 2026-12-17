// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Menus
import NativeExtras.Shell

// NativeExtras.Menus: a PopupMenu opens a Menu of Qt Quick Controls as the system's menu or as
// itself. Its entries change each time it opens (aboutToShow), one is disabled, one checkable,
// one is hidden while the switch is off, one destroys something, and two are in a submenu. The
// backend can be switched while the app runs; it counts from the next opening.
Item {
    id: page

    property string chosen: qsTr("nothing yet")
    property bool kept: false

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "menuPage"
    NavigationBar.title: qsTr("Menus")

    PopupMenu {
        id: popupMenu

        menu: Menu {
            id: menu

            property int openings: 0

            onAboutToShow: {
                openings++;
                counted.text = qsTr("Opened %1 times").arg(openings);
            }

            MenuItem {
                text: qsTr("Edit")
                // an SF Symbol in the system's menu on iOS
                icon.name: "pencil"
                onTriggered: page.chosen = text
            }
            MenuItem {
                id: counted

                onTriggered: page.chosen = text
            }
            MenuItem {
                text: qsTr("Keep on this device")
                checkable: true
                checked: page.kept
                onTriggered: {
                    page.kept = checked;
                    page.chosen = text;
                }
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Share (not offered)")
                enabled: false
            }
            MenuItem {
                text: qsTr("Hidden entry")
                visible: hiddenSwitch.checked
                height: visible ? implicitHeight : 0
                onTriggered: page.chosen = text
            }
            Menu {
                title: qsTr("Move to")

                MenuItem {
                    text: qsTr("Top")
                    onTriggered: page.chosen = text
                }
                MenuItem {
                    text: qsTr("Bottom")
                    onTriggered: page.chosen = text
                }
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Delete")
                icon.name: "trash"
                PopupMenu.destructive: true
                onTriggered: page.chosen = text
            }
        }
    }

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: page.AppShell.topInset + 16
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        Button {
            id: menuButton

            objectName: "menuButton"
            text: qsTr("Open the menu")
            onClicked: popupMenu.popup(menuButton)
        }
        Switch {
            id: hiddenSwitch

            text: qsTr("Show the hidden entry")
        }
        Label {
            objectName: "menuChosen"
            text: qsTr("Chosen: %1").arg(page.chosen)
        }
        Label {
            Layout.topMargin: 8
            text: qsTr("Backend")
        }
        ComboBox {
            Layout.fillWidth: true
            // in the order of PopupMenu.Backend
            model: [qsTr("Automatic"), qsTr("Native"), qsTr("Qt Quick")]
            currentIndex: popupMenu.backend
            onActivated: index => popupMenu.backend = index
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Next menu: %1. The system's menus are %2 on this system.")
                .arg(popupMenu.activeBackend === PopupMenu.Native ? qsTr("native")
                                                                  : qsTr("Qt Quick"))
                .arg(popupMenu.nativeAvailable ? qsTr("available") : qsTr("not available"))
        }
    }
}
