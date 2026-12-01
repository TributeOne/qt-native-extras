#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Compares the test host's route test mode (--route-test) with tools/flutter_ref.py.

Runs the test host (tests/auto) with --route-test=all (or reads existing CSVs with --csv-dir)
and compares, per scenario, the app's real item values (x of the top and bottom page in lp,
alpha of the edge shadow and the barrier, plus the controller value) with
`python3 tools/flutter_ref.py route ...` or `backswipe ...`:

- push/pop: `route --forward|--reverse --dt-ms 1`, row by row by t.
- backswipe-*, decide-*: drag phase per touch move against the recognizer's computation
  (kTouchSlop 18 lp swallowed, then value -= dx/width, clamped) from the CSV's samples;
  release: LSQ velocity via `velocity --samples` (40 ms rule via lift_ms), then
  `backswipe --width --release-x --velocity --fling-offset`: decision and animation.
- during-push-*: INTENTIONAL DEVIATION from Flutter (like native iOS): swiping back
  is possible while the push is still running. Push frames up to the grab against
  `route --forward`; grab frame against the last push frame (no jump); drag from the grab value
  (controller = visible curve value of the top page); bottom page, shadow and barrier via the
  piecewise linear map (0,0)-(grab value, visible value)-(1,1); from the release on, decision and
  controller/top page as in `backswipe` (start = value at release), the remaining quantities
  via the same map from the reference controller.
- fade-*: PageNavigator.FadeTransition, Flutter's page transition on Android. The rows are
  the pages' top left corners, scales, opacities and corner radii.
  fade-push/fade-pop: `androidroute --forward|--reverse --width`, row by row by t.
  fade-back-*: the system's back gesture as the platform reports it. Per progress event
  against `predictiveback --progress --touch-dy [--edge right]` for the screen's size; from
  the system's commit or cancel on against the same with `--commit` or `--cancel`, from the
  last event. fade-back-during-push: no preview while a page is pushed; the commit pops it,
  against `androidroute --reverse --start <controller value>`.
- All "# check" lines (logic, the host's bar model counts) must be OK.

Usage:
  python3 tools/compare_route.py [--app build-macos/tests/auto/NativeExtrasTestHost.app/Contents/MacOS/NativeExtrasTestHost]
                                 [--csv-dir DIR] [--keep DIR] [--limit 0.01] [--alpha-limit 1e-4]
  python3 tools/compare_route.py --android [SERIAL] [--apk FILE] ...
      runs the test host on an Android emulator or device instead (tools/android_host.py);
      there the window is the screen, so the width is the screen's and not the reference's
      430 lp, and the reference is computed for that width
Exit code 0 if everything is below the limits and all checks are OK.
"""

import argparse
import math
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
REF = os.path.join(HERE, "flutter_ref.py")
DEFAULT_APP = os.path.join(
    ROOT, "build-macos/tests/auto/NativeExtrasTestHost.app/Contents/MacOS/NativeExtrasTestHost")
sys.path.insert(0, HERE)
import android_host  # noqa: E402
import flutter_ref as fr  # noqa: E402

COLS = ["controller", "top_x", "bottom_x", "shadow_alpha", "barrier_alpha"]
# decisions from `flutter_ref.py selftest`
EXPECTED = {"decide-200-v500": "complete", "decide-100-v0": "cancel", "decide-300-v-500": "cancel"}


def read_csv(path):
    """-> (meta, {block: [(t, controller, top_x, bottom_x, shadow, barrier)]}, checks)"""
    meta, blocks, checks, block = {}, {"main": []}, [], "main"
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("t_ms"):
                continue
            if line.startswith("# check "):
                body = line[8:]
                ok = ": OK" in body
                name = body.split(": OK")[0] if ok else body.split(": FAIL")[0]
                checks.append((name, ok, body))
            elif line in ("# drag", "# release", "# push", "# grab"):
                block = line[2:]
                blocks[block] = []
            elif line.startswith("#"):
                for tok in line[1:].split():
                    if "=" in tok:
                        k, v = tok.split("=", 1)
                        meta[k] = v
            else:
                blocks[block].append(tuple(float(x) for x in line.split(",")))
    return meta, blocks, checks


def ref(*args):
    r = subprocess.run([sys.executable, REF] + [str(a) for a in args], capture_output=True, text=True, check=True)
    lines = r.stdout.strip().splitlines()
    header = lines[0].split(",")
    return [dict(zip(header, (float(x) for x in ln.split(",")))) for ln in lines[1:]], r.stderr


def deviations(app, expected):
    """app: rows of the app, expected: {t: (controller, top_x, bottom_x, shadow, barrier)}
    -> (max lp, max alpha/controller, compared rows, app rows without a reference)"""
    dlp = dval = 0.0
    n = 0
    extra = []
    for row in app:
        e = expected.get(round(row[0], 6))
        if e is None:
            extra.append(row)
            continue
        n += 1
        dval = max(dval, abs(row[1] - e[0]), abs(row[4] - e[3]), abs(row[5] - e[4]))
        dlp = max(dlp, abs(row[2] - e[1]), abs(row[3] - e[2]))
    return dlp, dval, n, extra


def compare_route(name, meta, blocks):
    w = float(meta["width"])
    rows, _ = ref("route", "--reverse" if name == "pop" else "--forward", "--dt-ms", "1")
    exp = {round(r["t_ms"], 6): (r["controller"], r["top_dx_frac"] * w, r["bottom_dx_frac"] * w,
                                 r["shadow_alpha"], r["barrier_alpha"]) for r in rows}
    app = blocks["main"]
    dlp, dval, n, extra = deviations(app, exp)
    last = exp[max(exp)]
    note = f"{n} rows compared (ref {len(rows)}), end app {meta.get('done_ms')} ms"
    if extra:
        # after t = 500 ms: the frame in which the controller reports completion (isDone only at t > 0.5 s)
        d_end = max(max(abs(r[1] - last[0]), abs(r[2] - last[1]), abs(r[3] - last[2])) for r in extra)
        note += f"; {len(extra)} row(s) after the ref end = final state (dev. {d_end:.1e})"
        dlp = max(dlp, d_end)
    if n != len(rows):
        note += " ROW COUNT MISMATCH!"
        dlp = math.inf
    return [("animation", dlp, dval, note)]


def drag_expected(meta, rows_app):
    """Drag phase: HorizontalDragGestureRecognizer (slop swallowed) + dragUpdate with clamping."""
    w = float(meta["width"])
    samples = [tuple(float(x) for x in s.split(":")) for s in meta["samples"].split(",")]
    exp = {}
    value, pending, accepted = 1.0, 0.0, False
    for (t0, x0), (t1, x1) in zip(samples, samples[1:]):
        dx = x1 - x0
        if not accepted:
            pending += dx
            if abs(pending) > fr.K_TOUCH_SLOP:  # DragStartBehavior.start: swallowed
                accepted = True
        else:
            value = min(1.0, max(0.0, value - dx / w))
        exp[round(t1, 6)] = ((value, (1 - value) * w, fr.PARALLAX * value * w,
                              fr.SHADOW_ALPHA * value, fr.BARRIER_ALPHA * fr.EASE.transform(value)))
    return exp, samples


def compare_backswipe(name, meta, blocks):
    w = float(meta["width"])
    res = []
    exp, samples = drag_expected(meta, blocks["drag"])
    dlp, dval, n, extra = deviations(blocks["drag"], exp)
    res.append(("drag", dlp if not extra else math.inf, dval, f"{n} moves"))
    # velocity: 40 ms rule (stopwatch since the last sample), otherwise LSQ
    lift = float(meta["lift_ms"])
    if math.floor(lift - samples[-1][0]) > 40:
        v, off, why = 0.0, 0.0, f"40 ms rule ({lift - samples[-1][0]:.0f} ms stationary)"
    else:
        rows, _ = ref("velocity", "--samples", ",".join(f"{t:g}:{x:g}" for t, x in samples))
        v, off = rows[0]["lsq_v"], rows[0]["lsq_offset"]
        why = f"LSQ v={v:.3f} lp/s, offset {off:.1f} lp"
    rows, err = ref("backswipe", "--width", w, "--release-x", meta["release_x"], "--velocity", v,
                    "--fling-offset", off, "--dt-ms", "1")
    decision = "cancel" if "cancel" in err.split("Decision:")[1].split(";")[0] else "complete"
    app_decision = meta["decision"]
    ok = decision == app_decision and EXPECTED.get(name, decision) == decision
    res.append(("decision", 0.0 if ok else math.inf, 0.0,
                f"app {app_decision}, ref {decision}"
                + (f", selftest {EXPECTED[name]}" if name in EXPECTED else "") + f"; {why}"))
    exp = {round(r["t_ms"], 6): (r["controller"], r["top_dx_px"], r["bottom_dx_px"], r["shadow_alpha"],
                                 r["barrier_alpha"]) for r in rows}
    dlp, dval, n, extra = deviations(blocks["release"], exp)
    note = f"{n} frames compared (ref {len(rows)}), end app {meta.get('done_ms')} ms"
    if extra:
        last = exp[max(exp)]
        d_end = max(max(abs(r[1] - last[0]), abs(r[2] - last[1]), abs(r[3] - last[2])) for r in extra)
        note += f"; {len(extra)} frame(s) after = final state (dev. {d_end:.1e})"
        dlp = max(dlp, d_end)
    if n != len(rows):
        note += " ROW COUNT MISMATCH!"
        dlp = math.inf
    res.append(("release (350 ms)", dlp, dval, note))
    return res


def grab_map(c, value, shown):
    """pagenavigator.cpp grabMap: (0,0) - (value, shown) - (1,1), piecewise linear."""
    if c == value:
        return shown
    if c < value:
        return shown * c / value
    return shown + (1.0 - shown) * (c - value) / (1.0 - value)


def grabbed_expected(w, c, g):
    """(controller, top_x, bottom_x, shadow, barrier) of a grabbed push at value c."""
    return (c, (1 - c) * w, fr.PARALLAX * grab_map(c, g["value"], g["secondary"]) * w,
            fr.SHADOW_ALPHA * grab_map(c, g["value"], g["shadow"]),
            fr.BARRIER_ALPHA * fr.EASE.transform(grab_map(c, g["value"], g["barrier"])))


def compare_during_push(name, meta, blocks):
    w = float(meta["width"])
    g = {k: float(meta["grab_" + k]) for k in ("value", "secondary", "shadow", "barrier")}
    res = []
    # push until the grab: Flutter's curves
    rows, _ = ref("route", "--forward", "--dt-ms", "1")
    exp = {round(r["t_ms"], 6): (r["controller"], r["top_dx_frac"] * w, r["bottom_dx_frac"] * w,
                                 r["shadow_alpha"], r["barrier_alpha"]) for r in rows}
    dlp, dval, n, extra = deviations(blocks["push"], exp)
    res.append(("push until grab", dlp if not extra else math.inf, dval, f"{n} frames, push_value {meta['push_value']}"))
    # grab frame against the last push frame; controller = visible curve value of the top page
    last, grab = blocks["push"][-1], blocks["grab"][0]
    jlp = max(abs(grab[2] - last[2]), abs(grab[3] - last[3]))
    jal = max(abs(grab[4] - last[4]), abs(grab[5] - last[5]))
    v0 = float(meta["push_value"])
    dc = abs(grab[1] - fr.FAST_EASE_IN_TO_SLOW_EASE_OUT.transform(v0))
    sec = fr.LINEAR_TO_EASE_OUT.transform(v0)
    dg = max(abs(g["secondary"] - sec), abs(g["shadow"] - sec), abs(g["barrier"] - v0))
    # without the map (everything linear in the controller) it would have jumped this far:
    naive = grabbed_expected(w, grab[1], {"value": grab[1], "secondary": grab[1], "shadow": grab[1], "barrier": grab[1]})
    nlp, nal = abs(naive[2] - last[3]), max(abs(naive[3] - last[4]), abs(naive[4] - last[5]))
    res.append(("grab frame", jlp, max(jal, dc, dg),
                f"jump {jlp:.1e} lp / alpha {jal:.1e}; controller {grab[1]:.6f} = fastEaseIn(v0) (dev. {dc:.1e});"
                f" without map: bottom {nlp:.2f} lp, alpha {nal:.4f}"))
    # drag from the grab value (slop already consumed)
    samples = [tuple(float(x) for x in s.split(":")) for s in meta["samples"].split(",")]
    slop_moves = len(samples) - 1 - len(blocks["drag"])
    exp, value = {}, grab[1]
    for (t0, x0), (t1, x1) in list(zip(samples, samples[1:]))[slop_moves:]:
        value = min(1.0, max(0.0, value - (x1 - x0) / w))
        exp[round(t1, 6)] = grabbed_expected(w, value, g)
    dlp, dval, n, extra = deviations(blocks["drag"], exp)
    res.append(("drag", dlp if not extra else math.inf, dval, f"{n} moves"))
    # release: velocity, decision, 350 ms as in backswipe
    lift = float(meta["lift_ms"])
    if math.floor(lift - samples[-1][0]) > 40:
        v, off, why = 0.0, 0.0, f"40 ms rule ({lift - samples[-1][0]:.0f} ms stationary)"
    else:
        rows, _ = ref("velocity", "--samples", ",".join(f"{t:g}:{x:g}" for t, x in samples))
        v, off = rows[0]["lsq_v"], rows[0]["lsq_offset"]
        why = f"LSQ v={v:.3f} lp/s, offset {off:.1f} lp"
    rows, err = ref("backswipe", "--width", w, "--release-x", meta["release_x"], "--velocity", v,
                    "--fling-offset", off, "--dt-ms", "1")
    decision = "cancel" if "cancel" in err.split("Decision:")[1].split(";")[0] else "complete"
    expected = "complete" if name.endswith("complete") else "cancel"
    ok = decision == meta["decision"] == expected
    res.append(("decision", 0.0 if ok else math.inf, 0.0,
                f"app {meta['decision']}, ref {decision}, expected {expected}; value {float(meta['release_value']):.4f}; {why}"))
    d0 = abs(rows[0]["controller"] - float(meta["release_value"]))
    exp = {round(r["t_ms"], 6): grabbed_expected(w, r["controller"], g) for r in rows}
    dlp, dval, n, extra = deviations(blocks["release"], exp)
    note = f"{n} frames compared (ref {len(rows)}), start controller dev. {d0:.1e}, end app {meta.get('done_ms')} ms"
    if extra:
        lastr = exp[max(exp)]
        d_end = max(max(abs(r[1] - lastr[0]), abs(r[2] - lastr[1]), abs(r[3] - lastr[2])) for r in extra)
        note += f"; {len(extra)} frame(s) after = final state (dev. {d_end:.1e})"
        dlp = max(dlp, d_end)
    if n != len(rows):
        note += " ROW COUNT MISMATCH!"
        dlp = math.inf
    res.append(("release (350 ms)", dlp, max(dval, d0), note))
    return res


def fade_deviations(app, expected):
    """app: rows of a fade scenario, expected: {t: the reference's row without t}
    -> (max lp: x, y, radius; max controller, scale, opacity; compared rows; rows without a reference)"""
    lp_columns = (1, 2, 5, 6, 7, 10)  # after the controller: x, y, scale, opacity, radius, twice
    dlp = dval = 0.0
    n = 0
    extra = []
    for row in app:
        e = expected.get(round(row[0], 6))
        if e is None:
            extra.append(row)
            continue
        n += 1
        for i, (a, b) in enumerate(zip(row[1:], e)):
            if i in lp_columns:
                dlp = max(dlp, abs(a - b))
            else:
                dval = max(dval, abs(a - b))
    return dlp, dval, n, extra


def fade_animation(part, rows, app, meta):
    """The frames of an animation against the reference's rows; a frame after the
    reference's end must show its final state: the controller and the top page (the page
    below is covered then, which a check of the scenario looks at)."""
    exp = {round(r[0], 6): r[1:] for r in rows}
    dlp, dval, n, extra = fade_deviations(app, exp)
    note = f"{n} frames compared (ref {len(rows)}), end app {meta.get('done_ms')} ms"
    if extra:
        last = exp[max(exp)]
        d_end = max(abs(a - b) for r in extra for a, b in zip(r[1:7], last))
        note += f"; {len(extra)} frame(s) after = final state (dev. {d_end:.1e})"
        dlp = max(dlp, d_end)
    if n != len(rows):
        note += " ROW COUNT MISMATCH!"
        dlp = math.inf
    return part, dlp, dval, note


def ref_rows(*args):
    rows, _ = ref(*args)
    return [tuple(r[c] for c in fr.ANDROID_ROUTE_HEADER) for r in rows]


def compare_fade_route(name, meta, blocks):
    w = float(meta["width"])
    if name == "fade-back-during-push":
        rows = ref_rows("androidroute", "--reverse", "--start", meta["start_value"], "--width", w, "--dt-ms", "1")
        return [fade_animation(f"pop from {float(meta['start_value']):g}", rows, blocks["release"], meta)]
    rows = ref_rows("androidroute", "--reverse" if name == "fade-pop" else "--forward", "--width", w, "--dt-ms", "1")
    return [fade_animation("animation", rows, blocks["main"], meta)]


def compare_fade_back(name, meta, blocks):
    size = (float(meta["screen_width"]), float(meta["screen_height"]))
    page = (float(meta["width"]), float(meta["height"]))
    right = meta["edge"] == "right"
    start_y = float(meta["start_y"])
    events = [tuple(float(x) for x in e.split(":")) for e in meta["events"].split(",")]
    res = []
    # each progress event: a function of the progress and the touch's y alone
    exp = {}
    for i, (progress, y) in enumerate(events):
        if page == size:
            args = ["predictiveback", "--width", size[0], "--height", size[1], "--progress", progress,
                    "--touch-dy", y - start_y] + (["--edge", "right"] if right else [])
            exp[float(i)] = ref_rows(*args)[0][1:]
        else:  # the navigator does not fill the window: the command has no option for that
            exp[float(i)] = fr.predictive_back_rows(*size, progress, y - start_y, right, None, 0.001, page)[0][1:]
    dlp, dval, n, extra = fade_deviations(blocks["drag"], exp)
    res.append(("gesture", dlp if not extra and n == len(events) else math.inf, dval,
                f"{n} progress events, edge {meta['edge']}, screen {size[0]:g} x {size[1]:g} lp"))
    progress, y = events[-1]
    end = meta["end"]
    if page == size:
        args = ["predictiveback", "--width", size[0], "--height", size[1], "--progress", progress,
                "--touch-dy", y - start_y, "--" + end, "--dt-ms", "1"] + (["--edge", "right"] if right else [])
        rows = ref_rows(*args)
    else:
        rows = fr.predictive_back_rows(*size, progress, y - start_y, right, end, 0.001, page)
    res.append(fade_animation(f"{end} from {progress:g}", rows, blocks["release"], meta))
    return res


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--app", default=DEFAULT_APP)
    p.add_argument("--csv-dir", help="use existing CSVs instead of running the app")
    p.add_argument("--keep", help="directory for the app's CSVs (default: temporary)")
    p.add_argument("--limit", type=float, default=0.01, help="positions (lp)")
    p.add_argument("--alpha-limit", type=float, default=1e-4, help="alpha and controller value")
    android_host.add_arguments(p)
    a = p.parse_args()

    d = a.csv_dir
    if not d and a.android is not None:
        d = a.keep or tempfile.mkdtemp(prefix="route-")
        device = android_host.Device(a.android)
        device.install(a.apk)
        out = device.out_dir("route")
        device.run(["--route-test=all", f"--route-out={out}"])
        device.fetch(out, d)
    elif not d:
        d = a.keep or tempfile.mkdtemp(prefix="route-")
        cmd = [a.app, "--route-test=all", f"--route-out={d}"]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
        if r.returncode != 0:
            sys.exit(f"App run failed ({r.returncode}):\n{r.stderr}")

    ok = True
    print(f"{'Scenario':<26} {'Part':<20} {'max. lp':>9} {'max. alpha/val':>15}  Note")
    for fn in sorted(os.listdir(d)):
        if not fn.endswith(".csv"):
            continue
        name = fn[:-4]
        meta, blocks, checks = read_csv(os.path.join(d, fn))
        parts = []
        if name.startswith("fade-back") and name != "fade-back-during-push":
            parts = compare_fade_back(name, meta, blocks)
        elif name in ("fade-push", "fade-pop", "fade-back-during-push"):
            parts = compare_fade_route(name, meta, blocks)
        elif name in ("push", "pop"):
            parts = compare_route(name, meta, blocks)
        elif name.startswith("during-push"):
            parts = compare_during_push(name, meta, blocks)
        elif name.startswith("backswipe") or name.startswith("decide"):
            parts = compare_backswipe(name, meta, blocks)
        if checks:
            bad = [c for c in checks if not c[1]]
            parts.append((f"{len(checks)} checks", 0.0 if not bad else math.inf, 0.0,
                          "all OK" if not bad else "FAIL: " + "; ".join(c[0] for c in bad)))
        for part, dlp, dval, note in parts:
            ok &= dlp < a.limit and dval < a.alpha_limit
            print(f"{name:<26} {part:<20} {dlp:>9.2e} {dval:>15.2e}  {note}")
    print(f"(width {meta.get('width')} lp; limits {a.limit} lp, {a.alpha_limit} for alpha/controller)")
    print("RESULT: " + ("all below the limit" if ok else "DEVIATION above the limit"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
