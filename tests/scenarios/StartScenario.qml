// SPDX-License-Identifier: BSD-3-Clause
import QtQuick
import QuickUiTest

// The gallery starts on its start page with one row per page. Required: without the start
// page the other scenarios have nothing to open.
UiScenario {
    id: scenario

    function showsRows(ctx: ScenarioContext) {
        ctx.waitFound("startPage");
        ctx.waitUntil(() => ctx.findAll("pageRow").length === 8, "eight rows on the start page");
    }

    name: "start"
    required: true
    run: ctx => {
        ctx.step("rows", () => scenario.showsRows(ctx));
    }
}
