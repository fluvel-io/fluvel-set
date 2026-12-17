// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_session_model.hpp"
#include "snapshot_controller.hpp"
#include "frame_rendering_utils.hpp"
#include "gallery.hpp"

#include "application_settings.hpp"
#include "time_utils.hpp"
#include "video_controller.hpp"
#include "video_format_utils.hpp"

#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
#include "camera_format_utils.hpp"

#include <QCameraDevice>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMediaDevices>
#include <QSettings>
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
#include "media_format_utils.hpp"
#include "media_video_source.hpp"
#endif

#include <QJSEngine>

namespace fluvel
{

namespace
{
constexpr auto kStreamHistoryKey = "sources/history";
/// Scheme of the addresses given by the file picker of Android.
constexpr auto kContentScheme = "content";
}

VideoSessionModel::VideoSessionModel(bool cameraAllowed, QObject* parent)
    : QObject(parent)
    , controller_(new VideoController(ApplicationSettings::instance().videoSettings(), this))
    , snapshotController_(new SnapshotController(this))
    , cameraAllowed_(cameraAllowed)
{
    downscale_ = ApplicationSettings::instance().videoSettings().compute.downscale;

    streamHistory_ = QSettings().value(kStreamHistoryKey).toStringList();

    connectController();

    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
            &VideoSessionModel::onApplicationStateChanged);

    connect(snapshotController_, &SnapshotController::snapshotSaved, this,
            [this](const QString& fileName)
            {
                gallery::add(fileName, this,
                             [this](bool added)
                             {
                                 if (added)
                                     emit snapshotSaved();
                                 else
                                     setErrorMessage(
                                         tr("Failed to save the image to the gallery."));
                             });
            });

    connect(snapshotController_, &SnapshotController::snapshotError, this,
            &VideoSessionModel::setErrorMessage);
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

    connect(controller_, &VideoController::streamingStarting, this,
            [this]()
            {
                setState(State::Starting);
            });

    connect(controller_, &VideoController::streamingStarted, this,
            [this](const StreamingInfo& info)
            {
                streamingInfo_ = info;
                restarting_ = false;

                // A stream typed by the user is kept once it plays: not a mistyped address.
                // The media has to be what started: a camera keeps the address of the media.
                if (source_ == Source::Media && !typedStream_.isEmpty() &&
                    typedStream_ == mediaUrl_)
                    addToStreamHistory(typedStream_);
                updateFrontCamera();
                setState(State::Streaming);
            });

    connect(controller_, &VideoController::downscaleChanged, this,
            [this](const DownscaleParams& downscale)
            {
                downscale_ = downscale;
            });

    connect(controller_, &VideoController::streamingStopped, this,
            [this]()
            {
                streamingInfo_ = {};
                mediaFrameRate_ = 0.0;
                setPaused(false);
                setTimeline(false, 0);
                setPosition(0);
                setResumeOffer(-1);

                // Another source was asked while streaming: start it now that the previous
                // one is stopped, as the widget video window does.
                if (restarting_)
                {
                    // Restarted once: a startup which fails must not start again.
                    restarting_ = false;
                    controller_->start(sourceConfig());
                    return;
                }

                // The view keeps the last frame, shown veiled behind the buttons.
                setState(State::Stopped);
            });

    connect(controller_, &VideoController::sourceError, this,
            [this](const SourceErrorInfo& info)
            {
                restarting_ = false;
                setErrorMessage(info.errorString);

                if (source_ == Source::Media && info.state != StreamingState::Streaming)
                    emit mediaOpenFailed();
            });

    connect(controller_, &VideoController::startupTimeout, this,
            [this](const SourceInfo&, double timeoutSec)
            {
                restarting_ = false;
                setErrorMessage(
                    tr("No stable stream was obtained within %1 s.").arg(timeoutSec, 0, 'f', 0));

                if (source_ == Source::Media)
                    emit mediaOpenFailed();
            });

    connect(controller_, &VideoController::streamingLost, this,
            [this](const StreamingInfo&, double)
            {
                emit streamLost(tr("The video stream was lost."));
            });

    connect(controller_, &VideoController::textStatsUpdated, this,
            [this](const QString& stats)
            {
                const QString stream = streamText();
                const QString text = stream.isEmpty() ? stats : stream + '\n' + stats;

                if (statsText_ == text)
                    return;

                statsText_ = text;
                emit statsTextChanged();
            });

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    if (auto* media = controller_->source<MediaVideoSource>())
    {
        connect(media, &MediaVideoSource::pausedChanged, this, &VideoSessionModel::setPaused);

        connect(media, &MediaVideoSource::positionChanged, this, &VideoSessionModel::setPosition);

        connect(media, &MediaVideoSource::mediaInfoChanged, this,
                [this](const MediaInfo& info)
                {
                    mediaFrameRate_ = info.frameRate;
                    setTimeline(info.seekable && info.durationMs > 0, info.durationMs);
                });

        connect(media, &MediaVideoSource::resumeAvailable, this,
                &VideoSessionModel::setResumeOffer);

        // What to do when an unfinished media is opened again, as in the widget video window.
        media->setResumeMode(app.mediaResumeMode());

        connect(&app, &ApplicationSettings::mediaResumeModeChanged, media,
                &MediaVideoSource::setResumeMode);
    }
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

    connect(view_, &FrameViewItem::frameDisplayed, controller_, &VideoController::onFrameDisplayed);

    connect(view_, &QObject::destroyed, this,
            [this]()
            {
                view_ = nullptr;
            });
}

// ------------------------------------------------------------
// Snapshot
// ------------------------------------------------------------

void VideoSessionModel::saveSnapshot()
{
    if (!view_)
        return;

    const DisplayFrame frame = view_->displayFrame();
    QImage image = frame.image;

    if (!image.isNull())
        frame_rendering_utils::drawLayers(image, frame.layers);

    // The preferences of the video window, without the mask: there is nothing to set here.
    SnapshotPreferences preferences = ApplicationSettings::instance().snapshotPreferences();
    preferences.directory = gallery::stagingDirectory();
    preferences.saveMask = false;

    snapshotController_->setSnapshotPreferences(preferences);
    snapshotController_->saveSnapshot(image);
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

    const QByteArray currentId = (cameraIndex_ >= 0 && cameraIndex_ < cameraIds_.size())
                                     ? cameraIds_[cameraIndex_]
                                     : QByteArray();

    cameraIds_.clear();
    cameraNames_.clear();
    cameraFront_.clear();

    int defaultIndex = -1;
    const QCameraDevice defaultDevice = QMediaDevices::defaultVideoInput();

    // A phone names its cameras by their position, translated; when it has several on one
    // side (wide angle, telephoto), the next ones are numbered. A camera without position (a
    // webcam) keeps the name given by the system.
    int frontCount = 0;
    int rearCount = 0;

    const QList<QCameraDevice> devices = QMediaDevices::videoInputs();

    for (const QCameraDevice& device : devices)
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
        cameraFront_.push_back(device.position() == QCameraDevice::FrontFace);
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

void VideoSessionModel::returnToCamera()
{
    setSource(Source::Camera);
    startSource(true);
}

void VideoSessionModel::resume()
{
    startSource(true);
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

    typedStream_ = url;
    openMedia(url);
    return true;
}

QStringList VideoSessionModel::streamHistory() const
{
    return streamHistory_;
}

void VideoSessionModel::clearStreamHistory()
{
    if (streamHistory_.isEmpty())
        return;

    streamHistory_.clear();
    saveStreamHistory();
    emit streamHistoryChanged();
}

void VideoSessionModel::addToStreamHistory(const QUrl& url)
{
    // Same key and same size as the widgets interface.
    constexpr int kMaxHistory{20};

    const QString value = url.toString();

    if (!streamHistory_.isEmpty() && streamHistory_.first() == value)
        return;

    streamHistory_.removeAll(value);
    streamHistory_.prepend(value);

    while (streamHistory_.size() > kMaxHistory)
        streamHistory_.removeLast();

    saveStreamHistory();
    emit streamHistoryChanged();
}

void VideoSessionModel::saveStreamHistory() const
{
    QSettings().setValue(kStreamHistoryKey, streamHistory_);
}

QUrl VideoSessionModel::mediaUrl() const
{
    return mediaUrl_;
}

QString VideoSessionModel::mediaName() const
{
    if (mediaUrl_.isLocalFile())
        return mediaUrl_.fileName();

    // The address does not hold the name of the file: Qt asks Android for it.
    if (mediaUrl_.scheme() == kContentScheme)
        return QFileInfo(mediaUrl_.toString()).fileName();

    return mediaUrl_.toDisplayString(QUrl::RemovePassword);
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

        const QList<QCameraDevice> devices = QMediaDevices::videoInputs();

        for (const QCameraDevice& device : devices)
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
    startSource(false);
}

void VideoSessionModel::startSource(bool automatic)
{
    if (!canStart())
        return;

    automaticStart_ = automatic;
    clearError();
    restartOnActive_ = false;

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
    restartOnActive_ = false;
    controller_->stop();
}

void VideoSessionModel::onApplicationStateChanged(Qt::ApplicationState state)
{
    // Not Inactive: the application is then still shown, behind a system panel.
    if (state == Qt::ApplicationSuspended && state_ != State::Stopped)
    {
        // A video with a timeline waits where it is. It stays paused on return.
        if (source_ == Source::Media && state_ == State::Streaming && seekable_)
        {
            if (!paused_)
                togglePause();

            return;
        }

        stop();
        restartOnActive_ = true;
    }
    else if (state == Qt::ApplicationActive && restartOnActive_)
    {
        start();
    }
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

void VideoSessionModel::seek(qint64 positionMs)
{
#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    if (!seekable_)
        return;

    // Choosing a position answers a pending resume offer.
    if (resumeOfferMs_ >= 0)
        declineResume();

    if (auto* media = controller_->source<MediaVideoSource>())
        media->seek(positionMs);
#else
    Q_UNUSED(positionMs)
#endif
}

void VideoSessionModel::acceptResume()
{
#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    if (auto* media = controller_->source<MediaVideoSource>())
        media->acceptResume();
#endif
    setResumeOffer(-1);
}

void VideoSessionModel::declineResume()
{
#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    if (auto* media = controller_->source<MediaVideoSource>())
        media->declineResume();
#endif
    setResumeOffer(-1);
}

QString VideoSessionModel::formatTime(qint64 ms) const
{
    return time_utils::formatDuration(ms);
}

bool VideoSessionModel::seekable() const
{
    return seekable_;
}

qint64 VideoSessionModel::duration() const
{
    return durationMs_;
}

qint64 VideoSessionModel::position() const
{
    return positionMs_;
}

void VideoSessionModel::setTimeline(bool seekable, qint64 durationMs)
{
    if (seekable_ == seekable && durationMs_ == durationMs)
        return;

    seekable_ = seekable;
    durationMs_ = durationMs;
    emit mediaTimelineChanged();
}

void VideoSessionModel::setPosition(qint64 positionMs)
{
    if (positionMs_ == positionMs)
        return;

    positionMs_ = positionMs;
    emit positionChanged();
}

qint64 VideoSessionModel::resumeOffer() const
{
    return resumeOfferMs_;
}

void VideoSessionModel::setResumeOffer(qint64 positionMs)
{
    if (resumeOfferMs_ == positionMs)
        return;

    resumeOfferMs_ = positionMs;
    emit resumeOfferChanged();
}

VideoSessionModel::State VideoSessionModel::state() const
{
    return state_;
}

void VideoSessionModel::updateFrontCamera()
{
    // Taken when the stream starts, not when the camera is chosen: the image of the previous
    // camera must not turn over while it is still shown.
    const bool front = source_ == Source::Camera && cameraFront_.value(cameraIndex_, false);

    if (front == frontCamera_)
        return;

    frontCamera_ = front;
    emit frontCameraChanged();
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

QString VideoSessionModel::streamText() const
{
    const SourceInfo& source = streamingInfo_.source;

    // A camera gives the frame rate of its format when the frames do not.
    const double frameRateHint = source.type == SourceType::Camera
                                     ? source.camera.deviceFormat.maxFrameRate()
                                     : mediaFrameRate_;

    QString text = video_utils::streamFormatText(streamingInfo_, frameRateHint);

    if (!text.isEmpty() && downscale_.downscaleEnabled)
        text += QString(" (/%1)").arg(downscale_.downscaleFactor);

    return text;
}

QString VideoSessionModel::statsText() const
{
    return statsText_;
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
