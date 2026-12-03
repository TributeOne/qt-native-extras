// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Navigation
import NativeExtras.Shell

// NativeExtras.Shell: the tab bar and the navigation bar. The page describes its bar with
// the NavigationBar attached properties; the shell follows them, also when they change.
// The backend and the scroll edge effect can be switched while the app runs.
Item {
    id: page

    required property AppShell shell
    required property PageNavigator navigator
    property int level: 1
    property int triggered: 0

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "barsPage"
    NavigationBar.title: titleField.text
    NavigationBar.trailingActions: actionSwitch.checked ? [addAction, infoAction] : []

    ShellAction {
        id: addAction

        text: qsTr("Add")
        icon.name: "plus"
        onTriggered: page.triggered++
    }
    ShellAction {
        id: infoAction

        text: qsTr("Info")
        enabled: enabledSwitch.checked
        onTriggered: page.triggered++
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: page.AppShell.topInset + 8
        anchors.bottomMargin: page.AppShell.bottomInset + 8
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 8

        Label {
            text: qsTr("Title of this page")
        }
        TextField {
            id: titleField

            Layout.fillWidth: true
            text: qsTr("Bars %1").arg(page.level)
        }
        Switch {
            id: actionSwitch

            text: qsTr("Actions in the navigation bar")
            checked: true
        }
        Switch {
            id: enabledSwitch

            text: qsTr("Second action enabled")
            checked: true
        }
        Label {
            text: qsTr("Actions triggered: %1").arg(page.triggered)
        }
        Button {
            text: qsTr("Push another page")
            onClicked: {
                const next = Qt.createComponent("NativeExtrasGallery", "BarsPage");
                page.navigator.push(next, {
                    shell: page.shell,
                    navigator: page.navigator,
                    level: page.level + 1
                });
            }
        }
        Button {
            text: qsTr("Select the next tab")
            onClicked: page.shell.currentIndex = (page.shell.currentIndex + 1) % page.shell.tabs.length
        }
        Label {
            Layout.topMargin: 8
            text: qsTr("Backend")
        }
        ComboBox {
            Layout.fillWidth: true
            // in the order of AppShell.Backend
            model: [qsTr("Automatic"), qsTr("Native"), qsTr("Qt Quick")]
            currentIndex: page.shell.backend
            onActivated: index => page.shell.backend = index
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("In use: %1. Native bars are %2 on this system.")
                .arg(page.shell.activeBackend === AppShell.Native ? qsTr("native") : qsTr("Qt Quick"))
                .arg(page.shell.nativeAvailable ? qsTr("available") : qsTr("not available"))
        }
        Label {
            Layout.topMargin: 8
            text: qsTr("Scroll edge effect (native bars)")
        }
        ComboBox {
            Layout.fillWidth: true
            // in the order of AppShell.ScrollEdgeEffect
            model: [qsTr("Automatic"), qsTr("Soft"), qsTr("Hard"), qsTr("None")]
            currentIndex: page.shell.scrollEdgeEffect
            onActivated: index => page.shell.scrollEdgeEffect = index
        }
        Label {
            text: qsTr("Insets: top %1, bottom %2")
                .arg(Math.round(page.AppShell.topInset)).arg(Math.round(page.AppShell.bottomInset))
        }
        Item {
            Layout.fillHeight: true
        }
    }
}
