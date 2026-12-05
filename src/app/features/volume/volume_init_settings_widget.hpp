// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include <QWidget>

#include <array>

class QGroupBox;
class QSpinBox;

namespace fluvel
{

/**
 * @brief Widget for configuring the surface that the segmentation of a volume starts from.
 *
 * By default, an ellipsoid that fills the volume. With the custom start, the user places the
 * center of the ellipsoid (by hand, with the point of the slice views, or in the middle of the
 * volume) and gives its size.
 *
 * @note The configuration is modified by reference and must remain valid for the lifetime of
 *       the widget.
 */
class VolumeInitSettingsWidget : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief Constructs the widget.
     *
     * @param config Configuration object to edit (by reference).
     * @param parent Optional parent widget.
     */
    explicit VolumeInitSettingsWidget(VolumeComputeConfig& config, QWidget* parent = nullptr);

    /**
     * @brief Gives what the custom start needs to know about the volume.
     *
     * @param extents Size of the loaded volume, in voxels (the range of the center).
     * @param cursor Point that the slice views show, in voxels of the loaded volume.
     */
    void setVolumeContext(const std::array<int, 3>& extents, const std::array<int, 3>& cursor);

    /// Applies the current UI values to the configuration.
    void accept();

    /// Restores UI values from the current configuration.
    void reject();

private:
    /// Puts the center in the middle of the volume.
    void centerOnVolume();

    VolumeComputeConfig& config_;

    QGroupBox* startGroupbox_{nullptr};
    std::array<QSpinBox*, 3> centerSpins_{};
    QSpinBox* startSizeSpin_{nullptr};

    /// The loaded volume and the point of the slice views, in its voxels (empty: unknown).
    std::array<int, 3> volumeExtents_{0, 0, 0};
    std::array<int, 3> cursor_{-1, -1, -1};
};

} // namespace fluvel
