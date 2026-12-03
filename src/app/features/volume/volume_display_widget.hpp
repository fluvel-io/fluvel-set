// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include <QWidget>

class QGroupBox;

namespace fluvel
{

class ColorSelectorWidget;

/**
 * @brief Widget for configuring how the segmentation is displayed in the volume window.
 *
 * It offers the same controls as DisplaySettingsWidget that have a meaning for a volume: the
 * image shown behind the contour (the source volume or the downscaled one that the algorithm
 * works on), the color of the outer and of the inner boundary of the contour, and a check box
 * for each of them. The mirror and the overlay of the algorithm are left out.
 *
 * The changes apply at once: displayConfigChanged() is emitted each time one of them is made.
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

signals:
    /// Emitted when the configuration changes, with the whole configuration.
    void displayConfigChanged(const fluvel::DisplayConfig& config);

private:
    DisplayConfig config_;
    QGroupBox* backgroundGroup_{nullptr};
};

} // namespace fluvel
