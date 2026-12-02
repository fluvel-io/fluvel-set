// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include <QDialog>

class QCloseEvent;
class QComboBox;
class QDialogButtonBox;
class QGroupBox;

namespace fluvel
{

class VolumeAlgoSettingsWidget;

/**
 * @brief Dialog for configuring the computation settings of the volume session.
 *
 * It holds the downscale of the volume and the parameters of the 3D active contour (see
 * VolumeAlgoSettingsWidget). The configuration is applied when the dialog is accepted.
 *
 * @note Same rules as the other session dialogs: it never reads or writes the application
 *       settings. It receives its configuration once, at construction, and keeps its own
 *       copy. When it is accepted it emits a signal and the owner applies the configuration;
 *       cancelling restores the last accepted configuration.
 */
class VolumeSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    /**
     * @brief Constructs the dialog.
     *
     * @param config Initial volume compute configuration.
     * @param parent Optional parent widget.
     */
    explicit VolumeSettingsDialog(const VolumeComputeConfig& config, QWidget* parent = nullptr);

signals:
    /**
     * @brief Emitted when the configuration is accepted.
     *
     * @param config Updated volume compute configuration.
     */
    void volumeComputeSettingsAccepted(const fluvel::VolumeComputeConfig& config);

protected:
    /// Applies the current UI values and emits the updated configuration.
    void accept() override;

    /// Restores UI values from the last accepted configuration.
    void reject() override;

    /// Saves the geometry of the dialog.
    void closeEvent(QCloseEvent* event) override;

private:
    /// Restores default configuration values.
    void restoreToDefaults();

    /// Initializes the downscale group.
    void setupDownscaleGroup();

    /// Shows the downscale of the edited configuration.
    void updateDownscaleUi();

    QGroupBox* downscaleGb_{nullptr};
    QComboBox* downscaleFactorCb_{nullptr};
    VolumeAlgoSettingsWidget* algoWidget_{nullptr};
    QDialogButtonBox* dialogButtons_{nullptr};

    VolumeComputeConfig committedConfig_{}; // applied settings
    VolumeComputeConfig editedConfig_{};    // pending changes
};

} // namespace fluvel
