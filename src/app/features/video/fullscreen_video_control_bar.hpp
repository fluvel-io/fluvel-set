// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "styled_tool_button.hpp"
#include "video_source_panel.hpp"

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include <QWidget>

class QEvent;
class QHBoxLayout;

namespace fluvel
{

/**
 * @brief Fullscreen control bar of the video window.
 *
 * Holds the controls shared by every source (start/stop and display options) and hosts the
 * controls that each source provides (device selector, playback, volume...).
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

    /**
     * @brief Brings the layout up to date and resizes the bar to its size hint.
     *
     * The controls of a source are shown or hidden while the bar is hidden, and Qt applies
     * the change to the nested layouts later. Calling this before reading the size gives the
     * size the bar will really have once it is shown.
     */
    void refreshLayout();

signals:
    /**
     * @brief Emitted when the size the bar needs has changed.
     *
     * This happens when a control is shown or hidden, for example when the source changes
     * while the bar is visible.
     */
    void sizeHintChanged();

protected:
    bool event(QEvent* event) override;

private:
    QWidget* background_{nullptr};
    QSize lastSizeHint_;

    StyledToolButton* startStopButton_{nullptr};
    StyledToolButton* mirrorButton_{nullptr};
    StyledToolButton* smoothButton_{nullptr};
    StyledToolButton* overlayButton_{nullptr};

    QHBoxLayout* topLayout_{nullptr};
    QHBoxLayout* bottomLayout_{nullptr};
    int beforeStartCount_{0};
    int afterStartCount_{0};
};

} // namespace fluvel