// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "camera_video_source.hpp"
#include "camera_format_utils.hpp"

#include <QMediaDevices>
#include <QVideoSink>

#include <algorithm>

namespace fluvel
{

CameraVideoSource::CameraVideoSource(QObject* parent)
    : VideoSource(parent)
{
    connect(&mediaDevices_, &QMediaDevices::videoInputsChanged, this,
            &CameraVideoSource::onVideoInputsChanged);
}

CameraVideoSource::~CameraVideoSource()
{
    stop();
}

SourceType CameraVideoSource::type() const
{
    return SourceType::Camera;
}

QString CameraVideoSource::startFailureMessage() const
{
    return tr("Camera not found");
}

bool CameraVideoSource::start(const SourceConfig& sourceConfig)
{
    if (camera_)
        return false;

    const CameraConfig& config = sourceConfig.camera;

    const auto cameras = QMediaDevices::videoInputs();

    for (const auto& device : cameras)
    {
        if (device.id() != config.deviceId)
            continue;

        camera_ = new QCamera(device, this);

        if (!config.deviceFormat.isNull())
        {
            const auto formats = device.videoFormats();

            const auto it = std::find_if(formats.begin(), formats.end(),
                                         [&](const QCameraFormat& format)
                                         {
                                             return camera_utils::isSameCameraFormat(
                                                 format, config.deviceFormat);
                                         });

            if (it != formats.end())
                camera_->setCameraFormat(*it);
        }

        captureSession_.setVideoSink(videoSink_);
        captureSession_.setCamera(camera_);

        connect(camera_, &QCamera::errorOccurred, this, &CameraVideoSource::onCameraError);

        camera_->start();

        return true;
    }

    return false;
}

void CameraVideoSource::stop()
{
    if (!camera_)
        return;

    disconnect(camera_, &QCamera::errorOccurred, this, &CameraVideoSource::onCameraError);

    camera_->stop();

    // The video sink stays attached to the capture session: only the camera is
    // replaced from one stream to the next.
    captureSession_.setCamera(nullptr);

    delete camera_;
    camera_ = nullptr;
}

void CameraVideoSource::setVideoSink(QVideoSink* sink)
{
    videoSink_ = sink;
    captureSession_.setVideoSink(sink);
}

SourceInfo CameraVideoSource::info() const
{
    SourceInfo info;

    if (!camera_)
        return info;

    info.type = SourceType::Camera;
    info.camera.deviceId = camera_->cameraDevice().id();
    info.camera.deviceFormat = camera_->cameraFormat();
    info.camera.description = camera_->cameraDevice().description();

    return info;
}

bool CameraVideoSource::isActive() const noexcept
{
    return camera_ != nullptr;
}

QList<QCameraDevice> CameraVideoSource::videoInputs() const
{
    return QMediaDevices::videoInputs();
}

void CameraVideoSource::onCameraError(QCamera::Error error, const QString& errorString)
{
    Q_UNUSED(error);

    emit errorOccurred(errorString);
}

void CameraVideoSource::onVideoInputsChanged()
{
    const auto devices = QMediaDevices::videoInputs();

    if (camera_)
    {
        const QByteArray activeId = camera_->cameraDevice().id();

        const bool stillExists = std::any_of(devices.begin(), devices.end(),
                                             [&](const QCameraDevice& device)
                                             {
                                                 return device.id() == activeId;
                                             });

        if (!stillExists)
        {
            // Told before the stream ends: the error stays displayed once it is stopped.
            emit errorOccurred(tr("The camera was disconnected."));
            emit ended();
        }
    }

    emit devicesChanged(devices);
}

} // namespace fluvel
