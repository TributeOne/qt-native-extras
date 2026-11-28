// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick

// The scroll edge effect drawn by Qt, for a native backend whose system has no effect that
// works over Qt's content (iOS 26; see docs/decisions/0016-system-scroll-edge-effect.md).
// AppShell creates one over its tabs and sets the properties below. It is an imitation of
// the system's two looks, not the system's pixels:
// - soft: the content under the bars is blurred, and the blur fades out towards the page;
// - hard (top edge only): the same blur, uniform over the bars' area, with a hairline at
//   its inner edge.
// Strength, heights and the hairline were set by eye against screenshots of the system's
// effect on iOS 27.
// It follows two accessibility settings of the system, as the system's bars do:
// - Reduce Transparency: no blur and nothing shows through. The bars' area is filled with
//   the window's color; soft fades that color out over `reach` beyond the bars, hard ends
//   at the bars' inner edge with its hairline. Nothing is captured.
// - Increase Contrast: the top edge ends with a line of one logical pixel in a strong
//   color at the bars' inner edge, with both looks.
// An edge shows nothing, captures nothing and costs nothing while no content is under its
// bars (distance 0); it fades in over the first `ramp` pixels of that distance.
//
// How it is drawn: the part of the current tab under the bars is captured live into a
// texture (ShaderEffectSource with a sourceRect, so only that strip is rendered a second
// time) and blurred in three small passes of the shell's own shaders:
// - scrolledgereduce.frag reduces the strip to cells of `cell` x `cell` logical pixels,
//   each the mean of all the pixels around it, and puts them on the window's color (a tab
//   without a background of its own is transparent there, and a blur of transparent
//   pixels would let the sharp content show through);
// - scrolledgeblur.frag blurs the cells, across and then along the strip (a Gaussian of
//   `sigma` logical pixels);
// - scrolledgeband.frag shows them over the strip, faded out towards the page for the
//   soft look.
// Three things in it keep the band still while a list moves slowly under it. Each is
// there because the blur of a hairline, such as a list's divider, is fainter than one
// step of an 8 bit channel, and anything that rounds or skips it shows as a band over the
// whole width that comes and goes from frame to frame:
// - every pixel of the strip counts in the reduction, wherever it lies, and what scrolls
//   into the strip comes in gradually, over one cell. (QtQuick.Effects' MultiEffect drew
//   this before. On a screen with three pixels per logical pixel its blur took a line one
//   pixel high into account in some frames more than in others; with one pixel per
//   logical pixel it did not.)
// - the passes keep fractions (16 bit float textures);
// - the result is dithered instead of rounded.
Item {
    id: effect

    // the current tab; this item lies over it with the same geometry
    property Item source
    // what the bars cover and how far content reaches under them (ScrollEdgeTracker)
    property real topInset: 0
    property real bottomInset: 0
    property real topDistance: 0
    property real bottomDistance: 0
    // the look of the top edge; the bottom edge is always soft
    property bool hard: false
    // the system's accessibility settings (ShellBackend::reduceTransparency, increaseContrast)
    property bool reduceTransparency: false
    property bool increaseContrast: false

    // how far the soft blur reaches beyond the bars, and the distance over which an edge
    // fades in
    readonly property real reach: 16
    readonly property real ramp: 12
    readonly property color backdrop: Window.window?.color ?? "white"
    readonly property real pixel: 1 / Screen.devicePixelRatio
    readonly property bool dark: backdrop.hslLightness < 0.5

    // the blur's Gaussian, set by eye as the look was (it is what MultiEffect gave with
    // blur 1 and blurMax 64)
    readonly property real sigma: 14
    // The blur works on cells of the strip: `box` pixels each way (an even number, at most
    // 16, see scrolledgereduce.frag), which is `cell` logical pixels: 4 at the usual
    // pixel ratios.
    readonly property int box: Math.min(16, 2 * Math.ceil(2 * Screen.devicePixelRatio))
    readonly property real cell: box / Screen.devicePixelRatio

    component BlurPass: ShaderEffect {
        required property Item source
        required property size cells
        required property vector2d cellStep
        readonly property real sigma: effect.sigma / effect.cell

        width: parent.width
        height: parent.height
        visible: false
        fragmentShader: "scrolledgeblur.frag.qsb"
        layer.smooth: true
        layer.textureSize: cells
        layer.format: ShaderEffectSource.RGBA16F
    }

    component Band: Item {
        id: band

        required property bool atTop
        required property real inset
        // y of the strip in the tab
        required property real origin
        required property real distance
        property bool uniform: false
        // the strip that is captured: the bars' area and `reach` beyond it, so that the
        // uniform blur has the content next to its inner edge to blur from
        readonly property real strip: inset + effect.reach
        readonly property bool shown: distance > 0 && inset > 0 && effect.source !== null
        readonly property bool blurred: shown && !effect.reduceTransparency
        readonly property size cells: Qt.size(Math.max(1, Math.ceil(width / effect.cell) - 1),
                                              Math.max(1, Math.ceil(strip / effect.cell) - 1))
        // What is captured: the strip, made larger to whole cells. The surplus lies
        // towards the page, so that the capture ends at the screen edge where the strip
        // does.
        readonly property rect captured: {
            const h = (cells.height + 1) * effect.cell;
            return Qt.rect(0, atTop ? origin : origin + strip - h,
                           (cells.width + 1) * effect.cell, h);
        }

        x: 0
        y: origin
        width: effect.width
        height: uniform ? inset : strip
        visible: shown
        opacity: Math.min(1, distance / effect.ramp)
        clip: uniform

        ShaderEffectSource {
            id: capture

            width: band.captured.width
            height: band.captured.height
            visible: false
            sourceItem: band.blurred ? effect.source : null
            sourceRect: band.captured
            // one texel per pixel, and whole cells
            textureSize: Qt.size((band.cells.width + 1) * effect.box,
                                 (band.cells.height + 1) * effect.box)
            smooth: true
        }
        ShaderEffect {
            id: reduced

            readonly property Item source: capture
            readonly property size cells: band.cells
            readonly property real box: effect.box
            readonly property color backdrop: effect.backdrop

            width: band.width
            height: band.strip
            visible: false
            fragmentShader: "scrolledgereduce.frag.qsb"
            // The cells' textures are a few kilobytes and are rendered only while the
            // band is shown. They stay: a layer that was turned on with the band came up
            // black.
            layer.enabled: true
            layer.textureSize: band.cells
            layer.format: ShaderEffectSource.RGBA16F
        }
        BlurPass {
            id: across

            source: reduced
            cells: band.cells
            cellStep: Qt.vector2d(1 / band.cells.width, 0)
            layer.enabled: true
        }
        BlurPass {
            id: along

            source: across
            cells: band.cells
            cellStep: Qt.vector2d(0, 1 / band.cells.height)
            layer.enabled: true
        }
        ShaderEffect {
            readonly property Item source: along
            // where the strip lies among the cells: cell i has its center (i + 1) cells
            // from the origin of the captured rectangle
            readonly property vector2d cellOrigin: Qt.vector2d(
                -0.5 / band.cells.width,
                ((band.origin - band.captured.y) / effect.cell - 0.5) / band.cells.height)
            readonly property vector2d cellSpan: Qt.vector2d(
                band.width / effect.cell / band.cells.width,
                band.strip / effect.cell / band.cells.height)
            // opaque from the screen edge over three quarters of the bars' area, clear at
            // the strip's inner edge
            readonly property real solid: band.uniform
                                          ? 1 : 0.75 * band.inset / Math.max(1, band.strip)
            readonly property real atTop: band.atTop ? 1 : 0

            width: band.width
            height: band.strip
            visible: !effect.reduceTransparency
            fragmentShader: "scrolledgeband.frag.qsb"
        }

        // Reduce Transparency: the window's color instead of the blur, opaque over the
        // bars' area, so that no text shows under the bars. The soft look fades it out
        // beyond the bars; the uniform one is cut off at their inner edge (clip).
        Rectangle {
            id: fill

            readonly property color clear: Qt.rgba(effect.backdrop.r, effect.backdrop.g,
                                                   effect.backdrop.b, 0)
            readonly property real solid: band.inset / Math.max(1, band.strip)

            width: band.width
            height: band.strip
            visible: effect.reduceTransparency
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: band.atTop ? effect.backdrop : fill.clear
                }
                GradientStop {
                    position: band.atTop ? fill.solid : 1 - fill.solid
                    color: effect.backdrop
                }
                GradientStop {
                    position: 1
                    color: band.atTop ? fill.clear : effect.backdrop
                }
            }
        }

        // The dividing line at the bars' inner edge: the hairline of the hard look, in the
        // system's separator colors, and with Increase Contrast a stronger line under the
        // top bars with both looks. The bottom edge has none: the system outlines the
        // floating tab bar itself and puts no line across the screen.
        Rectangle {
            y: band.inset - height
            width: band.width
            height: effect.increaseContrast ? 1 : effect.pixel
            visible: band.uniform || (band.atTop && effect.increaseContrast)
            color: effect.increaseContrast
                   ? (effect.dark ? Qt.rgba(1, 1, 1, 0.6) : Qt.rgba(0, 0, 0, 0.6))
                   : (effect.dark ? Qt.rgba(0.33, 0.33, 0.35, 0.6)
                                  : Qt.rgba(0.24, 0.24, 0.26, 0.29))
        }
    }

    Band {
        atTop: true
        inset: effect.topInset
        origin: 0
        distance: effect.topDistance
        uniform: effect.hard
    }
    Band {
        atTop: false
        // under the bars, not behind a keyboard that is part of the inset
        inset: Math.min(effect.bottomInset, 180)
        origin: effect.height - effect.bottomInset - effect.reach
        distance: effect.bottomDistance
    }
}
