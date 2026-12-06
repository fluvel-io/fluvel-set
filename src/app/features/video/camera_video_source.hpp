// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "video_source.hpp"

#include <QCamera>
#include <QCameraDevice>
#include <QCameraFormat>
#include <QList>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QObject>

class QVideoSink;

namespace fluvel
{

/**
 * @brief Manages a camera video source.
 *
 * CameraVideoSource encapsulates the Qt Multimedia camera backend used to
 * configure, start and stop a camera source.
 *
 * The class owns the camera instance and the capture session, while the
 * video sink is supplied by the caller and is not owned by this class.
 *
 * It also tracks the camera devices of the system: it reports when the list
 * changes and when the active camera is unplugged.
 *
 * Backend errors are reported through errorOccurred(). The caller remains
 * responsible for deciding how these errors affect the application state.
 */
class CameraVideoSource final : public VideoSource
{
    Q_OBJECT

public:
    /**
     * @brief Constructs a camera video source.
     *
     * @param parent Optional QObject parent.
     */
    explicit CameraVideoSource(QObject* parent = nullptr);

    /**
     * @brief Destroys the camera video source.
     */
    ~CameraVideoSource() override;

    [[nodiscard]] SourceType type() const override;

    /// Message reported when no camera matches the configuration.
    [[nodiscard]] QString startFailureMessage() const override;

    /**
     * @brief Starts the requested camera.
     *
     * The camera is selected and configured according to the specified
     * configuration. Starting is asynchronous; backend errors are reported
     * through errorOccurred().
     *
     * @param config Source configuration (its camera part is used).
     *
     * @return true if the requested camera was found and the start operation
     *         was initiated, false otherwise.
     */
    bool start(const SourceConfig& config) override;

    /**
     * @brief Stops the active camera.
     *
     * If no camera is currently active, this function has no effect.
     */
    void stop() override;

    /**
     * @brief Sets the video sink receiving frames from the camera.
     *
     * The sink is not owned by CameraVideoSource and must remain valid while
     * it is assigned to the capture session.
     *
     * @param sink Video sink to receive camera frames, or nullptr to detach it.
     */
    void setVideoSink(QVideoSink* sink) override;

    /**
     * @brief Returns information about the active camera.
     *
     * @return Runtime camera information, or an empty SourceInfo if no
     *         camera is currently active.
     */
    [[nodiscard]] SourceInfo info() const override;

    /**
     * @brief Returns whether a camera is currently active.
     *
     * @return true if a camera instance is active, false otherwise.
     */
    [[nodiscard]] bool isActive() const noexcept override;

    /**
     * @brief Returns the camera devices currently available.
     */
    [[nodiscard]] QList<QCameraDevice> videoInputs() const;

signals:
    /**
     * @brief Reports that the camera devices of the system changed.
     *
     * When the active camera is not in the list anymore, ended() is emitted first.
     *
     * @param devices Camera devices now available.
     */
    void devicesChanged(const QList<QCameraDevice>& devices);

private:
    void onVideoInputsChanged();

    /// Forwards the errors of the camera backend.
    void onCameraError(QCamera::Error error, const QString& errorString);

    QMediaDevices mediaDevices_;
    QCamera* camera_{nullptr};
    QMediaCaptureSession captureSession_;
    QVideoSink* videoSink_{nullptr};
};

} // namespace fluvel
