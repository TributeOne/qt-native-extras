// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Media
import NativeExtras.Shell

// NativeExtras.Media: SystemMedia as it is today. It plays a bundled test tone and shows
// it on the lock screen and in Control Center (iOS). The module's API is provisional: it
// still has the shape of the demo it came from and will change.
Item {
    id: page

    property bool playing: false

    NavigationBar.title: qsTr("Media")

    Component.onCompleted: SystemMedia.setTrack(qsTr("Test tone"), qsTr("NativeExtras Gallery"), "", 0)
    Component.onDestruction: SystemMedia.pause()
    onPlayingChanged: {
        if (playing)
            SystemMedia.play();
        else
            SystemMedia.pause();
    }

    Connections {
        target: SystemMedia

        function onPlayRequested() {
            page.playing = true;
        }

        function onPauseRequested() {
            page.playing = false;
        }

        function onEnded() {
            page.playing = false;
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: page.AppShell.topInset + 8
        anchors.bottomMargin: page.AppShell.bottomInset + 8
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 8

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: SystemMedia.available
                  ? qsTr("Plays a test tone. While it plays, the lock screen and Control Center show it and their buttons work.")
                  : qsTr("System media controls are not available on this system; the button does nothing here.")
        }
        Button {
            text: page.playing ? qsTr("Pause") : qsTr("Play")
            onClicked: page.playing = !page.playing
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("The API of NativeExtras.Media is provisional and will change.")
        }
        Item {
            Layout.fillHeight: true
        }
    }
}
