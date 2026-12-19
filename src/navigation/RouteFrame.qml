// SPDX-License-Identifier: BSD-3-Clause
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

// Derived from Flutter (https://github.com/flutter/flutter): barrier colour and edge shadow
// of Flutter 3.41.7's CupertinoPageRoute, and what its MaterialPageRoute draws around a page
// on Android. Copyright 2014 The Flutter Authors. All rights
// reserved. Used under the BSD 3-Clause License, see THIRD_PARTY_NOTICES.md.

// One route of a PageNavigator; pagenavigator.cpp sets the properties every frame
// and puts the page into `slot`. From bottom to top: the route's modal barrier over the
// pages below (Color(0x18000000) with Curves.ease; it takes touches while the route is
// pushed or shown), then the page, moved by the transition, with an opaque background and
// the edge shadow outside its left edge.
// PageNavigator.FadeTransition also fades and scales the page and rounds its corners
// (Flutter's FadeTransition, Transform.scale and ClipRRect around the page), and shows the
// page color behind a page that fades while the route above it moves (the ColoredBox of
// FadeForwardsPageTransitionsBuilder).
FocusScope {
    id: frame

    // Covered by a route whose animation completed, as under Flutter's Offstage: the page keeps
    // its layout (a hidden item would take a Page's header out of it), but nothing of it is drawn
    // (opacity 0 blocks the subtree in the scene graph, as visible: false does), and it is not
    // there for assistive technology: the frame is an interface of its own then, an invisible one,
    // and the platforms leave out all below it. pagenavigator.cpp also takes it out of the tab
    // chain; its barrier and the route above keep the pointers from it.
    property bool offstage: false
    property real pageX: 0 // where the page is drawn
    // The part of it that touches do not follow: they reach the page where it will be
    property real pageParallax: 0
    property real pageY: 0
    property real pageScale: 1
    property real pageOpacity: 1
    property real pageRadius: 0
    property bool backdrop: false
    property real shadowAlpha: 0
    property color barrierColor: "black"
    property real barrierAlpha: 0 // of the colour now, its own alpha included
    property bool barrierAbsorbs: false
    property color pageColor: "black"
    readonly property Item slot: content
    // no wheel and no hovering in the page (a route that leaves, is covered or is swiped)
    property bool veiled: false

    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    opacity: frame.offstage ? 0 : 1
    Accessible.ignored: !frame.offstage

    Rectangle {
        objectName: "barrier"
        anchors.fill: parent
        visible: frame.barrierAlpha > 0
        color: Qt.rgba(frame.barrierColor.r, frame.barrierColor.g, frame.barrierColor.b,
                       frame.barrierAlpha)
    }

    // ModalBarrier: nothing below gets the touch
    MouseArea {
        anchors.fill: parent
        enabled: frame.barrierAbsorbs
    }

    Rectangle {
        objectName: "backdrop"
        anchors.fill: parent
        visible: frame.backdrop
        color: frame.pageColor
    }

    // the shape the page is clipped to while its corners are round
    Rectangle {
        id: cornerMask

        objectName: "cornerMask"
        width: slot.width
        height: slot.height
        radius: frame.pageRadius
        visible: false
        layer.enabled: frame.pageRadius > 0
    }

    Item {
        id: slot
        x: frame.pageX - frame.pageParallax
        y: frame.pageY
        width: frame.width
        height: frame.height
        scale: frame.pageScale
        opacity: frame.pageOpacity
        // An item's opacity goes to each of its children, which shows the page's background
        // through its content, and clip cuts rectangles only: for both the page is drawn
        // into a texture first, only while it is translucent or has round corners.
        layer.enabled: frame.pageOpacity < 1 || frame.pageRadius > 0
        layer.effect: MultiEffect {
            maskEnabled: frame.pageRadius > 0
            maskSource: cornerMask
        }

        PaintOffset {
            width: slot.width
            height: slot.height
            dx: frame.pageParallax

            // _CupertinoEdgeShadowDecoration: 0x04000000 at the page edge to transparent, over
            // 5 % of the width, outside the page (Flutter paints it in 1 lp bands)
            Rectangle {
                x: -width
                width: 0.05 * frame.width
                height: parent.height
                visible: frame.shadowAlpha > 0
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop {
                        objectName: "shadowStop"
                        position: 1
                        color: Qt.rgba(0, 0, 0, frame.shadowAlpha)
                    }
                }
            }

            Rectangle {
                anchors.fill: parent
                color: frame.pageColor
            }

            // Qt Quick leaves out an item that clips, with all it holds, for an event outside the
            // item's bounds grown by the margin of the item's handlers (Qt 6.11.3,
            // QQuickItemPrivate::eventHandlingBounds). Half the width as a negative margin leaves
            // no bounds, so the page gets nothing new, stays enabled and looks as before.
            Item {
                id: content

                anchors.fill: parent
                clip: frame.veiled

                PointHandler {
                    enabled: false
                    margin: frame.veiled ? -content.width / 2 : 0
                }
            }
        }
    }
}
