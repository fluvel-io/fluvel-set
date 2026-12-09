// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#include "volume_geometry.hpp"
#endif

#include <QDialog>
#include <QImage>
#include <QTimer>

#include <array>
#include <memory>

class QCloseEvent;
class QDialogButtonBox;
class QGroupBox;
class QLabel;
class QResizeEvent;

namespace fluvel
{

class AnyVolume;
class VolumeAlgoSettingsWidget;
class VolumeInitSettingsWidget;
class VolumePreprocessWidget;
class VolumePreviewWorker;

/**
 * @brief Dialog for configuring the computation settings of the volume session.
 *
 * Two tabs: the preprocessing of the volume (downscale and noise, see VolumePreprocessWidget)
 * and the parameters of the 3D active contour (see VolumeAlgoSettingsWidget). The configuration is
 * applied when the dialog is accepted.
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
     * @param volume Volume used for the preview of the preprocessing (none: no preview).
     * @param orientation How the volume lies relative to the patient, for the preview.
     * @param slice Index of the axial slice shown by the preview.
     * @param cursor Point that the slice views show, in voxels of the volume (for the center of
     *               the custom start).
     * @param parent Optional parent widget.
     */
    explicit VolumeSettingsDialog(const VolumeComputeConfig& config,
                                  std::shared_ptr<const AnyVolume> volume = nullptr,
                                  const VolumeOrientation& orientation = {}, int slice = 0,
                                  const std::array<int, 3>& cursor = {-1, -1, -1},
                                  QWidget* parent = nullptr);

    ~VolumeSettingsDialog() override;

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

    /// Fits the preview images to their labels.
    void resizeEvent(QResizeEvent* event) override;

private:
    /// Restores default configuration values.
    void restoreToDefaults();

    /// Asks the preview worker for the preview of the edited preprocessing.
    void requestPreview();

    /// Receives a preview from the worker.
    void onPreviewReady(quint64 id, const QImage& source, const QImage& processed,
                        double elapsedSec);

    /// Fits the preview images to their labels.
    void updatePreviewImages();

    VolumePreprocessWidget* preprocessWidget_{nullptr};
    VolumeInitSettingsWidget* initWidget_{nullptr};
    VolumeAlgoSettingsWidget* algoWidget_{nullptr};
    QDialogButtonBox* dialogButtons_{nullptr};

    // Preview of the preprocessing: an axial slice before and after.
    QGroupBox* previewGroup_{nullptr};
    QLabel* sourceLabel_{nullptr};
    QLabel* processedLabel_{nullptr};
    QLabel* previewInfoLabel_{nullptr};
    QTimer previewTimer_;
    std::unique_ptr<VolumePreviewWorker> previewWorker_;
    std::shared_ptr<const AnyVolume> volume_;
    VolumeOrientation orientation_;
    int slice_{0};
    quint64 previewId_{0};
    QImage sourceImage_;
    QImage processedImage_;

    VolumeComputeConfig committedConfig_{}; // applied settings
    VolumeComputeConfig editedConfig_{};    // pending changes
};

} // namespace fluvel
