// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Shell

// NativeExtras.Shell: the accessory bar above the tab bar. Main.qml declares it
// (AppShell.accessory); this page changes it while it is shown.
Item {
    id: page

    required property ShellAccessory accessory
    required property int taps
    required property int actionsTriggered

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "accessoryPage"
    NavigationBar.title: qsTr("Accessory bar")

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: page.AppShell.topInset + 8
        anchors.bottomMargin: page.AppShell.bottomInset + 8
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 8

        Switch {
            text: qsTr("Show the accessory bar")
            checked: page.accessory.visible
            onToggled: page.accessory.visible = checked
        }
        Label {
            text: qsTr("Title")
        }
        TextField {
            Layout.fillWidth: true
            text: page.accessory.title
            onTextEdited: page.accessory.title = text
        }
        Label {
            text: qsTr("Subtitle")
        }
        TextField {
            Layout.fillWidth: true
            text: page.accessory.subtitle
            onTextEdited: page.accessory.subtitle = text
        }
        Label {
            text: qsTr("Taps on the bar: %1").arg(page.taps)
        }
        Label {
            text: qsTr("Its action triggered: %1").arg(page.actionsTriggered)
        }
        Item {
            Layout.fillHeight: true
        }
    }
}
