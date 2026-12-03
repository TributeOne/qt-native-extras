// SPDX-License-Identifier: BSD-3-Clause
import QtQuick
import QuickUiTest

// The navigation page: a tap on a row pushes the next page of the stack, and a swipe from
// the left edge pops one page at a time.
PageScenario {
    id: scenario

    function pushNext(ctx: ScenarioContext) {
        const navigator = scenario.navigatorOf(ctx);
        const rows = Array.from(ctx.findAll("navigationRow")).sort((a, b) => a.y - b.y);
        ctx.tap(rows[0]);
        ctx.waitUntil(() => navigator.depth === 3 && scenario.atRest(navigator.currentItem),
                      "the second page of the stack at rest");
    }

    function swipeBack(ctx: ScenarioContext) {
        const navigator = scenario.navigatorOf(ctx);
        const page = navigator.currentItem;
        ctx.drag(page, 4, page.height / 2, page.width * 0.8, page.height / 2, {
            touch: true,
            steps: 12,
            duration: 300
        });
        ctx.waitUntil(() => navigator.depth === 2 && scenario.atRest(navigator.currentItem),
                      "the first page of the stack at rest");
    }

    name: "navigation"
    row: 1
    pageName: "navigationPage"
    run: ctx => {
        ctx.step("open", () => scenario.open(ctx));
        ctx.step("push", () => scenario.pushNext(ctx));
        ctx.step("swipe-back", () => scenario.swipeBack(ctx));
        ctx.step("back", () => scenario.back(ctx));
    }
}
