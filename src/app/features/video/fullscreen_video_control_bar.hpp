// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "styled_tool_button.hpp"
#include "video_source_panel.hpp"

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include <QWidget>

class QLabel;
class QHBoxLayout;

namespace fluvel
{

class TimelineSlider;
class ClickableLabel;
class AudioVolumeController;

/**
 * @brief Fullscreen media control bar.
 *
 * Provides access to the main media playback controls displayed
 * when viewing videos in fullscreen mode.
 *
 * The bar contains playback controls, a timeline slider, time
 * indicators and volume controls.
 */
class FullscreenVideoControlBar : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief Constructs a fullscreen video control bar.
     *
     * @param config Initial display configuration.
     * @param parent Parent widget.
     */
    explicit FullscreenVideoControlBar(const DisplayConfig& config, QWidget* parent = nullptr);

    /**
     * @brief Adds the controls of a source to the bar.
     *
     * The bar takes the ownership of the widgets and keeps them in the order of the calls.
     * Each source decides when its widgets are shown.
     *
     * @param controls Widgets of the source, one per slot of the bar.
     */
    void addSourceControls(const VideoSourcePanel::FullscreenControls& controls);

    /**
     * @brief Returns the stream start/stop button.
     *
     * @return Start/stop button.
     */
    StyledToolButton* startStopButton() const;

    /**
     * @brief Returns the volume controller.
     *
     * @return Volume controller.
     */
    AudioVolumeController* volumeController() const;

    /**
     * @brief Returns the play/pause button.
     *
     * @return Play/pause button.
     */
    StyledToolButton* playPauseButton() const;

    /**
     * @brief Returns the current playback position label.
     *
     * @return Position label.
     */
    QLabel* positionLabel() const;

    /**
     * @brief Returns the playback timeline slider.
     *
     * @return Playback slider.
     */
    TimelineSlider* playbackSlider() const;

    /**
     * @brief Returns the media duration label.
     *
     * @return Duration label.
     */
    ClickableLabel* durationLabel() const;

    /**
     * @brief Returns the mirror mode toggle button.
     *
     * This checkable button enables or disables the selfie mirror effect.
     *
     * @return Pointer to the mirror mode button.
     */
    StyledToolButton* mirrorButton() const;

    /**
     * @brief Returns the smooth display toggle button.
     *
     * This checkable button enables or disables smooth image rendering.
     *
     * @return Pointer to the smooth display button.
     */
    StyledToolButton* smoothButton() const;

    /**
     * @brief Returns the algorithm overlay toggle button.
     *
     * This checkable button controls the visibility of the segmentation overlay.
     *
     * @return Pointer to the overlay button.
     */
    StyledToolButton* overlayButton() const;

private:
    StyledToolButton* startStopButton_{nullptr};
    StyledToolButton* playPauseButton_{nullptr};
    AudioVolumeController* volumeController_{nullptr};

    StyledToolButton* mirrorButton_{nullptr};
    StyledToolButton* smoothButton_{nullptr};
    StyledToolButton* overlayButton_{nullptr};

    TimelineSlider* playbackSlider_{nullptr};

    QLabel* positionLabel_{nullptr};
    ClickableLabel* durationLabel_{nullptr};

    QHBoxLayout* topLayout_{nullptr};
    int beforeStartCount_{0};
};

} // namespace fluvel