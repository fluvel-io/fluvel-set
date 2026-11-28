// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"

#include <QWidget>

#include <array>
#include <atomic>
#include <memory>
#include <optional>
#include <thread>

class QRadioButton;

namespace fluvel
{

class SliceCanvas;

/**
 * @brief Maximum intensity projection (MIP) of a volume that can be turned with the mouse.
 *
 * Dragging with the left button turns the volume (around the vertical axis and the horizontal
 * axis of the screen); the right button adjusts the contrast, as in the slice views. Three
 * radio buttons put the volume back in the axial, coronal or sagittal view (the chosen one is
 * remembered between two runs, coronal the first time). A small compass shows where the
 * patient is.
 *
 * The images are computed in a worker thread, so the window stays responsive. While the volume
 * is turned, a fast and coarse image is computed (from a reduced copy of a large volume); the
 * full image replaces it when the mouse is released. A new movement cancels the image in
 * progress, except a fast image, which is left to finish (the next one is then computed for the
 * latest direction): otherwise nothing would ever be shown if the mouse moves faster than the
 * images are computed.
 */
class VolumeProjectionView final : public QWidget
{
    Q_OBJECT

public:
    explicit VolumeProjectionView(QWidget* parent = nullptr);
    ~VolumeProjectionView() override;

    VolumeProjectionView(const VolumeProjectionView&) = delete;
    VolumeProjectionView& operator=(const VolumeProjectionView&) = delete;

    /// Gives the view the volume to display (shared, not copied). The direction is kept.
    void setVolume(std::shared_ptr<const AnyVolume> volume);

    /// Sets the range of voxel values shown from black to white.
    void setWindow(const fluvel_ip::VoxelWindow& window);

    /// Puts the volume back in the axial, coronal or sagittal view.
    void setView(fluvel_ip::VolumeAxis axis);

    /// Direction of the view.
    fluvel_ip::ProjectionCamera camera() const;

    /// Turns the volume to the given direction, with the full quality image at the end.
    void setCamera(const fluvel_ip::ProjectionCamera& camera);

    /// True while an image is being computed (for the tests).
    bool isBusy() const;

signals:
    /// Emitted while the right button is dragged on the image, with the movement in pixels.
    void windowDragged(int dx, int dy);

    /// Emitted when an image has been computed and displayed. @p preview is true for the fast
    /// and coarse image.
    void imageShown(bool preview);

private:
    /// @param finalImage Also computes the full quality image after the fast one.
    void requestImage(bool finalImage);

    /// Stops the image in progress and waits for its thread.
    void stopWorker();

    /// Result of the worker thread (runs in the thread of the widget).
    void showResult(quint64 generation, fluvel_ip::VoxelProjection projection, bool preview,
                    bool last, std::shared_ptr<const AnyVolume> reduced);

    void updateCanvas();
    void updateButtons(std::optional<fluvel_ip::VolumeAxis> checked);

    fluvel_ip::ProjectionCamera camera_;
    fluvel_ip::VoxelWindow window_;
    std::shared_ptr<const AnyVolume> volume_;

    /// Light copy of a large volume for the fast images (built by the worker, on demand).
    std::shared_ptr<const AnyVolume> reduced_;

    /// Last image computed, kept so that the window can change without a new computation.
    fluvel_ip::VoxelProjection projection_;

    std::thread worker_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    quint64 generation_{0};
    bool busy_{false};

    /// True while the worker computes only a fast image (it is then left to finish).
    bool previewOnly_{false};

    /// A new fast image is wanted as soon as the one in progress is done.
    bool previewPending_{false};

    SliceCanvas* canvas_{nullptr};
    std::array<QRadioButton*, 3> buttons_{};
};

} // namespace fluvel
