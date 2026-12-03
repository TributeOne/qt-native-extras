// SPDX-License-Identifier: BSD-3-Clause
import QtQuick
import QuickUiTest

// The scroll physics page: a drag moves the list by about the finger's way and it comes to
// rest further on. What the curve looks like is the comparison tests' business
// (tools/compare_physics.py); this only shows that the page scrolls in the gallery.
PageScenario {
    id: scenario

    function scrollUp(ctx: ScenarioContext) {
        const list = ctx.find(scenario.pageName) as ListView;
        const before = list.contentY;
        const x = list.width / 2;
        ctx.drag(list, x, list.height * 0.7, x, list.height * 0.3, {
            touch: true,
            steps: 12,
            duration: 300
        });
        ctx.waitUntil(() => !list.scroller.scrolling, "the list at rest");
        ctx.check(list.contentY - before > list.height * 0.3,
                  "the list moved up by more than the finger's way: " + (list.contentY - before));
        ctx.note("moved by " + Math.round(list.contentY - before));
    }

    name: "scroll-physics"
    row: 0
    pageName: "scrollPhysicsPage"
    run: ctx => {
        ctx.step("open", () => scenario.open(ctx));
        ctx.step("scroll", () => scenario.scrollUp(ctx));
        ctx.step("back", () => scenario.back(ctx));
    }
}
