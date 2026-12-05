// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include <QWidget>

#include <array>

class QComboBox;
class QPushButton;
class QGroupBox;
class QSpinBox;

namespace fluvel
{

/**
 * @brief Widget for configuring the 3D active contour of a volume.
 *
 * Same principle and same layout as AlgoSettingsWidget (the 2D version), with what a volume
 * needs: the 3D connectivities (6, 18 and 26 neighbors) and the gray speed model, so no color
 * space.
 *
 * @note The configuration is modified by reference and must remain valid for the lifetime of
 *       the widget.
 */
class VolumeAlgoSettingsWidget : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief Constructs the widget.
     *
     * @param config Configuration object to edit (by reference).
     * @param parent Optional parent widget.
     */
    explicit VolumeAlgoSettingsWidget(VolumeComputeConfig& config, QWidget* parent = nullptr);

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
    VolumeComputeConfig& config_;

    QComboBox* connectivityCb_{nullptr};

    QSpinBox* naSpin_{nullptr};
    QSpinBox* lambdaOutSpin_{nullptr};
    QSpinBox* lambdaInSpin_{nullptr};

    QGroupBox* internalSpeedGroupbox_{nullptr};
    QSpinBox* nsSpin_{nullptr};
    QSpinBox* diskRadiusSpin_{nullptr};

    QGroupBox* startGroupbox_{nullptr};
    std::array<QSpinBox*, 3> centerSpins_{};
    QSpinBox* startSizeSpin_{nullptr};

    /// The loaded volume and the point of the slice views, in its voxels (empty: unknown).
    std::array<int, 3> volumeExtents_{0, 0, 0};
    std::array<int, 3> cursor_{-1, -1, -1};

    /// Puts the center in the middle of the volume.
    void centerOnVolume();
};

} // namespace fluvel
