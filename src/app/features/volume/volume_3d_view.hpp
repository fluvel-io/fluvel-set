// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "application_settings_types.hpp"
#include "contour_types.hpp"

#include <QRhiWidget>
#include <QTimer>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

class QRhi;
class QRhiBuffer;
class QRhiGraphicsPipeline;
class QRhiResourceUpdateBatch;
class QRhiSampler;
class QRhiShaderResourceBindings;
class QRhiTexture;

namespace fluvel
{

/// What a pixel takes from the voxels met along its ray (see Volume3DView::setRenderMode()).
enum class Render3DMode : int
{
    Maximum = 0,     ///< The largest value (maximum intensity projection).
    Depth = 1,       ///< The largest value, the voxels at the back being darkened.
    Local = 2,       ///< The top of the first structure above a threshold.
    Surface = 3,     ///< The first surface above a threshold, lit as a solid.
    Transparent = 4, ///< All the voxels, more or less transparent, composed from the front.
};

/// Colors that the brightness of the image goes through, from black (the bottom of the contrast
/// window) to white (its top). The palettes are relative to the window: they do not depend on the
/// scale of the values (a CT in Hounsfield units, an MRI).
enum class Palette3D : int
{
    Gray = 0, ///< No color.
    Anatomy =
        1,    ///< The tissues in the colors of an anatomy book: CT or MRI, found from the values.
    Fire = 2, ///< Black, red, orange, yellow, white.
    Ice = 3,  ///< Black, blue, cyan, white.
    Spectrum = 4,  ///< Violet, blue, green, yellow, red.
    AnatomyCt = 5, ///< Anatomy for a CT in Hounsfield units: the colors follow the tissues (air,
                   ///< fat, soft tissue, vessels, bone) whatever the contrast window.
    AnatomyMri = 6, ///< Anatomy for an MRI: dark red, rose, pink, ivory over the contrast window.
};

/**
 * @brief 3D view of a volume that can be turned around.
 *
 * The volume is a 3D texture on the graphics card. For each pixel, a fragment shader follows the
 * ray of the (orthographic) camera through the volume and takes the largest value (the modes
 * Maximum, Depth and Local), the first surface above a threshold (Surface) or composes all the
 * voxels from the front with an opacity that grows with their value (Transparent). The view is
 * turned by dragging with the left button, zoomed with the wheel, and reset by a double click. The
 * camera and the orientation of the volume (radiological display) are those of
 * VolumeProjectionView. The displayed range is the one of the contrast control (setWindow()).
 *
 * The volume is sent to the graphics card the first time the view is drawn, so a view that is not
 * visible (a hidden tab) costs nothing.
 */
class Volume3DView final : public QRhiWidget
{
    Q_OBJECT

public:
    explicit Volume3DView(QWidget* parent = nullptr);
    ~Volume3DView() override;

    /// Sets the volume to show (null to show nothing).
    void setVolume(std::shared_ptr<const AnyVolume> volume);

    /// Sets the range of values shown from black to white (it is also the transfer function of
    /// the Transparent mode).
    void setWindow(const fluvel_ip::VoxelWindow& window);

    /**
     * @brief Chooses how the rays are read.
     *
     * @param mode What a pixel takes from its ray.
     * @param percent Strength, from 0 to 100 %. Depth: how much the voxels at the back are
     *                darkened. Local and Surface: the threshold, as a share of the range
     *                shown (see setWindow()). Transparent: the opacity of the voxels. It is
     *                not used by the Maximum mode.
     */
    void setRenderMode(Render3DMode mode, int percent);

    /// Sets the voxel that the three planes of the slice views pass through (the cursor).
    void setPlanePosition(const std::array<int, 3>& position);

    /// Shows or hides the three planes.
    void setPlanesVisible(bool visible);

    /// Sets the colors of the image (the surface of the segmentation keeps its own color).
    void setPalette(Palette3D palette);

    /// Sets the opacity of the surface of the segmentation, from 0 to 100 %.
    void setShellOpacity(int percent);

    /**
     * @brief Gives the segmentation to show (null to remove it).
     *
     * The inside of the level set is a 3D texture, drawn as a lit surface over the MIP. The level
     * sets of a running segmentation come faster than they can be sent to the graphics card: the
     * last one is sent a few times per second, the others are dropped. It may be coarser than the
     * volume (a downscaled segmentation): it covers the same box.
     */
    void setLevelSet(std::shared_ptr<const fluvel_ip::BasicDiscreteLevelSet<3>> phi);

    /// Sets the color of the surface (the one of the outer contour), and whether it is shown.
    void setContourStyle(const ContourStyleConfig& style);

    /// Puts the camera back in the oblique view, the one shown at start by the MIP.
    void resetCamera();

    /// Looks at the volume along one of its axes (axial: from the feet, coronal: from the
    /// front, sagittal: from the left of the screen), as the buttons of the MIP view do.
    void setViewAxis(fluvel_ip::VolumeAxis axis);

    /// Looks at the volume from the oblique direction, without changing the zoom.
    void setObliqueView();

    /// Shows or hides the image of the volume (hidden: the segmentation alone is seen).
    void setImageVisible(bool visible);

    /// Chooses the layer of the surface of the segmentation that is shown when a line of sight
    /// crosses several of them: 0 is the first one met, 1 the second..., -1 the last one, -2 the
    /// one before... (the skin, the skull, the brain of a head).
    void setContourLayer(int layer);

    /// Shows or hides the surface of the segmentation.
    void setContourVisible(bool visible);

signals:
    /// The user turned the volume with the mouse: it no longer lies in a standard direction.
    void cameraTurned();

    /// Emitted by a double click: the window maximizes this view (or restores it).
    void toggleFullscreenRequested();

    /// The volume cannot be shown by this view: the graphics API cannot make it work (no 3D
    /// textures, rendering failed) or the volume is larger than a texture can be.
    void unavailable();

protected:
    void initialize(QRhiCommandBuffer* cb) override;
    void render(QRhiCommandBuffer* cb) override;
    void releaseResources() override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    /// Creates the 3D texture from volume_ and sends the voxels. Returns false if it is not
    /// possible (no volume, 3D textures not supported).
    bool uploadVolume(QRhiResourceUpdateBatch* updates);

    /// Creates the pipeline, once the texture exists.
    void createPipeline();

    /// Makes the texture of the inside of the segmentation (a texel of 0 when there is none) and
    /// sends it. Returns true if the texture is a new one (the bindings must be made again).
    bool uploadLevelSet(QRhiResourceUpdateBatch* updates);

    /// The bindings of the shader resources, with the current textures.
    void setBindings();

    std::shared_ptr<const AnyVolume> volume_;
    fluvel_ip::VoxelWindow window_{0.0, 255.0};
    bool volumeDirty_{false};

    // Values that the texture maps to 0 and 1.
    double lowest_{0.0};
    double highest_{1.0};

    // Direction of the view, the same as the one of the MIP (see VolumeProjectionView).
    fluvel_ip::ProjectionCamera camera_;
    fluvel_ip::VolumeRenderFrame frame_;
    float zoom_{1.f};

    Render3DMode mode_{Render3DMode::Maximum};
    int strengthPercent_{50};
    int shellPercent_{60};
    std::array<int, 3> planePosition_{0, 0, 0};
    bool planesVisible_{true};
    bool imageVisible_{true};
    bool contourVisible_{true};
    int contourLayer_{0};
    Palette3D palette_{Palette3D::Gray};

    /// True if the values look like a CT in Hounsfield units (see uploadVolume()).
    bool looksLikeCt_{false};
    QPoint lastMouse_;

    // Box centered on the origin, half sizes along X, V and D (the longest side is 1).
    float halfExtent_[3]{0.5f, 0.5f, 0.5f};
    int samples_{256};

    std::shared_ptr<const fluvel_ip::BasicDiscreteLevelSet<3>> levelSet_;
    bool levelSetDirty_{false};
    ContourStyleConfig contourStyle_;
    QTimer levelSetTimer_;
    std::array<int, 3> insideSize_{0, 0, 0};

    QRhi* rhi_{nullptr};
    std::unique_ptr<QRhiBuffer> vertexBuffer_;
    std::unique_ptr<QRhiBuffer> uniformBuffer_;
    std::unique_ptr<QRhiTexture> texture_;
    std::unique_ptr<QRhiTexture> insideTexture_;
    std::unique_ptr<QRhiSampler> sampler_;
    std::unique_ptr<QRhiShaderResourceBindings> bindings_;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline_;
    bool vertexUploaded_{false};
};

} // namespace fluvel
