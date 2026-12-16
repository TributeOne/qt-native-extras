// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// An Alert of the Qt Quick backend (quickalertbackend.cpp creates one in the window's overlay):
// a modal Dialog of Qt Quick Controls in the application's style. A dialog's buttons sit in a
// DialogButtonBox, which orders them as the style does; an action sheet's stand one under the
// other with Cancel at the bottom, as on iOS. Escape, and a press beside an action sheet,
// choose the Cancel button.
Dialog {
    id: dialog

    required property string message
    required property list<string> texts
    // AlertButton.Role of each button: Default 0, Cancel 1, Destructive 2
    required property list<int> roles
    required property bool sheet
    // the index of the Cancel button, -1: none
    required property int cancelIndex
    property int choice: -1
    property bool chosen: false

    signal finished(index: int)

    function choose(index: int) {
        if (chosen)
            return;
        choice = index;
        chosen = true;
        close();
    }

    modal: true
    x: Math.round((parent.width - width) / 2)
    y: sheet ? parent.height - height : Math.round((parent.height - height) / 2)
    width: sheet ? parent.width : Math.min(implicitWidth, parent.width - 48)
    closePolicy: sheet ? Popup.CloseOnEscape | Popup.CloseOnPressOutside : Popup.CloseOnEscape
    onClosed: finished(chosen ? choice : cancelIndex)

    // the dialog's buttons, made for the box once their list is known
    component AlertBoxButton: Button {
        required property int index
        required property int role
    }

    Component {
        id: boxButton

        AlertBoxButton {
            flat: true
            DialogButtonBox.buttonRole: role === 1 ? DialogButtonBox.RejectRole
                                                   : role === 2 ? DialogButtonBox.DestructiveRole
                                                                : DialogButtonBox.AcceptRole
        }
    }

    ColumnLayout {
        objectName: "alertContent" // for tests
        anchors.fill: parent
        spacing: 8

        Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: dialog.message
            wrapMode: Text.Wrap
        }

        Repeater {
            // the action sheet's buttons, Cancel last
            model: dialog.sheet ? dialog.texts.length : 0

            delegate: Button {
                required property int index
                readonly property int button: dialog.cancelIndex < 0 ? index
                    : index === dialog.texts.length - 1 ? dialog.cancelIndex
                    : index < dialog.cancelIndex ? index : index + 1

                Layout.fillWidth: true
                flat: true
                text: dialog.texts[button]
                onClicked: dialog.choose(button)
            }
        }
    }

    footer: DialogButtonBox {
        id: box

        visible: !dialog.sheet
        // before the box's accepted or rejected, which close the dialog (Qt 6.11.3,
        // QQuickDialogButtonBoxPrivate::handleClick)
        onClicked: button => dialog.choose((button as AlertBoxButton).index)
        Component.onCompleted: {
            if (dialog.sheet)
                return;
            for (let i = 0; i < dialog.texts.length; ++i) {
                box.addItem(boxButton.createObject(box, {
                    index: i,
                    role: dialog.roles[i],
                    text: dialog.texts[i]
                }));
            }
        }
    }
}
