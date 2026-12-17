// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#include "display_adjustment.hpp"
#endif

#include "contour_point_item.hpp"
#include "frame_pipeline.hpp"
#include "image_viewer_listener.hpp"
#include "overlay_text_item.hpp"
#include "point_layer.hpp"

#include <QGraphicsBlurEffect>
#include <QGraphicsPathItem>
#include <QGraphicsPixmapItem>
#include <QGraphicsRectItem>
#include <QGraphicsView>
#include <QImage>
#include <QTimer>
#include <QTransform>

#include <utility>

class QWheelEvent;
class QMouseEvent;
class QResizeEvent;
class QGraphicsScene;

class QDragEnterEvent;
class QDragMoveEvent;
class QDragLeaveEvent;
class QDropEvent;

namespace fluvel
{

constexpr int kUserIdleTimeoutMs{2000};

class ImageViewerInteraction;
class HudOverlayController;
class MiniMapWidget;
class FrameThrottle;

/**
 * @brief Image viewer widget with interaction and overlay support.
 *
 * This widget provides a complete image viewing component based on QGraphicsView,
 * including:
 * - image display and scaling
 * - contour rendering
 * - user interactions (zoom, pan, behaviors)
 * - overlays (text, pixel info, zoom feedback)
 * - optional frame throttling for controlled display rate
 *
 * Architecture:
 * - Rendering is handled via a QGraphicsScene (pixmap + items)
 * - Interactions are delegated to an ImageViewerInteraction
 * - External callbacks are forwarded through ImageViewerListener
 *
 * The widget supports both direct image updates and frame-based updates
 * (DisplayFrame), with optional throttling for performance control.
 *
 * @note Interaction and listener are not owned by this class.
 *       Their lifetime must exceed the widget.
 */
class ImageViewerWidget : public QGraphicsView
{
    Q_OBJECT

public:
    // --- Public API (external users) ---
    explicit ImageViewerWidget(QWidget* parent = nullptr);

    explicit ImageViewerWidget(const ViewConfig& viewConfig, QWidget* parent = nullptr);

    ~ImageViewerWidget() override;

    /**
     * @brief Sets the interaction handler.
     *
     * @param interaction Interaction object (not owned).
     */
    void setInteraction(ImageViewerInteraction* interaction);

    /**
     * @brief Sets the listener for external callbacks.
     *
     * @param listener Listener object (not owned).
     */
    void setListener(ImageViewerListener* listener);

    /**
     * @brief Sets the maximum display frame rate.
     *
     * If fps > 0, frames are throttled to the specified rate.
     * If fps == 0, throttling is disabled.
     *
     * @param fps Maximum frames per second.
     */
    void setMaxDisplayFps(double fps);

    /**
     * @name Configuration
     * @brief Runtime configuration of the presentation.
     *
     * The viewer only knows how it presents what it is given (mirror, smoothing,
     * overlays). What is drawn (image, styled layers) is decided by the caller.
     * @{
     */

    /**
     * @brief Applies the presentation options.
     *
     * @param view The options.
     * @param notify True to tell the user about a changed option (mirror, smoothing); false when
     *        the caller changes it by itself and the user did not ask for it.
     */
    void applyViewConfig(const fluvel::ViewConfig& view, bool notify = true);
    /** @} */

    /**
     * @name Display
     * @brief Functions related to image and overlay display.
     *
     * These functions update what is rendered in the viewer,
     * including image content, contours and UI overlays.
     * @{
     */

    /**
     * @brief Sets the current image.
     */
    void setImage(const QImage& img);

    /**
     * @brief Sets the layers of points drawn over the image.
     *
     * Each layer is drawn with its own style; the viewer does not know
     * which algorithm produced the points. Layers beyond the given list
     * are emptied.
     */
    void setLayers(const QVector<PointLayer>& layers);

    /**
     * @brief Shows an outline over the image (for example the shape being placed).
     *
     * The outline is a vector item of the scene, in image coordinates: it is
     * drawn at the resolution of the screen, with a constant width and
     * anti-aliasing, and moving it does not touch the image.
     *
     * @param path Outline in image coordinates.
     */
    void setShapeOverlay(const QPainterPath& path);

    /// Hides the outline set by setShapeOverlay().
    void clearShapeOverlay();

    /**
     * @brief Sets the current display frame.
     *
     * Submits display-ready image and contour data to the rendering pipeline.
     *
     * @param frame Display frame to render.
     */
    void setDisplayFrame(const DisplayFrame& frame);

    /**
     * @brief Returns the current display frame.
     *
     * The returned frame contains the current image and contour data
     * displayed by the viewer.
     *
     * @return Current display frame.
     */
    [[nodiscard]]
    DisplayFrame displayFrame() const;

    /**
     * @brief Displays a text overlay.
     */
    void setText(const QString& text);

    /**
     * @brief Sets the alignment of the overlay text.
     *
     * Controls how the text is positioned inside the overlay bounding box.
     * Typical values include:
     * - Qt::AlignCenter | Qt::AlignVCenter (HUD / video mode)
     * - Qt::AlignLeft   | Qt::AlignTop     (debug / image mode)
     *
     * @param align Qt alignment flags (combination of Qt::AlignmentFlag).
     */
    void setOverlayAlignment(Qt::Alignment align);

    /**
     * @brief Sets the minimum width of the overlay background.
     *
     * If set to 0, the overlay width adapts dynamically to the text content.
     * If greater than 0, the width is clamped to at least this value,
     * ensuring a stable layout.
     *
     * @param minW Minimum width in pixels.
     */
    void setOverlayMinWidth(qreal minW);

    /**
     * @brief Blurs the displayed image.
     *
     * @param radius Blur radius in pixels (0 disables the blur).
     */
    void setBlurRadius(int radius);

    /**
     * @brief Draws the layers desaturated and darkened.
     *
     * @param dimmed True to dim the layers, false to draw them with their own colors.
     */
    void setLayersDimmed(bool dimmed);

    /**
     * @brief Returns the current image.
     */
    const QImage& image() const;

    /**
     * @brief Renders the current view to an image.
     */
    QImage renderToImage() const;

    /**
     * @brief Displays a temporary notification.
     *
     * Shows a transient HUD message using the notification preset.
     *
     * @param text Message to display.
     */
    void showNotification(const QString& text);

    /**
     * @brief Displays a temporary message near the mouse cursor.
     *
     * Shows a transient HUD message using the cursor preset.
     *
     * @param text Message to display.
     */
    void showCursorMessage(const QString& text);

    /**
     * @brief Displays a temporary message in the top-left corner of the visible part.
     *
     * Shows a transient HUD message using the corner preset. Unlike the cursor message, it does
     * not follow the mouse: it suits a value that changes while the mouse is dragged, such as
     * the display window of a volume.
     *
     * @param text Message to display.
     */
    void showCornerMessage(const QString& text);

    /**
     * @brief Displays the current zoom level.
     *
     * Shows a transient HUD message near the mouse cursor containing the
     * specified zoom percentage.
     *
     * @param percent Zoom level expressed as a percentage.
     */
    void showZoomHud(int percent);

    void positionCursorOverlay();

    /**
     * @brief Returns the displayed image rectangle in viewport coordinates.
     *
     * The returned rectangle corresponds to the visible image area inside
     * the viewport, after applying the current view transformation.
     *
     * This is useful for positioning UI elements relative to the displayed
     * image rather than the whole viewport (e.g. fullscreen controls or
     * image overlays).
     *
     * @return Displayed image rectangle in viewport coordinates.
     */
    QRect displayedImageRect() const;

    /**
     * @brief Adjusts an overlay position to keep it fully visible.
     *
     * The overlay is initially placed relative to an anchor point using the
     * preferred offset. If it would extend outside the viewport, its position
     * is adjusted to keep it fully visible.
     *
     * @param anchorViewPos Anchor position in viewport coordinates.
     * @param overlaySize Overlay size in viewport coordinates.
     * @param preferredOffset Preferred offset from the anchor position.
     * @return Adjusted position in viewport coordinates.
     */
    [[nodiscard]]
    QPoint adjustOverlayPosition(const QPoint& anchorViewPos, const QSize& overlaySize,
                                 const QPoint& preferredOffset) const;

    /**
     * @name Internal API
     * @brief Functions used by behaviors and interaction system.
     * @{
     */

    void toggleFullscreen();
    void enterFullscreenMode();
    void leaveFullscreenMode();

    void applyAutoFit();
    bool isAutoFitEnabled() const;

    bool isPanRelevant() const;
    void userInteracted();
    void translateView(double dx, double dy);
    void scaleView(double sx, double sy);

    QPoint imageCoordinatesFromView(const QPoint& viewPos) const;
    QRgb pixelColorAt(const QPoint& imagePos) const;
    bool isPixelVisible(const QPoint& viewPos) const;
    bool isGrayscale() const;

    void onColorPicked(const QColor& color, const QPoint& imagePos);

    bool hasImage() const;

    void setDragHighlight(bool enabled);
    void notifyImageDropped(const QString& path);

    void updateMiniMap();
    void positionMiniMap();
    void onMiniMapCenterRequested(const QPointF& scenePoint);
    void updateMiniMapThumbnail();

    bool isUserActive() const;
    bool isFullscreen() const;

    /** @} */

signals:
    /**
     * @brief Emitted when the user zooms with the wheel or goes back to the fitted view.
     *
     * It lets an owner that shows several viewers keep their zoom together.
     */
    void zoomChanged();

    /**
     * @brief Emitted when the image is clicked.
     */
    void imageClicked(int x, int y);

    /**
     * @brief Emitted when a frame is displayed.
     */
    void frameDisplayed(const fluvel::FrameTimestamps& ts);

    /**
     * @brief Emitted when an image is dropped.
     */
    void imageDropped(const QString& path);

    /**
     * @brief Emitted when the user requests toggling fullscreen mode.
     */
    void toggleFullscreenRequested();

    /**
     * @brief Emitted when user activity is detected.
     *
     * This signal is emitted whenever the user interacts with the
     * viewer (mouse movement, mouse button press, wheel event, etc.).
     *
     * It can be used to restore UI elements that were hidden after
     * a period of inactivity, such as fullscreen controls or the
     * mouse cursor.
     */
    void activityDetected(const QPoint& viewPos);

    /**
     * @brief Emitted when the viewer becomes idle.
     *
     * This signal is emitted after a configurable period of user
     * inactivity.
     *
     * It can be used to hide UI elements such as fullscreen controls
     * or the mouse cursor.
     */
    void idle();

protected:
    void wheelEvent(QWheelEvent* event) override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    bool viewportEvent(QEvent* event) override;

    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;

    void enterEvent(QEnterEvent*) override;

    void resizeEvent(QResizeEvent* event) override;

private:
    enum class OverlayPosition
    {
        TopLeft,
        TopRight,
        BottomLeft,
        BottomRight,
        Center
    };

    // internal init
    void initializeView();

    void setupView();
    void setupScene();
    void setupItems();
    void setupGlobalOverlays();
    void setupMiniMap();
    void setupInfoOverlay();
    ContourPointsItem* layerItem(int index);
    void applyLayerColors();
    void setupTimers();

    // internal image display
    void displayFrameNow(const DisplayFrame& f);
    void updatePixmap(const QImage& img);
    void updatePixmapItem(const QImage& img);
    void showPixmap(const QImage& shown);
    void refreshDisplayedPixmap();
    void updateSceneRect(const QImage& img);
    void handleImageSizeChanged();

    // interactions
    bool handleInteractionWheel(QWheelEvent* event);
    double computeZoomFactor(QWheelEvent* event) const;
    bool applyZoom(QWheelEvent* event, double factor);
    void updateOverlays(const QPoint& overlayPosition);
    void updateInteractionAfterZoom();

    void updateCursor(const QMouseEvent* e);
    double currentZoom() const;

    void updateViewOptions();
    void updateFlip();
    void updateSmoothDisplay();
    void updateTextOverlayVisibility();
    void updateMiniMapVisibility();

    bool supportsDragDrop() const;

    void notifyUserActivity(const QPoint& viewPos);

    OverlayTextItem* createOverlayItem();

    /**
     * @brief Returns the current viewport position of an overlay.
     *
     * Converts the overlay scene position to viewport coordinates.
     *
     * @param overlay Overlay item.
     * @return Current overlay position in viewport coordinates.
     */
    QPoint overlayPosition(const OverlayTextItem* overlay) const;

    /**
     * @brief Moves an overlay to a specific viewport position.
     *
     * The specified position is expressed in viewport coordinates and is
     * internally converted to scene coordinates before moving the overlay.
     *
     * @param overlay Overlay item to move.
     * @param position Desired position in viewport coordinates.
     */
    void moveOverlay(OverlayTextItem* overlay, const QPoint& position);

    /**
     * @brief Runs an action that moves or scales the view, and keeps the info overlay in place.
     *
     * The info overlay is an item of the scene, so it would follow the scene when the view
     * scrolls or zooms. Its position on the screen is read before the action and restored
     * after it.
     *
     * @param action Callable without parameters, for example a lambda.
     */
    template <typename Action>
    void keepOverlayInPlace(Action&& action)
    {
        const QPoint position = overlayPosition(infoOverlay_);

        std::forward<Action>(action)();

        moveOverlay(infoOverlay_, position);
    }

    /**
     * @brief Anchors an overlay to a predefined viewport location.
     *
     * Positions the overlay relative to one of the predefined viewport
     * anchors (top-left, top-right, bottom-left, bottom-right or center).
     * An optional offset can be supplied to fine-tune the final placement.
     *
     * @param overlay Overlay item to position.
     * @param position Desired viewport anchor.
     * @param offset Additional offset applied after anchoring.
     */
    void anchorOverlay(OverlayTextItem* overlay,
                       OverlayPosition position = OverlayPosition::TopRight,
                       const QPointF& offset = {});

    QGraphicsScene* scene_{nullptr};
    QGraphicsItemGroup* contentRoot_{nullptr};
    QGraphicsPixmapItem* pixmapItem_{nullptr};
    /// Original image: pixel values, color picking and exports always read this one.
    QImage lastDisplayedImage_;

    /// Prepares the image drawn on screen (brightness, contrast, auto-contrast).
    display::DisplayAdjuster displayAdjuster_;

    ViewConfig viewConfig_{};

    /// Clips the contour items to the image.
    QGraphicsRectItem* contourClipItem_{nullptr};

    /// Outline drawn under (wide) and over (narrow) to be visible on any background.
    QGraphicsRectItem* shapeClipItem_{nullptr};
    QGraphicsPathItem* shapeOutlineItem_{nullptr};
    QGraphicsPathItem* shapeItem_{nullptr};

    /// One graphics item per layer (created on demand, never destroyed).
    QVector<ContourPointsItem*> layerItems_;

    /// Color requested for each layer.
    QVector<QColor> layerColors_;

    /// Visibility requested for each layer.
    QVector<bool> layerVisible_;

    OverlayTextItem* infoOverlay_{nullptr};

    OverlayTextItem* cursorOverlayItem_{nullptr};
    HudOverlayController* cursorOverlayController_{nullptr};

    OverlayTextItem* notificationOverlayItem_{nullptr};
    HudOverlayController* notificationOverlayController_{nullptr};

    OverlayTextItem* cornerOverlayItem_{nullptr};
    HudOverlayController* cornerOverlayController_{nullptr};

    MiniMapWidget* miniMap_{nullptr};
    QImage thumbnail_;

    ImageViewerInteraction* interaction_{nullptr};
    ImageViewerListener* listener_{nullptr};

    // --- Throttling ---
    FrameThrottle* throttle_{nullptr};

    bool autoFitEnabled_{true};

    // --- Zoom / Pan ---
    const double minZoom_{0.1};
    const double maxZoom_{100.0};

    QGraphicsBlurEffect* blur_{nullptr};
    bool layersDimmed_{false};

    bool dragHighlight_{false};

    bool previousAutoFitEnabled_{true};
    QTransform previousTransform_;
    QPointF previousSceneCenter_;
    int previousHScroll_{0};
    int previousVScroll_{0};
    Qt::ScrollBarPolicy previousHScrollPolicy_{Qt::ScrollBarAsNeeded};
    Qt::ScrollBarPolicy previousVScrollPolicy_{Qt::ScrollBarAsNeeded};

    QBrush previousBackgroundBrush_;

    QTimer inactivityTimer_;
    bool isFullscreen_{false};
    bool isUserActive_{false};
};

} // namespace fluvel
