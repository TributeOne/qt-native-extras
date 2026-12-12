// SPDX-License-Identifier: BSD-3-Clause
import QtQuick
import QuickUiTest
import NativeExtras.Shell
import NativeExtrasGalleryScenarios

// The keyboard page: with Qt's window scroll off (the page's default) a field gets focus,
// the software keyboard comes up, the window stays where it is and Keyboard.inset ends at the
// keyboard's height over the window; switching between the fields keeps the window still;
// with Qt's window scroll on again, Qt does move the window (so the check can fail). The
// keyboard exists only on an iPhone: elsewhere the keyboard steps are skipped.
PageScenario {
    id: scenario

    readonly property bool hasKeyboard: Qt.platform.os === "ios"
    // untyped: Qt.inputMethod is a QObject to qmllint, and a cast to InputMethod is null
    readonly property var inputMethod: Qt.inputMethod

    // the keyboard's height over the window as Qt reports it (window coordinates)
    function qtOverlap(ctx: ScenarioContext): real {
        const rect = scenario.inputMethod.keyboardRectangle;
        return Math.max(0, ctx.window.height - rect.y);
    }

    // Lets the keyboard's animation pass while checking every 16 ms that the window does not
    // move; returns the number of samples in which it had moved
    function samplesMoved(ctx: ScenarioContext, ms: int): int {
        let moved = 0;
        for (let t = 0; t < ms; t += 16) {
            if (WindowProbe.windowMoved(ctx.window))
                ++moved;
            ctx.waitFor(16);
        }
        return moved;
    }

    function waitKeyboardSettled(ctx: ScenarioContext) {
        ctx.waitUntil(() => Keyboard.visible && Keyboard.targetInset > 100
                      && Math.abs(Keyboard.inset - Keyboard.targetInset) < 0.5
                      && !scenario.inputMethod.animating,
                      "the keyboard up and the inset at its target");
    }

    function focusField(ctx: ScenarioContext, name: string) {
        const field = ctx.find(name) as Item;
        ctx.tap(field);
        ctx.waitUntil(() => field.activeFocus, name + " focused");
    }

    function stillWhileFocusing(ctx: ScenarioContext, name: string) {
        scenario.focusField(ctx, name);
        const moved = scenario.samplesMoved(ctx, 800);
        scenario.waitKeyboardSettled(ctx);
        ctx.equal(moved, 0, "samples with the window moved while " + name + " got focus");
        ctx.check(!WindowProbe.windowMoved(ctx.window), "the window not moved");
        const overlap = scenario.qtOverlap(ctx);
        ctx.check(Math.abs(Keyboard.inset - overlap) < 1,
                  "the inset " + Keyboard.inset + " equal to the keyboard's height " + overlap);
        const composer = ctx.find("bottomField") as Item;
        const bottom = composer.mapToItem(null, 0, composer.height).y;
        ctx.check(bottom <= ctx.window.height - Keyboard.inset + 0.5,
                  "the bottom field above the keyboard: its bottom " + bottom);
        ctx.note("inset " + Keyboard.inset.toFixed(1) + ", Qt's keyboard " + overlap.toFixed(1));
    }

    // On iOS a field that keeps its focus does not bring the keyboard back when tapped again
    // (Qt's showInputPanel does nothing there): the focus goes to the window's content
    function hideKeyboard(ctx: ScenarioContext) {
        scenario.inputMethod.hide();
        ctx.window.contentItem.forceActiveFocus();
        ctx.waitUntil(() => !Keyboard.visible && Keyboard.inset === 0 && !scenario.inputMethod.animating,
                      "the keyboard gone and the inset 0");
        ctx.waitUntil(() => !WindowProbe.windowMoved(ctx.window), "the window back in place");
    }

    name: "keyboard"
    row: 6
    pageName: "keyboardPage"
    run: ctx => {
        ctx.step("open", () => {
            scenario.open(ctx);
            ctx.check(!Keyboard.followsCursor, "Qt's window scroll off on the page");
        });
        if (!scenario.hasKeyboard) {
            ctx.skip("bottom field", "no software keyboard on " + Qt.platform.os);
            ctx.skip("top then bottom field", "no software keyboard on " + Qt.platform.os);
            ctx.skip("Qt's window scroll on", "no software keyboard on " + Qt.platform.os);
        } else {
            ctx.step("bottom field", () => scenario.stillWhileFocusing(ctx, "bottomField"));
            ctx.step("hide", () => scenario.hideKeyboard(ctx));
            ctx.step("top then bottom field", () => {
                scenario.stillWhileFocusing(ctx, "topField");
                scenario.stillWhileFocusing(ctx, "bottomField");
            });
            ctx.step("hide again", () => scenario.hideKeyboard(ctx));
            ctx.step("Qt's window scroll on", () => {
                ctx.tap(ctx.find("followsCursorSwitch") as Item);
                ctx.waitUntil(() => Keyboard.followsCursor, "Qt's window scroll on");
                scenario.focusField(ctx, "bottomField");
                ctx.waitUntil(() => WindowProbe.windowMoved(ctx.window),
                              "the window moved by Qt (the check sees a move)");
            });
            ctx.step("Qt's window scroll off again", () => {
                scenario.hideKeyboard(ctx);
                ctx.tap(ctx.find("followsCursorSwitch") as Item);
                ctx.waitUntil(() => !Keyboard.followsCursor, "Qt's window scroll off");
            });
        }
        ctx.step("back", () => scenario.back(ctx));
    }
}
