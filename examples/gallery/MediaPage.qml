// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import NativeExtras.Media
import NativeExtras.Shell
import NativeExtrasGallery

// NativeExtras.Media: a MediaSession shows what the page's player plays in the system's
// media controls (lock screen, Control Center, notification, headphone buttons) and brings the system's
// commands and events back. The player (TonePlayer) belongs to the gallery: the module
// never plays audio. The page plays, the session mirrors.
Item {
    id: page

    readonly property int trackCount: 3
    property int track: 0
    // whether to continue after an interruption that ends with "should resume"
    property bool resumeAfterInterruption: false

    function goTo(index: int) {
        const wasPlaying = player.playing;
        track = Math.max(0, Math.min(trackCount - 1, index));
        if (wasPlaying)
            player.play();
    }

    function formatTime(ms: real): string {
        const seconds = Math.floor(ms / 1000);
        return Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0");
    }

    // what came from the system, newest first
    function log(text: string) {
        systemLog.insert(0, { line: Qt.formatTime(new Date(), "hh:mm:ss") + "  " + text });
        if (systemLog.count > 50)
            systemLog.remove(50, systemLog.count - 50);
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "mediaPage"
    NavigationBar.title: qsTr("Media")

    TonePlayer {
        id: player

        tone: page.track
        onEnded: {
            if (page.track < page.trackCount - 1) {
                page.track++;
                player.play();
            }
        }
    }

    MediaSession {
        id: session

        active: true

        metadata.title: qsTr("Tone %1").arg(page.track + 1)
        metadata.artist: qsTr("NativeExtras Gallery")
        metadata.album: qsTr("Test tones")
        metadata.artwork: "qrc:/artwork/artwork" + page.track + ".png"
        metadata.duration: player.duration

        playbackState: player.playing ? MediaSession.Playing : MediaSession.Paused
        position: player.position

        canGoNext: page.track < page.trackCount - 1
        canGoPrevious: page.track > 0
        canSeek: seekSwitch.checked

        onPlayRequested: {
            page.log(qsTr("Play requested"));
            player.play();
        }
        onPauseRequested: {
            page.log(qsTr("Pause requested"));
            player.pause();
        }
        onNextRequested: {
            page.log(qsTr("Next requested"));
            page.goTo(page.track + 1);
        }
        onPreviousRequested: {
            page.log(qsTr("Previous requested"));
            page.goTo(page.track - 1);
        }
        onSeekRequested: position => {
            page.log(qsTr("Seek requested: %1").arg(page.formatTime(position)));
            player.seek(position);
        }
        onInterrupted: {
            page.log(qsTr("Interrupted"));
            page.resumeAfterInterruption = player.playing;
            player.pause();
        }
        onInterruptionEnded: shouldResume => {
            page.log(shouldResume ? qsTr("Interruption ended, should resume")
                                  : qsTr("Interruption ended"));
            if (shouldResume && page.resumeAfterInterruption)
                player.play();
            page.resumeAfterInterruption = false;
        }
        onOutputDisconnected: {
            page.log(qsTr("Output disconnected"));
            player.pause();
        }
    }

    ListModel {
        id: systemLog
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
            text: (session.available
                   ? qsTr("While a tone plays, the system's media controls show it; their buttons and a headset's buttons arrive below.")
                   : qsTr("This system has no media controls yet: the session does nothing and nothing arrives below."))
                  + (player.audible ? "" : " " + qsTr("The player is a silent stand-in here."))
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Image {
                Layout.preferredWidth: 64
                Layout.preferredHeight: 64
                source: session.metadata.artwork
                sourceSize: Qt.size(128, 128)
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: session.metadata.title + "\n" + session.metadata.artist + " – "
                      + session.metadata.album
            }
        }
        Slider {
            id: positionSlider

            Layout.fillWidth: true
            from: 0
            to: Math.max(1, player.duration)
            onMoved: player.seek(value)

            // a drag sets the value, which would end a plain binding
            Binding on value {
                when: !positionSlider.pressed
                value: player.position
            }
        }
        Label {
            Layout.fillWidth: true
            text: page.formatTime(player.position) + " / " + page.formatTime(player.duration)
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Button {
                text: qsTr("Previous")
                enabled: session.canGoPrevious
                onClicked: page.goTo(page.track - 1)
            }
            Button {
                text: player.playing ? qsTr("Pause") : qsTr("Play")
                onClicked: player.playing ? player.pause() : player.play()
            }
            Button {
                text: qsTr("Next")
                enabled: session.canGoNext
                onClicked: page.goTo(page.track + 1)
            }
        }
        Switch {
            id: seekSwitch

            text: qsTr("The system may seek")
            checked: true
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("From the system:")
        }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: systemLog
            delegate: Label {
                required property string line

                width: ListView.view ? ListView.view.width : 0
                text: line
                elide: Text.ElideRight
            }
        }
    }
}
