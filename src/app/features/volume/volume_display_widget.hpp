// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#include "volume_geometry.hpp"
#endif

#include <QWidget>

#include <optional>

class QGroupBox;
class QLabel;

namespace fluvel
{

class ColorSelectorWidget;
class OrientationFields;

/**
 * @brief Widget for configuring how the segmentation is displayed in the volume window.
 *
 * It offers the orientation of the volume, which tells toward which side of the patient each axis
 * goes (see OrientationFields), then the same controls as DisplaySettingsWidget that have a
 * meaning for a volume: the image shown behind the contour (the source volume or the downscaled one
 * that the algorithm works on), the color of the outer and of the inner boundary of the contour,
 * and a check box for each of them. The mirror and the overlay of the algorithm are left out.
 *
 * The changes apply at once: displayConfigChanged() or orientationChosen() is emitted each time
 * one of them is made. The orientation is not a setting: it belongs to the volume shown, and the
 * window gives it with setOrientation().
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

    /**
     * @brief Tells where the orientation of the volume comes from.
     *
     * @param fileOrientation The orientation that the file gives, if it gives one: "From the
     *                        file" brings it back.
     * @param remembered True when a choice is remembered for the file or folder.
     */
    void setOrientationSource(const std::optional<VolumeOrientation>& fileOrientation,
                              bool remembered);

signals:
    /// Emitted when the configuration changes, with the whole configuration.
    void displayConfigChanged(const fluvel::DisplayConfig& config);

    /// Emitted when the user changes the orientation of the volume.
    void orientationChosen(const fluvel::VolumeOrientation& orientation);

private:
    DisplayConfig config_;
    QGroupBox* backgroundGroup_{nullptr};
    QGroupBox* orientationGroup_{nullptr};
    OrientationFields* orientationFields_{nullptr};
    QLabel* orientationNote_{nullptr};

    /// True while setOrientation() shows an orientation: it is not a choice of the user.
    bool showingOrientation_{false};
};

} // namespace fluvel
