// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Shell
import NativeExtras.Text

// NativeExtras.Text: the system's edit menu over a text selection that Qt draws. The field
// turns Qt's own edit menu and handles off, as a style that draws its own does. A long press
// selects a word and shows the menu; so does the button, for what is selected.
Item {
    id: page

    property string chosen: qsTr("nothing yet")

    // the selection's rectangle in the field, from its first to its last character
    function selectionRect(): rect {
        const first = field.positionToRectangle(field.selectionStart);
        const last = field.positionToRectangle(field.selectionEnd);
        if (first.y === last.y)
            return Qt.rect(first.x, first.y, last.x - first.x, first.height);
        return Qt.rect(0, first.y, field.width, last.y + last.height - first.y);
    }

    function showMenu() {
        const actions = ["cut", "copy", "paste", "selectAll", "lookUp", "share",
                         { id: "uppercase", title: qsTr("Uppercase") }];
        if (!editMenu.show(field, page.selectionRect(), actions, field.selectedText))
            page.chosen = qsTr("not shown");
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "textPage"
    NavigationBar.title: qsTr("Text")

    TextEditMenu {
        id: editMenu

        onTriggered: (action, text) => {
            page.chosen = action;
            switch (action) {
            case "cut":
                field.cut();
                break;
            case "copy":
                field.copy();
                break;
            case "paste":
                field.remove(field.selectionStart, field.selectionEnd);
                field.insert(field.cursorPosition, text);
                break;
            case "selectAll":
                field.selectAll();
                Qt.callLater(page.showMenu); // as iOS: the menu again for all of it
                break;
            case "uppercase": {
                const start = field.selectionStart;
                const upper = field.selectedText.toUpperCase();
                field.remove(start, field.selectionEnd);
                field.insert(start, upper);
                field.select(start, start + upper.length);
                break;
            }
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

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 120
            color: "transparent"
            border.color: palette.mid
            radius: 8

            TextEdit {
                id: field

                objectName: "textField"
                anchors.fill: parent
                anchors.margins: 8
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                color: palette.text
                selectionColor: palette.highlight
                font.pixelSize: 17
                // Qt's own menu and handles off: the menu here is TextEditMenu
                inputMethodHints: Qt.ImhNoEditMenu | Qt.ImhNoTextHandles
                text: qsTr("Select a word with a long press. The menu offers Cut, Copy, Paste, "
                           + "Select All, Look Up, Share and Uppercase.")

                TapHandler {
                    onLongPressed: {
                        field.forceActiveFocus();
                        field.cursorPosition = field.positionAt(point.position.x,
                                                                point.position.y);
                        field.selectWord();
                        page.showMenu();
                    }
                }
            }
        }
        Button {
            text: qsTr("Show the menu for the selection")
            focusPolicy: Qt.NoFocus // the field keeps its selection
            enabled: editMenu.supported
            onClicked: page.showMenu()
        }
        Label {
            objectName: "textChosen"
            text: qsTr("Chosen: %1").arg(page.chosen)
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: editMenu.supported
                  ? qsTr("The system's edit menu is available on this system.")
                  : qsTr("The system has no edit menu for this text here; a style shows its own.")
        }
    }
}
