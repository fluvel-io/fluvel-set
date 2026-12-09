// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
#include "recording_types.hpp"
#endif

#include <QIcon>
#include <QWidget>

class QCheckBox;
class QPushButton;

namespace fluvel
{

class AnimatedPushButton;
class MorphButton;
class CaptureController;

/**
 * @brief Displays the capture controls.
 *
 * This widget provides the user interface for snapshot and video recording.
 * It reflects the current streaming and recording state and exposes the
 * corresponding capture actions to the user.
 *
 * All capture operations are delegated to a CaptureController. The widget is
 * responsible only for presenting the controls and reflecting the controller
 * state.
 */
class CaptureControlsWidget : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief Constructs the capture controls widget.
     *
     * @param parent Parent widget.
     */
    explicit CaptureControlsWidget(QWidget* parent = nullptr);

    /**
     * @brief Associates a capture controller with the widget.
     *
     * The widget automatically connects to the controller signals and updates
     * its controls to reflect the current capture state.
     *
     * Passing @c nullptr disconnects the current controller.
     *
     * @param controller Capture controller.
     */
    void setCaptureController(CaptureController* controller);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    /**
     * @brief Shows or hides the automatic recording option.
     *
     * When available, the option is restored from the persistent settings
     * and applied to the capture controller. Each window has its own setting,
     * since the event that starts the recording is not the same.
     *
     * @param available True to show the option.
     * @param settingsKey Key under which the option is saved.
     * @param toolTip Tooltip of the option (a default one if empty).
     */
    void setAutoRecordAvailable(bool available, const QString& settingsKey,
                                const QString& toolTip = QString());

#endif

private slots:

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    /**
     * @brief Starts or stops video recording.
     */
    void onToggleRecording();

    /**
     * @brief Updates the recording controls.
     *
     * @param state Current recorder state.
     */
    void onRecordingStateChanged(fluvel::RecorderState state);

    /**
     * @brief Saves and applies the automatic recording option.
     *
     * @param checked True if automatic recording is enabled.
     */
    void onAutoRecordToggled(bool checked);

#endif

    /**
     * @brief Updates the controls according to the streaming state.
     *
     * @param streaming True if a stream is active.
     */
    void onStreamingChanged(bool streaming);

private:
    /**
     * @brief Updates the snapshot button state.
     */
    void updateSnapshotButton();

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    /**
     * @brief Returns whether video recording is available.
     *
     * @return True if at least one usable video encoder is available.
     */
    bool hasRecordingSupport() const;

    /**
     * @brief Updates the recording button state.
     */
    void updateRecordingButton();

    /**
     * @brief Applies the automatic recording option to the controller.
     */
    void applyAutoRecord();

#endif

    CaptureController* controller_{nullptr};

    AnimatedPushButton* snapshotButton_{nullptr};

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    MorphButton* recordingButton_{nullptr};
    QCheckBox* autoRecordCheck_{nullptr};
    bool autoRecordAvailable_{false};
    QString autoRecordSettingsKey_;

#endif
};

} // namespace fluvel