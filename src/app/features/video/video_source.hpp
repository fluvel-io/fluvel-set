// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "video_types.hpp"

#include <QObject>
#include <QString>

class QVideoSink;

namespace fluvel
{

/**
 * @brief Common interface of the sources that feed frames to the video controller.
 *
 * A source (camera, media file or stream...) is started with its configuration, delivers its frames
 * to the video sink it is given, and reports what happens to it through signals. The controller
 * only relies on this interface: it does not know the kind of source it drives.
 *
 * Sources are owned by the controller, which starts and stops them. Only one source is active at a
 * time.
 */
class VideoSource : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    /// Kind of source.
    [[nodiscard]] virtual SourceType type() const = 0;

    /**
     * @brief Starts the source with the given configuration.
     *
     * Starting is asynchronous: the first frame, or an error, comes later.
     *
     * @param config Configuration; only the part matching type() is used.
     *
     * @return true if the start was initiated, false otherwise (see startFailureMessage()).
     */
    virtual bool start(const SourceConfig& config) = 0;

    /// Stops the source. Has no effect if it is not active.
    virtual void stop() = 0;

    /// Whether the source is started (it may not have produced a frame yet).
    [[nodiscard]] virtual bool isActive() const noexcept = 0;

    /// Description of the started source, or an empty SourceInfo when it is not active.
    [[nodiscard]] virtual SourceInfo info() const = 0;

    /**
     * @brief Sets the video sink receiving the frames of the source.
     *
     * The sink is not owned by the source.
     */
    virtual void setVideoSink(QVideoSink* sink) = 0;

    /// Called by the controller when the stream of the source is established.
    virtual void onStreamingStarted()
    {
    }

    /// Message reported to the user when start() failed, or an empty string to report nothing.
    [[nodiscard]] virtual QString startFailureMessage() const
    {
        return {};
    }

signals:
    /// The backend reported an error.
    void errorOccurred(const QString& errorString);

    /// The source ended by itself (end of media, camera unplugged): it has to be stopped.
    void ended();

    /// No frame is expected for a while (pause, seek): this is not a lost stream.
    void frameFlowInterrupted();

    /// Frames are expected again (resume, or seek while playing): the stream has to
    /// become stable again, as at startup.
    void frameFlowResumed();
};

} // namespace fluvel
