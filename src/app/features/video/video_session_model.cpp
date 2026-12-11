// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_session_model.hpp"

#include "application_settings.hpp"
#include "video_controller.hpp"

#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
#include "camera_format_utils.hpp"

#include <QCameraDevice>
#include <QMediaDevices>
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
#include "media_format_utils.hpp"
#include "media_video_source.hpp"
#endif

#include <QJSEngine>

#include <algorithm>

namespace fluvel
{

namespace
{

// Ranges offered by the settings page.
constexpr int kMinIterations = 1;
constexpr int kMaxIterations = 200;
constexpr int kMinDiskRadius = 1;
constexpr int kMaxDiskRadius = 10;

const QList<fluvel_ip::ColorSpaceOption> kColorSpaces{
    fluvel_ip::ColorSpaceOption::RGB, fluvel_ip::ColorSpaceOption::YUV,
    fluvel_ip::ColorSpaceOption::Lab, fluvel_ip::ColorSpaceOption::Luv};

const VideoComputeConfig& compute()
{
    return ApplicationSettings::instance().videoSettings().compute;
}

} // namespace

VideoSessionModel::VideoSessionModel(bool cameraAllowed, QObject* parent)
    : QObject(parent)
    , controller_(new VideoController(ApplicationSettings::instance().videoSettings(), this))
    , cameraAllowed_(cameraAllowed)
{
    connectController();
    refreshCameras();

#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    auto* devices = new QMediaDevices(this);
    connect(devices, &QMediaDevices::videoInputsChanged, this, &VideoSessionModel::refreshCameras);
#endif

    if (!cameraAvailable())
        source_ = Source::Media;
}

VideoSessionModel::~VideoSessionModel()
{
    if (instance_ == this)
        instance_ = nullptr;
}

void VideoSessionModel::setInstance(VideoSessionModel* session)
{
    instance_ = session;
}

VideoSessionModel* VideoSessionModel::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/)
{
    Q_ASSERT_X(instance_, "VideoSessionModel::create", "setInstance() was not called");

    // The application owns the session: the QML engine must not delete it.
    QJSEngine::setObjectOwnership(instance_, QJSEngine::CppOwnership);
    return instance_;
}

void VideoSessionModel::connectController()
{
    auto& app = ApplicationSettings::instance();

    connect(&app, &ApplicationSettings::videoSettingsChanged, controller_,
            &VideoController::onVideoSettingsChanged);

    connect(&app, &ApplicationSettings::videoDisplaySettingsChanged, controller_,
            &VideoController::onVideoDisplaySettingsChanged);

    connect(&app, &ApplicationSettings::videoSettingsChanged, this,
            &VideoSessionModel::settingsChanged);

    connect(controller_, &VideoController::streamingStarting, this,
            [this]() { setState(State::Starting); });

    connect(controller_, &VideoController::streamingStarted, this,
            [this](const StreamingInfo&)
            {
                restarting_ = false;
                setState(State::Streaming);
            });

    connect(controller_, &VideoController::streamingStopped, this,
            [this]()
            {
                setPaused(false);

                // Another source was asked while streaming: start it now that the previous
                // one is stopped, as the widget video window does.
                if (restarting_)
                {
                    controller_->start(sourceConfig());
                    return;
                }

                setState(State::Stopped);

                if (view_)
                    view_->clear();
            });

    connect(controller_, &VideoController::sourceError, this,
            [this](const SourceErrorInfo& info)
            {
                restarting_ = false;
                setErrorMessage(info.errorString);
            });

    connect(controller_, &VideoController::startupTimeout, this,
            [this](const SourceInfo&, double timeoutSec)
            {
                restarting_ = false;
                setErrorMessage(
                    tr("The source did not start within %1 s.").arg(timeoutSec, 0, 'f', 0));
            });

    connect(controller_, &VideoController::streamingLost, this,
            [this](const StreamingInfo&, double)
            { setErrorMessage(tr("The video stream was lost.")); });

    connect(controller_, &VideoController::textStatsUpdated, this,
            [this](const QString& text)
            {
                if (statsText_ == text)
                    return;

                statsText_ = text;
                emit statsTextChanged();
            });

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    if (auto* media = controller_->source<MediaVideoSource>())
        connect(media, &MediaVideoSource::pausedChanged, this, &VideoSessionModel::setPaused);
#endif
}

void VideoSessionModel::setView(FrameViewItem* view)
{
    if (view_ == view)
        return;

    if (view_)
    {
        disconnect(controller_, nullptr, view_, nullptr);
        disconnect(view_, nullptr, controller_, nullptr);
    }

    view_ = view;

    if (!view_)
        return;

    connect(controller_, &VideoController::displayFrameReady, view_,
            &FrameViewItem::setDisplayFrame);

    connect(controller_, &VideoController::layersUpdated, view_, &FrameViewItem::setLayers);

    connect(view_, &FrameViewItem::frameDisplayed, controller_,
            &VideoController::onFrameDisplayed);

    connect(view_, &QObject::destroyed, this, [this]() { view_ = nullptr; });
}

// ------------------------------------------------------------
// Source
// ------------------------------------------------------------

bool VideoSessionModel::cameraAvailable() const
{
#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    return cameraAllowed_;
#else
    return false;
#endif
}

bool VideoSessionModel::mediaAvailable() const
{
#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    return true;
#else
    return false;
#endif
}

VideoSessionModel::Source VideoSessionModel::source() const
{
    return source_;
}

void VideoSessionModel::setSource(Source source)
{
    if (source_ == source)
        return;

    source_ = source;
    emit sourceChanged();
    emit canStartChanged();
}

QStringList VideoSessionModel::cameraNames() const
{
    return cameraNames_;
}

int VideoSessionModel::cameraIndex() const
{
    return cameraIndex_;
}

void VideoSessionModel::setCameraIndex(int index)
{
    if (index < 0 || index >= cameraIds_.size() || index == cameraIndex_)
        return;

    cameraIndex_ = index;
    emit cameraIndexChanged();
    emit canStartChanged();

    // Switching the camera while streaming restarts the stream on the new one.
    if (state_ != State::Stopped && source_ == Source::Camera)
        start();
}

void VideoSessionModel::refreshCameras()
{
#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    if (!cameraAllowed_)
        return;

    const QByteArray currentId =
        (cameraIndex_ >= 0 && cameraIndex_ < cameraIds_.size()) ? cameraIds_[cameraIndex_]
                                                               : QByteArray();

    cameraIds_.clear();
    cameraNames_.clear();

    int defaultIndex = -1;
    const QCameraDevice defaultDevice = QMediaDevices::defaultVideoInput();

    // A phone names its cameras by their position, translated; when it has several on one
    // side (wide angle, telephoto), the next ones are numbered. A camera without position (a
    // webcam) keeps the name given by the system.
    int frontCount = 0;
    int rearCount = 0;

    for (const QCameraDevice& device : QMediaDevices::videoInputs())
    {
        if (device.id() == defaultDevice.id())
            defaultIndex = static_cast<int>(cameraIds_.size());

        QString name;

        switch (device.position())
        {
            case QCameraDevice::FrontFace:
                ++frontCount;
                name = frontCount == 1 ? tr("Front camera") : tr("Front camera %1").arg(frontCount);
                break;

            case QCameraDevice::BackFace:
                ++rearCount;
                name = rearCount == 1 ? tr("Rear camera") : tr("Rear camera %1").arg(rearCount);
                break;

            case QCameraDevice::UnspecifiedPosition:
                name = device.description();
                break;
        }

        cameraIds_.push_back(device.id());
        cameraNames_.push_back(name);
    }

    int index = static_cast<int>(cameraIds_.indexOf(currentId));

    if (index < 0)
        index = defaultIndex >= 0 ? defaultIndex : (cameraIds_.isEmpty() ? -1 : 0);

    cameraIndex_ = index;

    emit camerasChanged();
    emit cameraIndexChanged();
    emit canStartChanged();
#endif
}

QString VideoSessionModel::cameraName() const
{
    return cameraNames_.value(cameraIndex_);
}

void VideoSessionModel::nextCamera()
{
    if (cameraIds_.size() < 2)
        return;

    setCameraIndex((cameraIndex_ + 1) % static_cast<int>(cameraIds_.size()));
}

void VideoSessionModel::useCamera()
{
    setSource(Source::Camera);
    start();
}

void VideoSessionModel::openMedia(const QUrl& url)
{
    if (!url.isValid() || url.isEmpty())
        return;

    setSource(Source::Media);
    setMediaUrl(url);
    start();
}

bool VideoSessionModel::openStream(const QString& text)
{
    const QUrl url = QUrl::fromUserInput(text.trimmed());

    if (!url.isValid() || url.scheme().isEmpty() || url.isLocalFile())
        return false;

    openMedia(url);
    return true;
}

QUrl VideoSessionModel::mediaUrl() const
{
    return mediaUrl_;
}

void VideoSessionModel::setMediaUrl(const QUrl& url)
{
    if (mediaUrl_ == url)
        return;

    mediaUrl_ = url;
    emit mediaUrlChanged();
    emit canStartChanged();
}

bool VideoSessionModel::canStart() const
{
    if (source_ == Source::Camera)
        return cameraAvailable() && cameraIndex_ >= 0;

    return mediaAvailable() && mediaUrl_.isValid() && !mediaUrl_.isEmpty();
}

SourceConfig VideoSessionModel::sourceConfig() const
{
    SourceConfig config;

#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    if (source_ == Source::Camera)
    {
        config.type = SourceType::Camera;
        config.camera.deviceId = cameraIds_.value(cameraIndex_);

        for (const QCameraDevice& device : QMediaDevices::videoInputs())
        {
            if (device.id() != config.camera.deviceId)
                continue;

            const QList<QCameraFormat> formats = device.videoFormats();
            const int best = camera_utils::findBestFormatIndex(formats);

            if (best >= 0)
                config.camera.deviceFormat = formats[best];
        }
    }
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    if (source_ == Source::Media)
    {
        config.type = SourceType::Media;
        config.media.sourceUrl = mediaUrl_;
    }
#endif

    return config;
}

// ------------------------------------------------------------
// Streaming
// ------------------------------------------------------------

void VideoSessionModel::start()
{
    if (!canStart())
        return;

    clearError();

    // A running stream is replaced: it is stopped first, and the new source starts once it
    // is (see streamingStopped). The view keeps its last frame until the new one comes.
    if (state_ != State::Stopped)
    {
        restarting_ = true;
        controller_->stop();
        return;
    }

    controller_->start(sourceConfig());
}

void VideoSessionModel::startAutomatically()
{
#ifdef FLUVEL_PLATFORM_MOBILE
    if (cameraAvailable() && state_ == State::Stopped)
        useCamera();
#endif
}

void VideoSessionModel::stop()
{
    restarting_ = false;
    controller_->stop();
}

void VideoSessionModel::togglePause()
{
#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    if (state_ == State::Stopped || source_ != Source::Media)
        return;

    if (auto* media = controller_->source<MediaVideoSource>())
    {
        if (paused_)
            media->resume();
        else
            media->pause();
    }
#endif
}

VideoSessionModel::State VideoSessionModel::state() const
{
    return state_;
}

void VideoSessionModel::setState(State state)
{
    if (state_ == state)
        return;

    state_ = state;
    emit stateChanged();
}

bool VideoSessionModel::paused() const
{
    return paused_;
}

void VideoSessionModel::setPaused(bool paused)
{
    if (paused_ == paused)
        return;

    paused_ = paused;
    emit pausedChanged();
}

QString VideoSessionModel::errorMessage() const
{
    return errorMessage_;
}

void VideoSessionModel::setErrorMessage(const QString& message)
{
    if (errorMessage_ == message)
        return;

    errorMessage_ = message;
    emit errorMessageChanged();
}

void VideoSessionModel::clearError()
{
    setErrorMessage({});
}

QString VideoSessionModel::statsText() const
{
    return statsText_;
}

// ------------------------------------------------------------
// Settings
// ------------------------------------------------------------

template <typename Edit>
void VideoSessionModel::editCompute(Edit edit)
{
    VideoComputeConfig config = compute();
    edit(config);
    ApplicationSettings::instance().setVideoComputeSettings(config);
}

int VideoSessionModel::na() const
{
    return compute().contourConfig.contourParams.Na;
}

void VideoSessionModel::setNa(int na)
{
    na = std::clamp(na, kMinIterations, kMaxIterations);

    if (na != this->na())
        editCompute([na](VideoComputeConfig& c) { c.contourConfig.contourParams.Na = na; });
}

int VideoSessionModel::ns() const
{
    return compute().contourConfig.contourParams.Ns;
}

void VideoSessionModel::setNs(int ns)
{
    ns = std::clamp(ns, kMinIterations, kMaxIterations);

    if (ns != this->ns())
        editCompute([ns](VideoComputeConfig& c) { c.contourConfig.contourParams.Ns = ns; });
}

bool VideoSessionModel::smoothing() const
{
    return compute().contourConfig.contourParams.cycle2Enabled;
}

void VideoSessionModel::setSmoothing(bool enabled)
{
    if (enabled != smoothing())
        editCompute([enabled](VideoComputeConfig& c)
                    { c.contourConfig.contourParams.cycle2Enabled = enabled; });
}

int VideoSessionModel::diskRadius() const
{
    return compute().contourConfig.contourParams.diskRadius;
}

void VideoSessionModel::setDiskRadius(int radius)
{
    radius = std::clamp(radius, kMinDiskRadius, kMaxDiskRadius);

    if (radius != diskRadius())
        editCompute([radius](VideoComputeConfig& c)
                    { c.contourConfig.contourParams.diskRadius = radius; });
}

int VideoSessionModel::colorSpace() const
{
    return static_cast<int>(kColorSpaces.indexOf(compute().contourConfig.regionParams.colorSpace));
}

void VideoSessionModel::setColorSpace(int index)
{
    if (index < 0 || index >= kColorSpaces.size() || index == colorSpace())
        return;

    const fluvel_ip::ColorSpaceOption space = kColorSpaces[index];
    editCompute([space](VideoComputeConfig& c)
                { c.contourConfig.regionParams.colorSpace = space; });
}

QStringList VideoSessionModel::colorSpaceNames() const
{
    return {QStringLiteral("RGB"), QStringLiteral("YUV"), QStringLiteral("CIE Lab"),
            QStringLiteral("CIE Luv")};
}

QString VideoSessionModel::videoFileFilter() const
{
#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    return media_format_utils::buildVideoFilter();
#else
    return {};
#endif
}

} // namespace fluvel
