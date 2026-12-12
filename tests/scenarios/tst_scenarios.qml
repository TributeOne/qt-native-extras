// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QuickUiTest
import NativeExtrasGallery
import NativeExtrasGalleryScenarios

// The one entry of a scenario run: creates the gallery's window (Main) once and runs the
// scenarios below in order, in one test function. A new scenario is a file of its own, or
// a PageScenario here, added to `scenarios` at its place in the run order.
Item {
    id: root

    // On an iPhone the system gives the gallery's window the whole screen: the run fixes
    // no size there.
    readonly property bool fullScreen: Qt.platform.os === "ios"

    // Qt Quick Test's own window, which the harness hides while the gallery's window is up
    width: 200
    height: 100

    Component {
        id: galleryComponent

        Main {}
    }

    UiTestCase {
        name: "Scenarios"
        when: windowShown

        runId: ScenarioRun.runId
        target: "gallery"
        outputDir: ScenarioRun.outputDir
        scenarioNames: ScenarioRun.scenarios
        scenarioNamesSource: ScenarioRun.scenariosVariable
        outputMarker: ScenarioRun.outputMarker
        resultMarker: ScenarioRun.resultMarker

        // A finger on every platform: touch is what the modules are made for, and their
        // mouse handling is a convenience of the desktop.
        touchInput: true
        // The gallery's own size, fixed, so pictures have the same size on every run.
        windowWidth: root.fullScreen ? 0 : 420
        windowHeight: root.fullScreen ? 0 : 800

        startApp: () => galleryComponent.createObject(root)

        scenarios: [
            StartScenario {},
            ScrollPhysicsScenario {},
            NavigationScenario {},
            PageScenario {
                name: "bars"
                row: 2
                pageName: "barsPage"
            },
            PageScenario {
                name: "search"
                row: 3
                pageName: "searchPage"
            },
            PageScenario {
                name: "accessory"
                row: 4
                pageName: "accessoryPage"
            },
            PageScenario {
                name: "media"
                row: 5
                pageName: "mediaPage"
            },
            KeyboardScenario {},
            PageScenario {
                name: "tracklist"
                row: 7
                pageName: "trackListPage"
            }
        ]
    }
}
