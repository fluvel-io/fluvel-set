// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include <QWidget>

class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QSpinBox;

namespace fluvel
{

/**
 * @brief Widget for configuring the preprocessing of a volume.
 *
 * The preprocessing is a cascade run before the segmentation, in this order: downscale, then
 * the noises (Gaussian, impulsive, speckle, Rician), then the filters (anisotropic diffusion, then
 * Gaussian smoothing). Each step can be enabled independently. The noises are meant to test the
 * robustness of the segmentation.
 *
 * @note The configuration is modified by reference and must remain valid for the lifetime of
 *       the widget.
 */
class VolumePreprocessWidget : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief Constructs the widget.
     *
     * @param config Configuration object to edit (by reference).
     * @param parent Optional parent widget.
     */
    explicit VolumePreprocessWidget(VolumeComputeConfig& config, QWidget* parent = nullptr);

    /// Applies the current UI values to the configuration.
    void accept();

    /// Restores UI values from the current configuration.
    void reject();

signals:
    /// Emitted when the user changes a setting of the preprocessing.
    void configChanged();

private:
    /// Creates a checkable group with a single value (a noise, a filter).
    QGroupBox* createValueGroup(const QString& title, const QString& toolTip, const QString& label,
                                QDoubleSpinBox*& spin, double minimum, double maximum, double step,
                                int decimals, const QString& suffix);

    VolumeComputeConfig& config_;

    QGroupBox* downscaleGb_{nullptr};
    QComboBox* downscaleFactorCb_{nullptr};

    QGroupBox* gaussianGb_{nullptr};
    QDoubleSpinBox* gaussianSigmaSpin_{nullptr};

    QGroupBox* saltGb_{nullptr};
    QDoubleSpinBox* saltProbabilitySpin_{nullptr};

    QGroupBox* speckleGb_{nullptr};
    QDoubleSpinBox* speckleStdSpin_{nullptr};

    QGroupBox* ricianGb_{nullptr};
    QDoubleSpinBox* ricianSigmaSpin_{nullptr};

    QGroupBox* medianGb_{nullptr};
    QSpinBox* medianRadiusSpin_{nullptr};

    QGroupBox* anisoGb_{nullptr};
    QSpinBox* anisoIterationsSpin_{nullptr};
    QDoubleSpinBox* anisoKappaSpin_{nullptr};

    QGroupBox* gaussianFilterGb_{nullptr};
    QDoubleSpinBox* gaussianFilterSigmaSpin_{nullptr};
};

} // namespace fluvel
