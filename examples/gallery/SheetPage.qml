// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Dialogs
import NativeExtras.Shell

// NativeExtras.Dialogs: Sheet shows an item of this page in a sheet from the lower edge: the
// system's where the system has it, or a pane of Qt Quick Controls. A list of rows in a Page
// of Qt Quick Controls (short: the sheet floats; long: it is full and the rows scroll), a
// form with a field, and controls that are dragged sideways (a slider, a row of tiles). The
// items keep 24 free at the top for the system's grabber and the lower safe area at the
// bottom.
// "Save" holds the form's sheet for 2 s, as a form does while its call runs. "Rename" opens
// a GlassBox over the sheet and "Discard" an Alert; the switch closes the sheet under that
// alert. The page's own field shows that the keyboard's inset stays the page's.
Item {
    id: page

    property int backend: Sheet.Automatic
    property string result: qsTr("none yet")
    property int rows: 4
    property bool saving: false
    property bool closeUnderAlert: false
    // the room of the home indicator, which a sheet's content keeps free
    readonly property real below: page.SafeArea.margins.bottom

    function show(sheet: Sheet) {
        sheet.open();
        if (!sheet.opened)
            page.result = qsTr("no sheet on this system with this backend");
    }

    function went(reason: int) {
        if (reason === Sheet.Swipe)
            page.result = qsTr("swiped away");
        else if (reason === Sheet.OutsidePress)
            page.result = qsTr("closed by a press beside the sheet");
        else if (reason === Sheet.Withdrawn)
            page.result = qsTr("withdrawn");
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "sheetPage"
    NavigationBar.title: qsTr("Sheet")

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: page.AppShell.topInset + 16
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        RowLayout {
            spacing: 8

            Button {
                text: qsTr("A short list")
                onClicked: {
                    page.rows = 4;
                    page.show(listSheet);
                }
            }
            Button {
                text: qsTr("A long list")
                onClicked: {
                    page.rows = 40;
                    page.show(listSheet);
                }
            }
            Button {
                text: qsTr("A form")
                onClicked: {
                    nameField.text = "";
                    page.show(formSheet);
                }
            }
            Button {
                text: qsTr("Controls")
                onClicked: page.show(controlsSheet)
            }
        }
        Label {
            objectName: "sheetResult"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Last result: %1").arg(page.result)
        }
        Switch {
            id: dismissibleSwitch

            text: qsTr("A person may send it away")
            checked: true
        }
        Switch {
            text: qsTr("Close the sheet 3 s after \"Discard\" is asked")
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
            // in the order of Sheet.Backend
            model: [qsTr("Automatic"), qsTr("Native"), qsTr("Qt Quick")]
            currentIndex: page.backend
            onActivated: index => page.backend = index
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Next sheet: %1. The system's sheet is %2 on this system.")
                .arg(listSheet.activeBackend === Sheet.Native ? qsTr("native") : qsTr("Qt Quick"))
                .arg(listSheet.nativeAvailable ? qsTr("available") : qsTr("not available"))
        }
    }

    // The items' place while no sheet shows them: nothing in it shows.
    Item {
        visible: false

        // A Page of Qt Quick Controls with a ListView in it, as apps build a list with a
        // title: the title stays, the rows scroll where the sheet has less room than they ask
        Page {
            id: list

            implicitHeight: listTitle.implicitHeight + rowList.contentHeight + topPadding
                + bottomPadding
            background: null
            topPadding: 24
            bottomPadding: page.below
            header: null

            RowLayout {
                id: listTitle

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Choose a row")
                    font.bold: true
                }
                Button {
                    flat: true
                    text: qsTr("Add rows while open")
                    onClicked: page.rows += 4
                }
                Button {
                    flat: true
                    text: qsTr("Remove rows")
                    enabled: page.rows > 4
                    onClicked: page.rows = Math.max(4, page.rows - 4)
                }
            }
            ListView {
                id: rowList

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: listTitle.bottom
                anchors.bottom: parent.bottom
                clip: true
                model: page.rows

                delegate: ItemDelegate {
                    required property int index

                    width: rowList.width
                    text: qsTr("Row %1").arg(index + 1)
                    onClicked: {
                        page.result = qsTr("chose row %1").arg(index + 1);
                        listSheet.close();
                    }
                }
            }
        }
        // nothing here scrolls up or down: a drag down moves the sheet, a drag sideways is
        // the slider's or the tiles'
        Item {
            id: controls

            implicitHeight: controlsColumn.implicitHeight + 24 + page.below

            ColumnLayout {
                id: controlsColumn

                x: 16
                y: 24
                width: controls.width - 32
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Volume: %1").arg(Math.round(volume.value * 100))
                    font.bold: true
                }
                Slider {
                    id: volume

                    Layout.fillWidth: true
                    value: 0.5
                }
                ListView {
                    id: tiles

                    Layout.fillWidth: true
                    Layout.preferredHeight: 72
                    orientation: ListView.Horizontal
                    spacing: 8
                    clip: true
                    model: 20

                    delegate: Rectangle {
                        required property int index

                        width: 96
                        height: 72
                        radius: 8
                        color: Qt.hsla(index / 20, 0.5, 0.6, 1)

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("Tile %1").arg(parent.index + 1)
                        }
                    }
                }
                Button {
                    flat: true
                    text: qsTr("Close")
                    onClicked: controlsSheet.close()
                }
            }
        }
        FocusScope {
            id: form

            implicitHeight: formColumn.implicitHeight + 24 + page.below

            ColumnLayout {
                id: formColumn

                x: 16
                y: 24
                width: form.width - 32
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Name the playlist")
                    font.bold: true
                }
                TextField {
                    id: nameField

                    Layout.fillWidth: true
                    enabled: !page.saving
                    placeholderText: qsTr("Name")
                }
                RowLayout {
                    spacing: 8

                    Button {
                        flat: true
                        enabled: !page.saving
                        text: qsTr("Cancel")
                        onClicked: {
                            page.result = qsTr("cancelled");
                            formSheet.close();
                        }
                    }
                    Button {
                        flat: true
                        enabled: !page.saving
                        text: qsTr("Rename")
                        onClicked: renameBox.open()
                    }
                    Button {
                        flat: true
                        enabled: !page.saving
                        text: qsTr("Discard")
                        onClicked: {
                            discard.open();
                            if (page.closeUnderAlert)
                                closeLater.start();
                        }
                    }
                    Button {
                        flat: true
                        enabled: !page.saving
                        text: qsTr("Save")
                        onClicked: {
                            page.saving = true;
                            saved.start();
                        }
                    }
                }
            }

            // an alert over the sheet: it belongs to the form, which lies in the sheet
            Alert {
                id: discard

                title: qsTr("Discard the name?")
                onFinished: index => {
                    page.result = index === 1 ? qsTr("discarded")
                        : index === 0 ? qsTr("kept") : qsTr("the alert went without a button");
                    if (index === 1)
                        formSheet.close();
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
                onTriggered: formSheet.close()
            }
            // what a call of an app takes
            Timer {
                id: saved

                interval: 2000
                onTriggered: {
                    page.saving = false;
                    page.result = qsTr("saved as \"%1\"").arg(nameField.text.trim());
                    formSheet.close();
                }
            }
        }
        // a box over the sheet
        Pane {
            id: rename

            background: null
            padding: 16

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 8

                TextField {
                    Layout.fillWidth: true
                    focus: true
                    placeholderText: qsTr("Another name")
                }
                Button {
                    Layout.alignment: Qt.AlignRight
                    flat: true
                    text: qsTr("Cancel")
                    onClicked: renameBox.close()
                }
            }
        }
    }

    Sheet {
        id: listSheet

        backend: page.backend
        contentItem: list
        dismissible: dismissibleSwitch.checked
        onDismissed: reason => page.went(reason)
    }
    Sheet {
        id: formSheet

        backend: page.backend
        contentItem: form
        dismissible: dismissibleSwitch.checked && !page.saving
        onDismissed: reason => page.went(reason)
    }
    Sheet {
        id: controlsSheet

        backend: page.backend
        contentItem: controls
        dismissible: dismissibleSwitch.checked
        onDismissed: reason => page.went(reason)
    }
    GlassBox {
        id: renameBox

        backend: page.backend
        contentItem: rename
    }
}
