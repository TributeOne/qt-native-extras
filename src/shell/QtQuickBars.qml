// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The bars of the shell's Qt Quick backend (quickshellbackend.cpp creates one over the
// tabs of an AppShell): a ToolBar with back button, title and the page's actions at the
// top (with a search field while the search tab shows its first page), the accessory row
// and a TabBar at the bottom. Plain Qt Quick Controls in the application's style.
Item {
    id: bars

    required property AppShell shell
    // the current tab's top page, set by the backend
    property string title
    property bool backVisible: false
    property var trailingActions: []
    // the window's safe area inside the shell, set by the backend
    property real safeTop: 0
    property real safeBottom: 0

    readonly property ShellTab currentTab: shell.tabs[shell.currentIndex] ?? null
    readonly property bool searching: currentTab !== null && currentTab.role === ShellTab.Search
                                      && !backVisible
    readonly property ShellAccessory accessory: shell.accessory
    // The top bar is dark, judged by its text, which every style keeps readable on it. The
    // backend asks for status bar icons that are readable on the bar too.
    readonly property bool topBarDark: titleLabel.color.hslLightness > 0.5
    // what the bars cover of the shell
    readonly property real topInset: topBar.height
    readonly property real bottomInset: bottomBars.height

    signal backClicked
    signal searchEdited(text: string)
    signal insetsChanged

    anchors.fill: parent
    onTopInsetChanged: insetsChanged()
    onBottomInsetChanged: insetsChanged()
    Component.onCompleted: insetsChanged()

    ToolBar {
        id: topBar

        width: parent.width
        topPadding: bars.safeTop

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            RowLayout {
                Layout.fillWidth: true

                ToolButton {
                    visible: bars.backVisible
                    text: qsTr("Back")
                    onClicked: bars.backClicked()
                }
                Label {
                    id: titleLabel

                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.minimumHeight: 40
                    text: bars.title
                    elide: Text.ElideRight
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Repeater {
                    // UIKit puts the first one outermost; so does this row
                    model: [...bars.trailingActions].reverse()

                    ToolButton {
                        // null for a moment when the page that owns the action goes away:
                        // the action is deleted with its page, before the model above
                        // has the next page's actions
                        required property ShellAction modelData

                        text: modelData?.text ?? ""
                        icon.name: modelData?.icon.name ?? ""
                        icon.source: modelData?.icon.source ?? ""
                        display: icon.name !== "" || icon.source.toString() !== ""
                                 ? AbstractButton.IconOnly : AbstractButton.TextOnly
                        enabled: modelData?.enabled ?? false
                        Accessible.name: text
                        onClicked: modelData?.trigger()
                    }
                }
            }
            TextField {
                id: searchField

                Layout.fillWidth: true
                Layout.margins: 8
                visible: bars.searching
                placeholderText: bars.currentTab !== null ? bars.currentTab.title : ""
                Accessible.name: placeholderText
                onTextEdited: bars.searchEdited(text)
                // the tab's text is the truth: another search tab, or the search ended
                onVisibleChanged: text = bars.currentTab !== null ? bars.currentTab.searchText : ""
            }
        }
    }

    Column {
        id: bottomBars

        anchors.bottom: parent.bottom
        width: parent.width

        ToolBar {
            width: parent.width
            position: ToolBar.Footer
            visible: bars.accessory !== null && bars.accessory.visible

            TapHandler {
                // not for a tap on one of the buttons: they take the grab first
                gesturePolicy: TapHandler.ReleaseWithinBounds
                onTapped: bars.accessory.tapped()
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 4
                spacing: 12

                Image {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    visible: source.toString() !== ""
                    source: bars.accessory !== null ? bars.accessory.image : ""
                    sourceSize: Qt.size(64, 64)
                    fillMode: Image.PreserveAspectCrop
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                    spacing: 0

                    Label {
                        Layout.fillWidth: true
                        text: bars.accessory !== null ? bars.accessory.title : ""
                        elide: Text.ElideRight
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: bars.accessory !== null ? bars.accessory.subtitle : ""
                        elide: Text.ElideRight
                    }
                }
                Repeater {
                    model: bars.accessory !== null ? bars.accessory.actions : []

                    ToolButton {
                        // null for a moment when the page that owns the action goes away:
                        // the action is deleted with its page, before the model above
                        // has the next page's actions
                        required property ShellAction modelData

                        text: modelData?.text ?? ""
                        icon.name: modelData?.icon.name ?? ""
                        icon.source: modelData?.icon.source ?? ""
                        display: icon.name !== "" || icon.source.toString() !== ""
                                 ? AbstractButton.IconOnly : AbstractButton.TextOnly
                        enabled: modelData?.enabled ?? false
                        Accessible.name: text
                        onClicked: modelData?.trigger()
                    }
                }
            }
        }
        TabBar {
            id: tabBar

            width: parent.width
            position: TabBar.Footer
            bottomPadding: bars.safeBottom
            onCurrentIndexChanged: {
                if (currentIndex >= 0 && currentIndex !== bars.shell.currentIndex)
                    bars.shell.currentIndex = currentIndex;
            }

            Repeater {
                id: tabButtons

                model: bars.shell.tabs
                onCountChanged: tabBar.currentIndex = bars.shell.currentIndex

                TabButton {
                    required property ShellTab modelData

                    text: modelData.title
                    icon.name: modelData.icon.name
                    icon.source: modelData.icon.source
                    Accessible.name: modelData.title
                }
            }
        }
    }

    Connections {
        target: bars.shell

        function onCurrentIndexChanged() {
            tabBar.currentIndex = bars.shell.currentIndex;
        }
    }
}
