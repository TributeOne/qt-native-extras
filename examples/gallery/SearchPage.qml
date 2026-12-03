// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import NativeExtras.Physics
import NativeExtras.Shell

// The search tab's content: the live text of the shell's search field and the
// placeholder items that contain it.
ListView {
    id: list

    required property string searchText
    readonly property list<string> matches: {
        const text = searchText.trim().toLowerCase();
        const out = [];
        for (let i = 1; i <= 200; ++i) {
            const name = qsTr("Item %1").arg(i);
            if (text === "" || name.toLowerCase().includes(text))
                out.push(name);
        }
        return out;
    }
    // the list scrolls with PlatformScroller, like every list in the gallery
    readonly property PlatformScroller scroller: PlatformScroller {
        target: list
    }

    // for the scenarios (tests/scenarios), which find items by name
    objectName: "searchPage"
    interactive: false
    currentIndex: -1
    topMargin: AppShell.topInset
    bottomMargin: AppShell.bottomInset
    model: matches
    header: Label {
        width: list.width
        padding: 16
        wrapMode: Text.Wrap
        text: list.searchText === ""
              ? qsTr("Type into the search field. %1 items.").arg(list.count)
              : qsTr("Search text: \"%1\". %2 items.").arg(list.searchText).arg(list.count)
    }
    delegate: ItemDelegate {
        required property string modelData

        width: ListView.view ? ListView.view.width : 0
        text: modelData
    }
}
