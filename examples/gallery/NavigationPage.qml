// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Navigation
import NativeExtras.Physics
import NativeExtras.Shell

// NativeExtras.Navigation: every row pushes another page like this one. Back: the bar's
// back button or a swipe from the left edge, which follows the finger. Every page of a
// PageNavigator can be swiped back, whatever it contains; this one is a list, so the swipe
// competes with scrolling in its BouncingScroller.
ListView {
    id: list

    required property PageNavigator navigator
    property int level: 1
    readonly property BouncingScroller scroller: BouncingScroller {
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

    interactive: false
    currentIndex: -1
    topMargin: AppShell.topInset
    bottomMargin: AppShell.bottomInset
    model: 40
    header: Label {
        width: list.width
        padding: 16
        wrapMode: Text.Wrap
        text: qsTr("Page %1 of the stack. Tap a row to push the next page. "
                   + "Go back with the back button or by swiping from the left edge.").arg(list.level)
    }
    delegate: ItemDelegate {
        required property int index

        width: ListView.view ? ListView.view.width : 0
        text: qsTr("Item %1").arg(index + 1)
        Accessible.onPressAction: list.pushNext()
    }

    NavigationBar.title: qsTr("Page %1").arg(level)
}
