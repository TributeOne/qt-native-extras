// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Dialogs
import NativeExtras.Shell

// NativeExtras.Dialogs: GlassBox shows a small form of this page in a box in the middle of
// the screen: of the system's glass where the system has it, or a pane of Qt Quick Controls.
// The form is an item of the page that shows nowhere else; an empty name puts a line under
// the field, and the box grows with it. The long form is higher than the screen and scrolls.
// The glass has the system's appearance (colorScheme is left alone), as the gallery's default
// style has. "Discard" asks with an Alert over the box; the switch closes the box under that
// alert. The page's own field shows what the keyboard's inset does when a box opens over a
// page that has the keyboard.
Item {
    id: page

    property int backend: GlassBox.Automatic
    property string result: qsTr("none yet")
    property string problem: ""
    property bool longForm: false
    property bool closeUnderAlert: false

    function ask() {
        page.problem = "";
        nameField.text = "";
        box.open();
        if (!box.opened)
            page.result = qsTr("no box on this system with this backend");
    }

    function save() {
        if (nameField.text.trim() === "") {
            page.problem = qsTr("A playlist needs a name.");
            return;
        }
        page.result = qsTr("saved as \"%1\"").arg(nameField.text.trim());
        box.close();
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "glassBoxPage"
    NavigationBar.title: qsTr("Glass box")

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: page.AppShell.topInset + 16
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        Button {
            text: qsTr("Name a playlist")
            onClicked: page.ask()
        }
        Label {
            objectName: "glassBoxResult"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Last result: %1").arg(page.result)
        }
        Switch {
            id: outsideSwitch

            text: qsTr("A press beside the box closes it")
            checked: true
        }
        Switch {
            text: qsTr("A long form, which scrolls")
            checked: page.longForm
            onToggled: page.longForm = checked
        }
        Switch {
            text: qsTr("Close the box 3 s after \"Discard\" is asked")
            checked: page.closeUnderAlert
            onToggled: page.closeUnderAlert = checked
        }
        TextField {
            Layout.fillWidth: true
            placeholderText: qsTr("A field of the page")
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Keyboard: inset %1, visible %2")
                .arg(Keyboard.inset.toFixed(1)).arg(Keyboard.visible)
        }
        Label {
            Layout.topMargin: 8
            text: qsTr("Backend")
        }
        ComboBox {
            Layout.fillWidth: true
            // in the order of GlassBox.Backend
            model: [qsTr("Automatic"), qsTr("Native"), qsTr("Qt Quick")]
            currentIndex: page.backend
            onActivated: index => page.backend = index
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Next box: %1. The system's glass box is %2 on this system.")
                .arg(box.activeBackend === GlassBox.Native ? qsTr("native") : qsTr("Qt Quick"))
                .arg(box.nativeAvailable ? qsTr("available") : qsTr("not available"))
        }
    }

    // The form's place while the box is closed: nothing in it shows.
    Item {
        visible: false

        Page {
            id: form

            // the box is the surface
            background: null
            padding: 16
            header: Label {
                text: qsTr("Name the playlist")
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                topPadding: 20
                leftPadding: 16
                rightPadding: 16
            }
            footer: RowLayout {
                spacing: 0

                Button {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    flat: true
                    text: qsTr("Cancel")
                    onClicked: {
                        page.result = qsTr("cancelled");
                        box.close();
                    }
                }
                Button {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    flat: true
                    text: qsTr("Discard")
                    onClicked: {
                        discard.open();
                        if (page.closeUnderAlert)
                            closeLater.start();
                    }
                }
                Button {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    flat: true
                    text: qsTr("Save")
                    onClicked: page.save()
                }
            }

            // an alert over the box: it belongs to the form, which lies in the box
            Alert {
                id: discard

                title: qsTr("Discard the name?")
                onFinished: index => {
                    page.result = index === 1 ? qsTr("discarded")
                        : index === 0 ? qsTr("kept") : qsTr("the alert went without a button");
                    if (index === 1)
                        box.close();
                }

                AlertButton {
                    text: qsTr("Keep")
                    role: AlertButton.Cancel
                }
                AlertButton {
                    text: qsTr("Discard")
                    role: AlertButton.Destructive
                }
            }
            Timer {
                id: closeLater

                interval: 3000
                onTriggered: box.close()
            }

            // lower than it asks to be where the box has less room: then it scrolls
            Flickable {
                id: view

                implicitHeight: column.implicitHeight
                contentHeight: column.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ColumnLayout {
                    id: column

                    width: view.width
                    spacing: 8

                    TextField {
                        id: nameField

                        Layout.fillWidth: true
                        // the box gives the form the keyboard focus, and the form its field
                        focus: true
                        placeholderText: qsTr("Name")
                        onAccepted: page.save()
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: page.problem
                        wrapMode: Text.Wrap
                    }
                    Repeater {
                        model: page.longForm ? 40 : 0

                        delegate: Label {
                            required property int index

                            Layout.fillWidth: true
                            text: qsTr("Line %1 of a long form").arg(index + 1)
                        }
                    }
                }
            }
        }
    }

    GlassBox {
        id: box

        backend: page.backend
        contentItem: form
        dismissOnOutsidePress: outsideSwitch.checked
        onOutsidePressed: {
            if (!box.dismissOnOutsidePress)
                page.result = qsTr("a press beside the box, which stays");
        }
        onDismissed: reason => {
            if (reason === GlassBox.OutsidePress)
                page.result = qsTr("closed by a press beside the box");
            else if (reason === GlassBox.Withdrawn)
                page.result = qsTr("withdrawn");
        }
    }
}
