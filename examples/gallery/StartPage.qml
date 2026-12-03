// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Physics
import NativeExtras.Shell

// The start page: one row per entry of the table of pages (Main.qml). The list scrolls
// with PlatformScroller, which takes every touch, so a row tap comes from the scroller.
ListView {
    id: list

    required property list<PageEntry> pages
    // PageNavigator looks for a property with this name: the scroller takes every touch
    // over the page, so the back swipe and the route's touch rules go through it
    readonly property PlatformScroller scroller: PlatformScroller {
        target: list
        tapEnabled: true
        onTapped: (x, y) => {
            const row = list.itemAt(x, y) as PageRow;
            if (row)
                list.pageRequested(row.modelData.page);
        }
    }

    signal pageRequested(page: Component)

    component PageRow: ItemDelegate {
        required property PageEntry modelData

        objectName: "pageRow"
        width: ListView.view ? ListView.view.width : 0
        text: modelData.title + "\n" + modelData.description
        Accessible.onPressAction: list.pageRequested(modelData.page)
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "startPage"
    interactive: false
    // no current item: a ListView keeps it alive however far it scrolled away
    currentIndex: -1
    topMargin: AppShell.topInset
    bottomMargin: AppShell.bottomInset
    model: pages
    delegate: PageRow {}

    NavigationBar.title: qsTr("NativeExtras")
}
