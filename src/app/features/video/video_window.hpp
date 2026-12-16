// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include "recording_types.hpp"
#include "video_shortcut_manager.hpp"
#include "video_types.hpp"

#include <QMainWindow>

#include <QByteArray>
#include <QCamera>
#include <QElapsedTimer>
#include <QIcon>
#include <QImage>
#include <QList>
#include <QMediaPlayer>
#include <QMetaObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUrl>

class QWidget;
class QComboBox;
class QPushButton;
class QLabel;
class QLineEdit;
class QStringListModel;
class QCompleter;
class QSlider;
class QStackedLayout;

class QShowEvent;
class QCloseEvent;

class QGraphicsOpacityEffect;
class QPropertyAnimation;

namespace fluvel
{

struct StreamingInfo;
struct DisplayFrame;
class VideoController;
class CameraSourcePanel;
class MediaSourcePanel;
class VideoSourcePanel;
class VideoSettingsDialog;
class ConfigurationActionsWidget;
class DisplaySettingsWidget;
class ImageViewerWidget;
class TimelineSlider;
class AudioVolumeSlider;
class FullscreenVideoControlBar;
class ResumePromptWidget;
class ClickableLabel;
class AnimatedPushButton;
class PreferencesDialog;
class SnapshotController;

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
class RecordingController;
#endif
class CaptureControlsWidget;

/**
 * @brief Stores a preferred camera format.
 *
 * A format is considered valid if it has a valid resolution
 * and pixel format.
 */
struct SavedFormat
{
    QSize resolution;
    float fps{0.f};
    QVideoFrameFormat::PixelFormat pixelFormat = QVideoFrameFormat::Format_Invalid;

    bool isValid() const
    {
        return resolution.isValid() && pixelFormat != QVideoFrameFormat::Format_Invalid;
    }
};

/**
 * @brief Main window for video source selection, streaming and visualization.
 *
 * This window provides the user interface to:
 * - select a video source (camera, URL or file)
 * - configure camera formats when applicable
 * - start and stop video streaming
 * - display frames in an ImageViewerWidget
 * - configure processing and display settings
 *
 * It coordinates interactions between:
 * - VideoController (video acquisition and streaming)
 * - ImageViewerWidget (display)
 * - settings widgets
 *
 * The class also manages source history, device availability,
 * preferred camera formats and streaming state.
 */
class VideoWindow : public QMainWindow
{
    Q_OBJECT
public:
    /**
     * @brief Constructs the video window.
     */
    explicit VideoWindow(QWidget* parent = nullptr);

signals:

    /**
     * @brief Emitted when the window is shown.
     */
    void videoWindowShown();

    /**
     * @brief Emitted when the window is closed.
     */
    void videoWindowClosed();

protected:
    /**
     * @brief Handles window show events.
     */
    void showEvent(QShowEvent* event) override;

    /**
     * @brief Handles window close events.
     */
    void closeEvent(QCloseEvent* event) override;

private:
    void onDownscaleChanged(const DownscaleParams& downscaleParams);

    void setupWindow();
    void restoreSettings();
    void createUi();
    static QIcon createActiveFormatIcon();
    void setupView();
    void setupController();
    void setupLayout();
    void applyInitialSettings();
    void setupConnections();
    void bindApplicationSettingsToController();
    void bindApplicationSettingsToView();
    void bindUiToApplicationSettings();

    void refreshSourceUi();
    void updateSourceConfigFromUi(int sourceTypeComboIndex);

    bool canStartSource() const;
    void updateActionBar();
    void updateStreamingButton();
    void updateApplyButton();
    void refreshUi();

    // The streaming source, or the selected one when nothing is streaming.
    SourceType activeSourceType() const;

    // The selfie mirror only makes sense for a camera: not for a file or a network stream.
    void updateMirrorAvailability();
    ViewConfig viewForSource(ViewConfig view) const;

    // Starts the source of the given type (restarts the source if one is running).
    void onSourceStartRequested(SourceType type);

    // Source panels: one per source built in this configuration.
    void createSourcePanels();
    void bindSourcePanels();
    VideoSourcePanel* panelFor(SourceType type) const;
    VideoSourcePanel* activePanel() const;
    void setPanelControlsVisible(bool visible);

    void onToggleStreaming();
#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    void onToggleRecording();
#endif
    void onApplySelection();

    bool hasPendingConfiguration() const;

    // Shows the source as stopped: darkened and blurred image, dimmed contours.
    void showPlaceholder(bool show);

    // Forwards the frames of the controller to the viewer while the source is streaming.
    void onDisplayFrameReady(const DisplayFrame& frame);

    void startSource();
    void stopSource();

    void onStreamingStarting();
    void onStreamingStarted(const StreamingInfo& info);
    void onStreamingStopped();

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    void connectFrameToCapture();

    void onRecordingStateChanged(RecorderState state);
#endif

    //
    // Error handling
    //

    // Backend errors
    void onSourceError(const SourceErrorInfo& errorInfo);

    // Application-level errors
    void onStartupTimeout(const SourceInfo& sourceInfo, double timeoutSec);
    void onStreamingLost(const StreamingInfo& streamingInfo, double frameAgeSec);

    //
    // Fullscreen
    //

    void toggleFullscreen();
    void enterFullscreen();
    void leaveFullscreen();

    void positionFullscreenBar();
    void onActivityDetected(const QPoint& pos);
    void onIdle();

    void updateFullscreenBar();

    //
    // Persistent settings
    //

    void loadLastSourceType();
    void saveLastSourceType();

    //
    // Window title
    //

    void updateWindowTitle();
    QString buildSourceTitle() const;
    QString sourceTitle(const StreamingInfo& info) const;
    void appendStreamingInfo(QString& title, const StreamingInfo& info) const;

    bool mirrorAvailable_{true};

    VideoSettingsDialog* videoSettingsDialog_{nullptr};

    QWidget* central_{nullptr};

    QLabel* sourceTypeLabel_{nullptr};
    QComboBox* sourceTypeCombo_{nullptr};
    QWidget* sourceTypeWidget_{nullptr};

    // All the panels, then the typed pointers of the ones that need source-specific wiring
    // (null when the source is not built).
    QList<VideoSourcePanel*> panels_;
    CameraSourcePanel* cameraPanel_{nullptr};

    MediaSourcePanel* mediaPanel_{nullptr};

    QWidget* sourceConfigWidget_{nullptr};
    QStackedLayout* sourceConfigStack_{nullptr};

    ConfigurationActionsWidget* configurationActions_{nullptr};

    QIcon startIcon_;
    QIcon stopIcon_;
    AnimatedPushButton* toggleStreamingButton_{nullptr};

    QPushButton* applyButton_{nullptr};

    SnapshotController* snapshotController_{nullptr};

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    RecordingController* recordingController_{nullptr};
#endif

    /// Background of the snapshot waiting for the segmentation of the algorithm.
    QImage pendingSnapshotImage_;
    CaptureControlsWidget* captureWidget_{nullptr};

    DisplaySettingsWidget* displayBar_{nullptr};

    ImageViewerWidget* imageViewer_{nullptr};
    VideoController* videoController_{nullptr};
    QMetaObject::Connection frameToCaptureConnection_;

    bool restartPending_{false};

    // A startup which lasts can be cancelled: the start button becomes a stop button.
    QTimer startCancelTimer_;
    bool startCancellable_{false};

    // True between the start and the stop of the source: the viewer shows the frames.
    bool framesToView_{false};

    // True while the placeholder is shown (see showPlaceholder()).
    bool placeholderVisible_{false};

    QString downscaleTitleStr_;
    QString sourceTitleStr_;

    SourceConfig sourceConfig_{};

    StreamingInfo streamingInfo_{};
    QWidget* controlBar_{nullptr};

    // Fullscreen

    bool isFullScreen_{false};

    FullscreenVideoControlBar* fullscreenBar_{nullptr};

    /// Question to resume a video, shown over the video in full screen.
    ResumePromptWidget* resumePrompt_{nullptr};
    QGraphicsOpacityEffect* fullscreenOpacity_{nullptr};

    QPropertyAnimation* showAnimation_{nullptr};
    QPropertyAnimation* hideAnimation_{nullptr};

    QIcon startIconLight_;
    QIcon stopIconLight_;

    VideoShortcutManager shortcutManager_;
};

} // namespace fluvel
