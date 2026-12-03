// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "video_types.hpp"

#include <QIcon>
#include <QObject>
#include <QString>

class QWidget;

namespace fluvel
{

/**
 * @brief Part of the video window that is specific to one kind of video source.
 *
 * The video window owns what all the sources share (viewer, controller, capture, fullscreen) and
 * asks the panel of the selected source for the rest: its configuration widget, whether it can
 * start, its configuration, and the reactions to the life of the stream.
 *
 * Only one source is active at a time.
 */
class VideoSourcePanel : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    /// Kind of source handled by the panel.
    [[nodiscard]] virtual SourceType type() const = 0;

    /// Text of the entry of the source selector.
    [[nodiscard]] virtual QString label() const = 0;

    /// Icon of the entry of the source selector.
    [[nodiscard]] virtual QIcon icon() const = 0;

    /// Widget that configures the source (page of the configuration stack).
    [[nodiscard]] virtual QWidget* configWidget() = 0;

    /// Controls shown under the viewer for this source (timeline, volume...), or nullptr.
    [[nodiscard]] virtual QWidget* controlsWidget()
    {
        return nullptr;
    }

    /// Controls of the source shown in the fullscreen bar, or nullptr for the slots it does not
    /// use.
    struct FullscreenControls
    {
        QWidget* beforeStart{nullptr}; ///< Top row, on the left of the start/stop button.
        QWidget* afterStart{nullptr};  ///< Top row, on the right of the start/stop button.
        QWidget* bottom{nullptr};      ///< Bottom row, below the top row.
    };

    /// The widgets this panel adds to the fullscreen bar; the bar takes their ownership.
    [[nodiscard]] virtual FullscreenControls fullscreenControls()
    {
        return {};
    }

    /// Shows or hides the controls of the panel, and refreshes them; \p active is true while this
    /// source is the one selected or streaming.
    virtual void updateControls(bool active)
    {
        Q_UNUSED(active);
    }

    /// True while a popup of the panel is open: the fullscreen bar must then stay visible.
    [[nodiscard]] virtual bool hasOpenPopup() const
    {
        return false;
    }

    /// True when the current selection is enough to start the source.
    [[nodiscard]] virtual bool canStart() const = 0;

    /// Configuration selected by the user.
    [[nodiscard]] virtual SourceConfig config() const = 0;

    /// Name of the source for the window title (without the streaming details).
    [[nodiscard]] virtual QString title(const StreamingInfo& info) const = 0;

    /// Message of the status bar when the source has started.
    [[nodiscard]] virtual QString startedMessage(const StreamingInfo& info) const = 0;

    /// Frame rate announced by the source itself, when the stream does not report one (0 if
    /// unknown).
    [[nodiscard]] virtual double frameRateHint() const
    {
        return 0.0;
    }

    /// Refreshes the widgets of the panel from the state of the controller.
    virtual void refresh()
    {
    }

    /// The source of this panel is about to be started: forgets what is known of the previous run.
    virtual void onSourceStarting()
    {
    }

    /// The source of this panel has started streaming.
    virtual void onStreamingStarted(const StreamingInfo& info)
    {
        Q_UNUSED(info);
    }

    /// The stream has stopped.
    virtual void onStreamingStopped()
    {
    }

    /// Title of the message reporting an error of the source of this panel.
    [[nodiscard]] virtual QString errorTitle() const = 0;

    /// Whether an error of the source has to be reported to the user (some backends repeat them).
    [[nodiscard]] virtual bool shouldReportError(const SourceErrorInfo& errorInfo)
    {
        Q_UNUSED(errorInfo);
        return true;
    }

    /// The source of this panel failed (error, startup timeout or lost stream).
    virtual void onSourceFailed(const SourceInfo& info)
    {
        Q_UNUSED(info);
    }

    /// Saves the persistent settings of the panel.
    virtual void save()
    {
    }

signals:
    /// The selection of the panel changed: the Start and Apply buttons must be refreshed.
    void configChanged();

    /// The user asked to apply the selection to the active source now, if it differs.
    void applyRequested();

    /// The user asked to start this source now (a file was opened or dropped).
    void startRequested();

    /// The information that describes the active source changed: refresh the buttons and the title.
    void infoChanged();

    /// A short message to show on the viewer (volume, seek position, play/pause...).
    void notificationRequested(const QString& message);
};

} // namespace fluvel
