// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Navigation
import NativeExtras.Physics
import NativeExtras.Shell

// NativeExtras.Navigation: every row pushes another page like this one. Back: the bar's
// back button, the system's back, or (with the slide transition) a swipe from the left
// edge, which follows the finger. Every page of a PageNavigator can be swiped back,
// whatever it contains; this one is a list, so the swipe competes with scrolling in its
// PlatformScroller. The button in the bar switches the navigator's page transition, for
// all pages of the gallery, so both can be tried on one device.
ListView {
    id: list

    required property PageNavigator navigator
    property int level: 1
    // in the order of PageNavigator.PageTransition
    readonly property list<string> transitionNames: [qsTr("Platform"), qsTr("Slide"), qsTr("Fade")]
    readonly property PlatformScroller scroller: PlatformScroller {
        target: list
        tapEnabled: true
        onTapped: (x, y) => {
            if (list.itemAt(x, y))
                list.pushNext();
        }
    }

    function pushNext() {
        const page = Qt.createComponent("NativeExtrasGallery", "NavigationPage");
        navigator.push(page, { navigator: navigator, level: level + 1 });
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "navigationPage"
    interactive: false
    currentIndex: -1
    topMargin: AppShell.topInset
    bottomMargin: AppShell.bottomInset
    model: 40
    header: Label {
        width: list.width
        padding: 16
        wrapMode: Text.Wrap
        text: qsTr("Page %1 of the stack. Tap a row to push the next page. Go back with "
                   + "the back button, the system's back or, with the slide transition, by "
                   + "swiping from the left edge. Page transition: %2. The button in the bar "
                   + "changes it.")
            .arg(list.level).arg(list.transitionNames[list.navigator.pageTransition])
    }
    delegate: ItemDelegate {
        required property int index

        objectName: "navigationRow"
        width: ListView.view ? ListView.view.width : 0
        text: qsTr("Item %1").arg(index + 1)
        Accessible.onPressAction: list.pushNext()
    }

    NavigationBar.title: qsTr("Page %1").arg(level)
    NavigationBar.trailingActions: [transitionAction]

    ShellAction {
        id: transitionAction

        text: list.transitionNames[list.navigator.pageTransition]
        onTriggered: list.navigator.pageTransition = (list.navigator.pageTransition + 1) % 3
    }
}
