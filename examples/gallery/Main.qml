// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Material
import NativeExtras.Navigation
import NativeExtras.Shell

// The gallery: an AppShell with a tab for the pages and a search tab. The start page lists
// the entries of `pages`; a new page is one file and one entry here.
Window {
    id: window

    readonly property list<PageEntry> pages: [
        PageEntry {
            title: qsTr("Scroll physics")
            description: qsTr("PlatformScroller on a long list")
            page: Component {
                ScrollPhysicsPage {}
            }
        },
        PageEntry {
            title: qsTr("Navigation")
            description: qsTr("PageNavigator: push, pop and back swipe")
            page: Component {
                NavigationPage {
                    navigator: navigator
                }
            }
        },
        PageEntry {
            title: qsTr("Tabs and navigation bar")
            description: qsTr("AppShell: titles, actions, back button, backend")
            page: Component {
                BarsPage {
                    shell: shell
                    navigator: navigator
                }
            }
        },
        PageEntry {
            title: qsTr("Search")
            description: qsTr("The search tab and its live search text")
            page: Component {
                SearchPage {
                    searchText: searchTab.searchText

                    NavigationBar.title: qsTr("Search")
                }
            }
        },
        PageEntry {
            title: qsTr("Accessory bar")
            description: qsTr("ShellAccessory: show it, change it, its action")
            page: Component {
                AccessoryPage {
                    accessory: accessory
                    taps: accessory.taps
                    actionsTriggered: accessory.actionsTriggered
                }
            }
        },
        PageEntry {
            title: qsTr("Media")
            description: qsTr("MediaSession: now playing, system commands")
            page: Component {
                MediaPage {}
            }
        },
        PageEntry {
            title: qsTr("Keyboard")
            description: qsTr("Keyboard: the inset, Qt's window scroll on or off")
            page: Component {
                KeyboardPage {}
            }
        },
        PageEntry {
            title: qsTr("Alerts")
            description: qsTr("Alert: a question, a notice, an action sheet")
            page: Component {
                AlertPage {}
            }
        },
        PageEntry {
            title: qsTr("Glass box")
            description: qsTr("GlassBox: a form of the app in the system's glass")
            page: Component {
                GlassBoxPage {}
            }
        },
        PageEntry {
            title: qsTr("Sheet")
            description: qsTr("Sheet: a list or a form of the app in the system's sheet")
            page: Component {
                SheetPage {}
            }
        },
        PageEntry {
            title: qsTr("Menus")
            description: qsTr("PopupMenu: a Menu as the system's menu")
            page: Component {
                MenuPage {}
            }
        },
        PageEntry {
            title: qsTr("Text")
            description: qsTr("TextEditMenu and TextLoupe: the system's menu and loupe over Qt's text")
            page: Component {
                TextPage {}
            }
        },
        PageEntry {
            title: qsTr("Track list")
            description: qsTr("Rows of different heights, a header that grows, a menu")
            page: Component {
                TrackListPage {}
            }
        },
        PageEntry {
            title: qsTr("Pages side by side")
            description: qsTr("PageScroller: lists turned with a finger, like tabs")
            page: Component {
                SidePagesPage {}
            }
        }
    ]

    width: 420
    height: 800
    visible: true
    color: systemPalette.window
    // not on iOS: Qt's VoiceOver bridge reads a window title as an element over everything
    title: Qt.platform.os === "ios" ? "" : qsTr("NativeExtras Gallery")
    // the content extends under the status bar and the home indicator; the shell's insets
    // say what the bars cover
    flags: Qt.platform.os === "ios" || Qt.platform.os === "android"
           ? Qt.Window | Qt.ExpandedClientAreaHint : Qt.Window
    // The Material style (the default style on Android) is light unless told otherwise, and
    // its "System" theme is read once at the start. The other styles follow the system's
    // color scheme by themselves and ignore this.
    Material.theme: Application.styleHints.colorScheme === Qt.Dark ? Material.Dark : Material.Light

    SystemPalette {
        id: systemPalette
    }

    AppShell {
        id: shell

        anchors.fill: parent
        accessory: ShellAccessory {
            id: accessory

            property int taps: 0
            property int actionsTriggered: 0
            property bool flagged: false

            title: qsTr("Accessory")
            subtitle: qsTr("A bar above the tab bar")
            visible: false
            actions: [
                ShellAction {
                    text: accessory.flagged ? qsTr("Remove flag") : qsTr("Flag")
                    icon.name: accessory.flagged ? "flag.fill" : "flag"
                    onTriggered: {
                        accessory.flagged = !accessory.flagged;
                        accessory.actionsTriggered++;
                    }
                }
            ]
            onTapped: taps++
        }

        ShellTab {
            title: qsTr("Gallery")
            icon.name: "square.grid.2x2"

            PageNavigator {
                id: navigator

                // for the scenarios (tests/scenarios), which find items by name
                objectName: "navigator"
                pageColor: systemPalette.window
                initialPage: StartPage {
                    pages: window.pages
                    onPageRequested: page => navigator.push(page)
                }
            }
        }
        ShellTab {
            id: searchTab

            title: qsTr("Search")
            role: ShellTab.Search

            SearchPage {
                anchors.fill: parent
                searchText: searchTab.searchText
            }
        }
    }
}
