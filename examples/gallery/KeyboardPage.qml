// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Shell

// Keyboard: the software keyboard as an inset of the window. The bar at the bottom holds a
// text field and stands on the keyboard (y from Keyboard.inset), as a message composer
// would; it has to move with the keyboard, frame by frame, without a gap or an overlap.
// The page turns Qt's own way off when it opens (Keyboard.followsCursor: false), as an app
// that pads with the inset does; the switch turns it back on (the whole window moves up for
// the cursor).
Item {
    id: page

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "keyboardPage"
    NavigationBar.title: qsTr("Keyboard")
    Component.onCompleted: Keyboard.followsCursor = false

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: page.AppShell.topInset + 16
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        Switch {
            objectName: "followsCursorSwitch"
            text: qsTr("Let Qt move the window (Qt's default)")
            checked: Keyboard.followsCursor
            onToggled: Keyboard.followsCursor = checked
        }
        Label {
            objectName: "keyboardValues"
            text: qsTr("window scroll %1; inset %2 of %3, visible %4, animation %5 ms")
                    .arg(Keyboard.followsCursor ? qsTr("ON") : qsTr("off"))
                    .arg(Keyboard.inset.toFixed(1)).arg(Keyboard.targetInset.toFixed(1))
                    .arg(Keyboard.visible).arg(Keyboard.animationDuration)
        }
        TextField {
            objectName: "topField"
            Layout.fillWidth: true
            placeholderText: qsTr("A field at the top")
        }
    }

    Rectangle {
        id: composer

        x: 0
        width: page.width
        height: 56
        y: page.height - Math.max(Keyboard.inset, page.AppShell.bottomInset) - height
        color: palette.alternateBase

        TextField {
            objectName: "bottomField"
            anchors.fill: parent
            anchors.margins: 8
            placeholderText: qsTr("A field on the keyboard")
        }
    }
}
