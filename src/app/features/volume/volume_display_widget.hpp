// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#include "volume_geometry.hpp"
#endif

#include <QWidget>

#include <array>
#include <optional>

class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QPushButton;

namespace fluvel
{

class ColorSelectorWidget;
class OrientationFields;

/**
 * @brief Widget for configuring how the segmentation is displayed in the volume window.
 *
 * It offers the geometry of the volume: its orientation, which tells toward which side of the
 * patient each axis goes (see OrientationFields), and its spacing, the distance between the
 * voxels along each axis. Then the same controls as DisplaySettingsWidget that have a
 * meaning for a volume: the image shown behind the contour (the source volume or the downscaled one
 * that the algorithm works on), the color of the outer and of the inner boundary of the contour,
 * and a check box for each of them. The mirror and the overlay of the algorithm are left out.
 *
 * The changes apply at once: displayConfigChanged(), orientationChosen() or spacingChosen() is
 * emitted each time one of them is made (a spacing when its field is left). The geometry is not a
 * setting: it belongs to the volume shown, and the window gives it with setOrientation() and
 * setSpacing().
 */
class VolumeDisplayWidget : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief Constructs the widget.
     *
     * @param config Initial display configuration.
     * @param parent Optional parent widget.
     */
    explicit VolumeDisplayWidget(const DisplayConfig& config, QWidget* parent = nullptr);

    /**
     * @brief Tells whether the volume is downscaled.
     *
     * The choice of the image is only available then: without downscale, the volume that the
     * algorithm works on is the source volume. The configuration is not changed.
     */
    void setPreprocessingAvailable(bool available);

    /// Shows the orientation of the volume, without emitting orientationChosen().
    void setOrientation(const VolumeOrientation& orientation);

    /// Shows the spacing of the volume, without emitting spacingChosen().
    void setSpacing(const fluvel_ip::VoxelSpacing& spacing);

    /**
     * @brief Tells where the geometry of the volume comes from.
     *
     * @param fileOrientation The orientation that the file gives, if it gives one: "From the
     *                        file" brings it back.
     * @param fileSpacing The spacing that the file gives, if it gives one: a button brings it
     *                    back.
     * @param remembered True when a choice is remembered for the file or folder.
     */
    void setGeometrySource(const std::optional<VolumeOrientation>& fileOrientation,
                           const std::optional<fluvel_ip::VoxelSpacing>& fileSpacing,
                           bool remembered);

signals:
    /// Emitted when the configuration changes, with the whole configuration.
    void displayConfigChanged(const fluvel::DisplayConfig& config);

    /// Emitted when the user changes the orientation of the volume.
    void orientationChosen(const fluvel::VolumeOrientation& orientation);

    /// Emitted when the user changes the spacing of the volume.
    void spacingChosen(const fluvel_ip::VoxelSpacing& spacing);

private:
    DisplayConfig config_;
    QGroupBox* backgroundGroup_{nullptr};
    /// Spacing shown in the fields, as the fields round it.
    [[nodiscard]]
    fluvel_ip::VoxelSpacing shownSpacing() const;

    /// Shows @p spacing in the fields, without applying it.
    void setSpacingFields(const fluvel_ip::VoxelSpacing& spacing);

    /// Emits spacingChosen() when the fields differ from the spacing of the volume.
    void applySpacing();

    /// Tells, in the dimmed line, what the file gives, and the value used when it gives nothing
    /// while this value is in force.
    void updateGeometryNote();

    /// Enables the button of the spacing of the file when the fields differ from it.
    void updateFileSpacingButton();

    QGroupBox* geometryGroup_{nullptr};
    OrientationFields* orientationFields_{nullptr};
    std::array<QDoubleSpinBox*, 3> spacingSpins_{};
    QPushButton* fileSpacingButton_{nullptr};
    QLabel* geometryNote_{nullptr};

    /// The spacing of the volume shown, and the one that the file gives, if any.
    fluvel_ip::VoxelSpacing spacing_;
    std::optional<fluvel_ip::VoxelSpacing> fileSpacing_;

    /// The orientation that the file gives, if any.
    std::optional<VolumeOrientation> fileOrientation_;

    /// True while setOrientation() shows an orientation: it is not a choice of the user.
    bool showingOrientation_{false};
};

} // namespace fluvel
