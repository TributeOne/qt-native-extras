// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Dialogs
import NativeExtras.Shell

// NativeExtras.Dialogs: an Alert as a question with a destructive answer, as a notice, and as
// an action sheet, shown by the system or by Qt Quick Controls. The backend can be switched
// while the app runs; it counts from the next opening.
Item {
    id: page

    property int backend: Alert.Automatic
    property string answer: qsTr("none yet")

    function report(alert: Alert, index: int) {
        page.answer = index < 0 ? qsTr("closed without a button")
                                : alert.buttons[index].text;
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "alertPage"
    NavigationBar.title: qsTr("Alerts")

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: page.AppShell.topInset + 16
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        Button {
            id: questionButton

            text: qsTr("Ask before deleting")
            onClicked: question.open()

            Alert {
                id: question

                backend: page.backend
                title: qsTr("Delete the track?")
                message: qsTr("It is removed from this device.")
                onFinished: index => page.report(question, index)

                AlertButton {
                    text: qsTr("Cancel")
                    role: AlertButton.Cancel
                }
                AlertButton {
                    text: qsTr("Delete")
                    role: AlertButton.Destructive
                }
            }
        }
        Button {
            text: qsTr("Tell something")
            onClicked: notice.open()

            Alert {
                id: notice

                backend: page.backend
                title: qsTr("Saved")
                onFinished: index => page.report(notice, index)

                AlertButton {
                    text: qsTr("OK")
                }
            }
        }
        Button {
            text: qsTr("Offer ways (action sheet)")
            onClicked: sheet.open()

            Alert {
                id: sheet

                backend: page.backend
                style: Alert.ActionSheet
                title: qsTr("Import the lyrics")
                onFinished: index => page.report(sheet, index)

                AlertButton {
                    text: qsTr("Paste from the clipboard")
                }
                AlertButton {
                    text: qsTr("Choose a file")
                }
                AlertButton {
                    text: qsTr("Cancel")
                    role: AlertButton.Cancel
                }
            }
        }
        Label {
            objectName: "alertAnswer"
            text: qsTr("Last answer: %1").arg(page.answer)
        }
        Label {
            Layout.topMargin: 8
            text: qsTr("Backend")
        }
        ComboBox {
            Layout.fillWidth: true
            // in the order of Alert.Backend
            model: [qsTr("Automatic"), qsTr("Native"), qsTr("Qt Quick")]
            currentIndex: page.backend
            onActivated: index => page.backend = index
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Next alert: %1. The system's alerts are %2 on this system.")
                .arg(question.activeBackend === Alert.Native ? qsTr("native") : qsTr("Qt Quick"))
                .arg(question.nativeAvailable ? qsTr("available") : qsTr("not available"))
        }
    }
}
