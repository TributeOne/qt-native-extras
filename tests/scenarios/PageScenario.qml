// SPDX-License-Identifier: BSD-3-Clause
import QtQuick
import QuickUiTest
import NativeExtras.Navigation

// One gallery page: opens it from the start page with a tap on its row and leaves it with
// a swipe from the left edge. Both go through PlatformScroller and PageNavigator as a
// finger does. A scenario of a page with more to check sets `run` and calls open() and
// back() itself; the cleanup brings a run that stopped inside a page back to the start
// page, so the next scenario finds its row.
UiScenario {
    id: scenario

    // The page's row on the start page, in the order of the table in the gallery's Main.qml.
    property int row
    // The objectName of the page's root item.
    property string pageName

    function navigatorOf(ctx: ScenarioContext): PageNavigator {
        return ctx.waitFound("navigator") as PageNavigator;
    }

    // Whether item stands where the window's left edge is: a page that slides in or out
    // does not.
    function atRest(item: Item): bool {
        return Math.abs(item.mapToItem(null, 0, 0).x) < 0.5;
    }

    // Swipes the top page back from the left edge: from inside the edge strip to most of
    // the width, past the half that pops. The navigator is the target, not the page: the
    // page follows the finger, and a drag is counted in its target's coordinates.
    function swipeBack(ctx: ScenarioContext) {
        const navigator = scenario.navigatorOf(ctx);
        ctx.drag(navigator, 4, navigator.height / 2, navigator.width * 0.8, navigator.height / 2, {
            touch: true,
            steps: 12,
            duration: 300
        });
    }

    // Waits until the start page's list stands still. Right after the start it still moves:
    // the shell's insets arrive with the bars, and a tap aimed before that misses its row.
    function waitForStartPage(ctx: ScenarioContext) {
        const list = ctx.waitFound("startPage") as ListView;
        let last = NaN;
        ctx.waitUntil(() => {
            const same = list.contentY === last && scenario.atRest(list);
            last = list.contentY;
            return same;
        }, "the start page at rest");
    }

    function open(ctx: ScenarioContext): Item {
        const navigator = scenario.navigatorOf(ctx);
        ctx.equal(navigator.depth, 1, "the navigator's depth on the start page");
        scenario.waitForStartPage(ctx);
        const rows = Array.from(ctx.findAll("pageRow")).sort((a, b) => a.y - b.y);
        ctx.check(scenario.row < rows.length, "the start page has a row " + scenario.row);
        ctx.tap(rows[scenario.row]);
        const page = ctx.waitFound(scenario.pageName) as Item;
        ctx.waitUntil(() => navigator.depth === 2 && scenario.atRest(page),
                      "the page " + scenario.pageName + " at rest");
        return page;
    }

    function back(ctx: ScenarioContext) {
        const navigator = scenario.navigatorOf(ctx);
        scenario.swipeBack(ctx);
        ctx.waitUntil(() => navigator.depth === 1, "the navigator back at the start page");
        ctx.waitGone(scenario.pageName);
    }

    run: ctx => {
        ctx.step("open", () => scenario.open(ctx));
        ctx.step("back", () => scenario.back(ctx));
    }
    cleanup: ctx => {
        const navigator = scenario.navigatorOf(ctx);
        navigator.popToRoot();
        ctx.waitUntil(() => navigator.depth === 1 && scenario.atRest(ctx.find("startPage") as Item),
                      "the start page at rest");
    }
}
