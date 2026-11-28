// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"

#include <QWidget>

#include <array>
#include <memory>

class QRadioButton;

namespace fluvel
{

class SliceCanvas;

/**
 * @brief Maximum intensity projection (MIP) of a volume, along an axis chosen with radio buttons.
 *
 * The projection of an axis is computed the first time it is shown and kept until the volume
 * changes, so changing the display window or going back to an axis is immediate. The chosen
 * axis is remembered between two runs (coronal the first time).
 */
class VolumeProjectionView final : public QWidget
{
    Q_OBJECT

public:
    explicit VolumeProjectionView(QWidget* parent = nullptr);

    /// Gives the view the volume to display (shared, not copied) and forgets the projections.
    void setVolume(std::shared_ptr<const AnyVolume> volume);

    /// Sets the range of voxel values shown from black to white.
    void setWindow(const fluvel_ip::VoxelWindow& window);

    /// Axis of the projection shown.
    fluvel_ip::VolumeAxis axis() const;

    /// Chooses the axis of the projection.
    void setAxis(fluvel_ip::VolumeAxis axis);

signals:
    /// Emitted while the right button is dragged on the image, with the movement in pixels.
    void windowDragged(int dx, int dy);

private:
    void refresh();

    fluvel_ip::VoxelWindow window_;
    std::shared_ptr<const AnyVolume> volume_;

    /// One projection per axis, empty until it is needed.
    std::array<fluvel_ip::VoxelProjection, 3> projections_;

    SliceCanvas* canvas_{nullptr};
    std::array<QRadioButton*, 3> buttons_{};
};

} // namespace fluvel
