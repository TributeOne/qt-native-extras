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
// Below it, the loupe over Qt's text: a drag in the box moves the system's loupe and a caret
// drawn by Qt. The clock and the bar change every frame, so the loupe shows whether it
// magnifies Qt's frames as they come. The sweep button moves the loupe without a finger: the
// system shows it only while a touch drives it, so the sweep shows whether that still holds.
// At the top, the system's text size as TextScale reads it, and a text sized by its factor.
Item {
    id: page

    property string chosen: qsTr("nothing yet")
    property int menuShows: 0
    property int menuCloses: 0
    property int loupeMoves: 0

    // the caret's rectangle in the probe's text at a point there, 2 wide: snapped to Qt's
    // layout, so its line is the line of the text under the finger
    function caretAt(x: real, y: real): rect {
        const r = probeText.positionToRectangle(probeText.positionAt(x, y));
        return Qt.rect(r.x, r.y, 2, r.height);
    }

    function moveLoupe(x: real, y: real) {
        const caret = page.caretAt(x, y);
        probeCaret.x = caret.x;
        probeCaret.y = caret.y;
        probeCaret.height = caret.height;
        if (loupe.active) {
            loupe.move(Qt.point(x, y), caret, true);
            page.loupeMoves++;
        }
    }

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
        if (editMenu.show(field, page.selectionRect(), actions, field.selectedText))
            page.menuShows++;
        else
            page.chosen = qsTr("not shown");
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "textPage"
    NavigationBar.title: qsTr("Text")

    TextLoupe {
        id: loupe
    }

    TextEditMenu {
        id: editMenu

        onClosed: page.menuCloses++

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

        // The system's text size: on iOS it changes with Settings > Display & Brightness >
        // Text Size (or the accessibility sizes) while the app runs. At the top, so that it stays
        // on the screen at the largest sizes, where the page grows beyond it (it does not scroll:
        // the loupe box below takes its drags as they come).
        Label {
            objectName: "textScaleState"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Text size: %1, factor %2")
                  .arg(TextScale.category.length > 0 ? TextScale.category : qsTr("unknown"))
                  .arg(TextScale.factor.toFixed(3))
        }
        Text {
            objectName: "textScaleSample"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: palette.text
            // the body size of the default step, 17, times the factor
            font.pixelSize: 17 * TextScale.factor
            text: qsTr("Sample at %1 px").arg((17 * TextScale.factor).toFixed(1))
        }

        Rectangle {
            Layout.topMargin: 4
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
            objectName: "menuState"
            text: qsTr("Menu: %1, %2 shown, %3 closed")
                  .arg(editMenu.opened ? qsTr("open") : qsTr("closed"))
                  .arg(page.menuShows).arg(page.menuCloses)
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: editMenu.supported
                  ? qsTr("The system's edit menu is available on this system.")
                  : qsTr("The system has no edit menu for this text here; a style shows its own.")
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: 16
            Layout.preferredHeight: 140
            color: "transparent"
            border.color: palette.mid
            radius: 8

            TextEdit {
                id: probeText

                objectName: "loupeProbeText"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 8
                readOnly: true
                // the drag below moves the loupe; the text takes no touch and no selection
                selectByMouse: false
                activeFocusOnPress: false
                wrapMode: TextEdit.Wrap
                color: palette.text
                font.pixelSize: 17
                text: qsTr("Drag in this box: the loupe magnifies the text under the finger "
                           + "and follows it, as over a text field of the system.")
            }
            Rectangle {
                id: probeCaret

                width: 2
                height: 20
                color: palette.highlight
                visible: loupe.active
                x: probeText.x
                y: probeText.y
            }
            Row {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: 8
                spacing: 12

                // changes every frame: in the loupe it shows whether Qt's frames come through
                Text {
                    id: clock

                    property real ms: 0

                    color: palette.text
                    font.pixelSize: 15
                    font.family: "Menlo"
                    text: clock.ms.toFixed(0) + " ms"
                }
                Rectangle {
                    width: 120
                    height: 18
                    color: "transparent"
                    border.color: palette.mid

                    Rectangle {
                        width: 12
                        height: parent.height
                        color: palette.highlight
                        x: (clock.ms / 4) % (parent.width - width)
                    }
                }
            }
            FrameAnimation {
                running: true
                onTriggered: clock.ms += frameTime * 1000
            }
            DragHandler {
                target: null
                dragThreshold: 0
                onActiveChanged: {
                    const p = centroid.position;
                    if (active) {
                        page.loupeMoves = 0;
                        loupe.begin(probeText, p, page.caretAt(p.x, p.y), true);
                    } else {
                        loupe.end();
                    }
                }
                onCentroidChanged: {
                    if (active)
                        page.moveLoupe(centroid.position.x, centroid.position.y);
                }
            }
        }
        Button {
            text: qsTr("Sweep the loupe")
            focusPolicy: Qt.NoFocus
            enabled: loupe.supported && !sweep.running
            onClicked: {
                page.loupeMoves = 0;
                sweep.t = 0;
                const start = Qt.point(4, 10);
                loupe.begin(probeText, start, page.caretAt(start.x, start.y), true);
                sweep.start();
            }

            // across the first line and back in 3 s, then the loupe goes
            FrameAnimation {
                id: sweep

                property real t: 0

                running: false
                onTriggered: {
                    sweep.t += frameTime;
                    if (sweep.t >= 3) {
                        sweep.stop();
                        loupe.end();
                        return;
                    }
                    const phase = sweep.t < 1.5 ? sweep.t / 1.5 : (3 - sweep.t) / 1.5;
                    page.moveLoupe(4 + phase * (probeText.width - 8), 10);
                }
            }
        }
        Label {
            objectName: "loupeStatus"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: loupe.supported
                  ? qsTr("Loupe: %1, %2 moves").arg(loupe.active ? qsTr("shown") : qsTr("hidden"))
                                               .arg(page.loupeMoves)
                  : qsTr("The system has no loupe for this text here.")
        }
    }
}
