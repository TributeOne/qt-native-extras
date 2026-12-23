// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// A GlassBox of the Qt Quick backend (quickglassboxbackend.cpp creates one in the overlay of
// the window the box belongs to): a dim over the window and, in its middle, a Pane of Qt
// Quick Controls in the application's style, as wide as the native box. No glass: the pane
// has the style's surface. The backend puts the app's item into `holder` and says how high
// it asks to be. Nothing comes or goes with an animation.
//
// Not a Popup, which would bring the dim and the focus handling: a Popup has no signal for a
// press beside it and closes by that press or not at all, while a GlassBox tells the press
// and leaves the closing to the app (dismissOnOutsidePress: false). So the dim, the press
// and keeping the focus in the box are done here.
Item {
    id: box

    // an item of the window to show the box over
    required property Item anchorItem
    required property real boxWidth
    // what the pane keeps free of the window's sides
    required property real margin
    // what the content asks to be high
    property real contentHeight: 0
    readonly property Item holder: holderItem
    // the backend gives the focus back to the window: it may leave the box
    property bool releasing: false
    property Item lastInside: null

    signal outsidePressed

    function under(item: Item, ancestor: Item): bool {
        for (let i = item; i; i = i.parent) {
            if (i === ancestor)
                return true;
        }
        return false;
    }

    // The focus stays in the box: when Tab (or the app) takes it to an item behind the dim,
    // it comes back, to the box's first item, or to its last when it left from the first. A
    // popup over the box, a menu of one of its items say, may have it.
    function keepFocus() {
        const item = Window.activeFocusItem as Item;
        if (box.releasing || !item || item === Window.contentItem)
            return;
        if (box.under(item, pane)) {
            box.lastInside = item;
            return;
        }
        if (box.under(item, box.parent))
            return;
        const first = pane.nextItemInFocusChain(true);
        if (!box.under(first, pane))
            return;
        let next = first;
        if (box.lastInside === first) {
            for (let i = 0; i < 1000; ++i) {
                const after = next.nextItemInFocusChain(true);
                if (!box.under(after, pane) || after === first)
                    break;
                next = after;
            }
        }
        next.forceActiveFocus(Qt.TabFocusReason);
    }

    parent: anchorItem.Overlay.overlay
    anchors.fill: parent

    Connections {
        target: box.Window.window

        function onActiveFocusItemChanged() {
            box.keepFocus();
        }
    }
    Rectangle {
        objectName: "glassBoxDim" // for tests
        anchors.fill: parent
        color: "#33000000"
    }
    // nothing behind the box takes a press, a hover or a wheel while it is open
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onPressed: box.outsidePressed()
        onWheel: wheel => wheel.accepted = true
    }
    Pane {
        id: pane

        objectName: "glassBoxContainer" // for tests
        x: Math.round((box.width - width) / 2)
        y: Math.round((box.height - height) / 2)
        width: Math.max(1, Math.min(box.boxWidth, box.width - 2 * box.margin))
        height: Math.max(1, Math.min(Math.ceil(box.contentHeight), box.height - 2 * box.margin))
        padding: 0

        // a press on the pane is none beside the box
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }
        Item {
            id: holderItem

            anchors.fill: parent
        }
    }
}
