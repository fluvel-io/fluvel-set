// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick

// Touch gestures on the image it holds: two fingers zoom, move and turn it, one finger moves
// it once zoomed, and the mouse wheel zooms on the desktop. When the fingers are lifted, the
// image settles on the nearest quarter turn: it comes back below 45 degrees, and turns beyond.
//
// The handlers are on this item, which never moves: handlers on the transformed item would see
// their own effect in the positions of the fingers, and shake.
Item {
    id: root

    default property alias contentData: content.data

    // Size of the image drawn in the content, in pixels, and how it fills the view.
    property size imageSize
    property bool cropped: false

    readonly property real maxZoom: 5
    // Short: it delays what was asked for, a change of camera.
    readonly property int restoreDuration: 120

    property real zoom: 1
    property real angle: 0
    // Offset of the center of the content from the center of the view.
    property real offsetX: 0
    property real offsetY: 0
    // Scale that makes the image fill the view again once turned by a quarter.
    property real turnFit: 1

    readonly property bool gestureActive: pinch.active || drag.active
    // Nothing to move without an image.
    readonly property bool hasImage: imageSize.width > 0 && imageSize.height > 0

    readonly property bool restoring: restoreAnimation.running

    // The image is back to 100 % and upright, see restore().
    signal restored

    clip: true

    function isQuarter(degrees) {
        return Math.abs(Math.round(degrees / 90)) % 2 === 1;
    }

    // Scale at which the image is drawn, turned by a quarter or not.
    function imageScale(quarter) {
        const w = quarter ? imageSize.height : imageSize.width;
        const h = quarter ? imageSize.width : imageSize.height;

        if (w <= 0 || h <= 0 || width <= 0 || height <= 0)
            return 0;

        return cropped ? Math.max(width / w, height / h) : Math.min(width / w, height / h);
    }

    function turnFitFor(degrees) {
        const straight = imageScale(false);

        return isQuarter(degrees) && straight > 0 ? imageScale(true) / straight : 1;
    }

    // Offset kept so that a zoomed image leaves no gap at the edges of the view.
    function clamped(offset, imageLength, viewLength) {
        const limit = Math.max(0, (imageLength - viewLength) / 2);

        return zoom <= 1 ? 0 : Math.max(-limit, Math.min(limit, offset));
    }

    // Scale by a factor and turn by some degrees around a point of the view, which stays under
    // the fingers.
    function transformAround(point, factor, degrees) {
        const px = point.x - width / 2;
        const py = point.y - height / 2;
        const dx = px - offsetX;
        const dy = py - offsetY;
        const radians = degrees * Math.PI / 180;

        offsetX = px - factor * (dx * Math.cos(radians) - dy * Math.sin(radians));
        offsetY = py - factor * (dx * Math.sin(radians) + dy * Math.cos(radians));
        angle += degrees;
    }

    function zoomAround(point, factor) {
        const newZoom = Math.max(1, Math.min(maxZoom, zoom * factor));

        transformAround(point, newZoom / zoom, 0);
        zoom = newZoom;
    }

    // Come to rest: nearest quarter turn, and no gap at the edges.
    function settle() {
        settleAnimation.stop();

        const target = Math.round(angle / 90) * 90;
        const fit = turnFitFor(target);
        const quarter = isQuarter(target);
        const scale = imageScale(quarter) * zoom;

        angleAnimation.to = target;
        fitAnimation.to = fit;
        offsetXAnimation.to = clamped(offsetX, scale * (quarter ? imageSize.height : imageSize.width),
                                      width);
        offsetYAnimation.to = clamped(offsetY, scale * (quarter ? imageSize.width : imageSize.height),
                                      height);
        settleAnimation.start();
    }

    // Animated reset(), which emits restored() at the end: at once when there is nothing to undo.
    function restore() {
        settleAnimation.stop();

        if (zoom === 1 && angle % 360 === 0 && offsetX === 0 && offsetY === 0) {
            reset();
            restored();
            return;
        }

        // The shortest way to an upright image.
        restoreAngleAnimation.to = Math.round(angle / 360) * 360;
        restoreAnimation.restart();
    }

    function reset() {
        restoreAnimation.stop();
        settleAnimation.stop();
        zoom = 1;
        angle = 0;
        offsetX = 0;
        offsetY = 0;
        turnFit = 1;
    }

    // The view or the image changed: adapt at once, unless the fingers are on the image.
    function adapt() {
        if (gestureActive)
            return;

        restoreAnimation.complete();
        settle();
        settleAnimation.complete();
    }

    onWidthChanged: adapt()
    onHeightChanged: adapt()
    onImageSizeChanged: adapt()
    onCroppedChanged: adapt()

    onGestureActiveChanged: {
        if (gestureActive) {
            restoreAnimation.complete();
            settleAnimation.stop();
        } else {
            settle();
        }
    }

    ParallelAnimation {
        id: settleAnimation

        // The same turn, written below a full one.
        onFinished: root.angle %= 360

        NumberAnimation {
            id: angleAnimation
            target: root
            property: "angle"
            duration: 200
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            id: fitAnimation
            target: root
            property: "turnFit"
            duration: 200
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            id: offsetXAnimation
            target: root
            property: "offsetX"
            duration: 200
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            id: offsetYAnimation
            target: root
            property: "offsetY"
            duration: 200
            easing.type: Easing.OutCubic
        }
    }

    ParallelAnimation {
        id: restoreAnimation

        onFinished: {
            root.angle = 0;
            root.restored();
        }

        NumberAnimation {
            target: root
            property: "zoom"
            to: 1
            duration: root.restoreDuration
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            id: restoreAngleAnimation
            target: root
            property: "angle"
            duration: root.restoreDuration
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: root
            property: "turnFit"
            to: 1
            duration: root.restoreDuration
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: root
            property: "offsetX"
            to: 0
            duration: root.restoreDuration
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: root
            property: "offsetY"
            to: 0
            duration: root.restoreDuration
            easing.type: Easing.OutCubic
        }
    }

    Item {
        id: content

        width: root.width
        height: root.height
        x: root.offsetX
        y: root.offsetY
        scale: root.zoom * root.turnFit
        rotation: root.angle
    }

    PinchHandler {
        id: pinch

        target: null
        enabled: root.hasImage

        onScaleChanged: delta => root.zoomAround(centroid.position, delta)
        onRotationChanged: delta => root.transformAround(centroid.position, 1, delta)
        onTranslationChanged: delta => {
            root.offsetX += delta.x;
            root.offsetY += delta.y;
        }
    }

    DragHandler {
        id: drag

        target: null
        enabled: root.hasImage && root.zoom > 1

        onTranslationChanged: delta => {
            root.offsetX += delta.x;
            root.offsetY += delta.y;
        }
    }

    WheelHandler {
        target: null
        enabled: root.hasImage
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad

        onWheel: event => {
            root.zoomAround(point.position, Math.pow(1.15, event.angleDelta.y / 120));
            root.settle();
        }
    }
}
