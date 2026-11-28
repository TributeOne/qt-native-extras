// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

// The scroll edge effect drawn by Qt, for a native backend whose system has no effect that
// works over Qt's content (iOS 26; see docs/decisions/0016-system-scroll-edge-effect.md).
// AppShell creates one over its tabs and sets the properties below. It is an imitation of
// the system's two looks, not the system's pixels:
// - soft: the content under the bars is blurred, and the blur fades out towards the page;
// - hard (top edge only): the same blur, uniform over the bars' area, with a hairline at
//   its inner edge.
// Strength, heights and the hairline were set by eye against screenshots of the system's
// effect on iOS 27. Unlike the system's, it does not follow the accessibility settings.
// An edge shows nothing, captures nothing and costs nothing while no content is under its
// bars (distance 0); it fades in over the first `ramp` pixels of that distance.
//
// How it is drawn: the part of the current tab under the bars is captured live into a
// texture (ShaderEffectSource with a sourceRect, so only that strip is rendered a second
// time), put on the window's color (a tab without a background of its own is transparent
// there, and a blur of transparent pixels would let the sharp content show through) and
// blurred by MultiEffect, with a gradient as its mask for the soft look.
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

    // how far the soft blur reaches beyond the bars, and the distance over which an edge
    // fades in
    readonly property real reach: 16
    readonly property real ramp: 12
    readonly property color backdrop: Window.window?.color ?? "white"
    readonly property real pixel: 1 / Screen.devicePixelRatio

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

        x: 0
        y: origin
        width: effect.width
        height: uniform ? inset : strip
        visible: shown
        opacity: Math.min(1, distance / effect.ramp)
        clip: uniform

        Item {
            id: composed

            width: band.width
            height: band.strip
            visible: false

            Rectangle {
                anchors.fill: parent
                color: effect.backdrop
            }
            ShaderEffectSource {
                anchors.fill: parent
                sourceItem: band.shown ? effect.source : null
                sourceRect: Qt.rect(0, band.origin, band.width, band.strip)
            }
        }

        // opaque from the screen edge over three quarters of the bars' area, clear at the
        // strip's inner edge
        Rectangle {
            id: gradient

            readonly property real solid: 0.75 * band.inset / Math.max(1, band.strip)

            width: band.width
            height: band.strip
            visible: false
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: band.atTop ? "#ffffffff" : "#00ffffff"
                }
                GradientStop {
                    position: band.atTop ? gradient.solid : 1 - gradient.solid
                    color: "#ffffffff"
                }
                GradientStop {
                    position: 1
                    color: band.atTop ? "#00ffffff" : "#ffffffff"
                }
            }
        }
        ShaderEffectSource {
            id: mask

            width: band.width
            height: band.strip
            sourceItem: gradient
            visible: false
        }

        MultiEffect {
            width: band.width
            height: band.strip
            source: composed
            autoPaddingEnabled: false
            blurEnabled: true
            blurMax: 64
            blur: 1
            maskEnabled: !band.uniform
            maskSource: mask
            // with these values the mask maps alpha 0..1 onto smoothstep(0, 1, alpha)
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        // the dividing line of the hard look, in the system's separator colors
        Rectangle {
            y: band.height - height
            width: band.width
            height: effect.pixel
            visible: band.uniform
            color: effect.backdrop.hslLightness < 0.5 ? Qt.rgba(0.33, 0.33, 0.35, 0.6)
                                                      : Qt.rgba(0.24, 0.24, 0.26, 0.29)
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
