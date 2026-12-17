// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "image_session_model.hpp"

#include "application_settings.hpp"
#include "snapshot_controller.hpp"
#include "file_utils.hpp"
#include "frame_rendering_utils.hpp"
#include "gallery.hpp"
#include "image_controller.hpp"

#include <QFile>
#include <QImageReader>
#include <QJSEngine>

#include <algorithm>

namespace fluvel
{

namespace
{

/// A photo is reduced to this length of its long side: close to the video streams, the
/// contour stays readable on a small screen.
constexpr int kMaxImageSide{640};

/// There is one set of settings on screen, the video one: the image session gets a copy of
/// what applies to a still image. The settings of the image session, edited in the Qt Widgets
/// interface, are neither read nor written.
ImageSessionSettings fromVideoSettings(const VideoSessionSettings& video)
{
    ImageSessionSettings image;

    image.compute.downscale = video.compute.downscale;

    image.compute.contourConfig = video.compute.contourConfig;
    // A still image has no next frame to recover on: it stops on failure, as in ImageWindow.
    image.compute.contourConfig.contourParams.failureMode =
        ActiveContourConfig{}.contourParams.failureMode;

    // The spatial smoothing of the video is a 3x3 mean filter. The motion-adaptive one has no
    // meaning here.
    image.compute.processing.processingEnabled = video.compute.spatialFilteringEnabled;
    image.compute.processing.meanFilterEnabled = video.compute.spatialFilteringEnabled;
    image.compute.processing.meanKernelSize = 3;

    image.compute.initialPhi = ApplicationSettings::defaultInitialPhi();
    image.display = video.display;

    return image;
}

} // namespace

ImageSessionModel::ImageSessionModel(QObject* parent)
    : QObject(parent)
    , controller_(new ImageController(
          fromVideoSettings(ApplicationSettings::instance().videoSettings()), this))
    , snapshotController_(new SnapshotController(this))
{
    connectController();
}

void ImageSessionModel::setInstance(ImageSessionModel* session)
{
    instance_ = session;
}

ImageSessionModel* ImageSessionModel::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/)
{
    Q_ASSERT_X(instance_, "ImageSessionModel::create", "setInstance() was not called");

    // The application owns the session: the QML engine must not delete it.
    QJSEngine::setObjectOwnership(instance_, QJSEngine::CppOwnership);
    return instance_;
}

void ImageSessionModel::connectController()
{
    const auto& app = ApplicationSettings::instance();

    connect(&app, &ApplicationSettings::videoSettingsChanged, controller_,
            [this](const VideoSessionSettings& video)
            { controller_->onImageSettingsChanged(fromVideoSettings(video)); });
    connect(&app, &ApplicationSettings::videoDisplaySettingsChanged, controller_,
            &ImageController::onImageDisplaySettingsChanged);

    connect(controller_, &ImageController::displayedImageReady, this,
            &ImageSessionModel::showImage);

    connect(
        controller_, &ImageController::contourUpdated, this,
        [this](const QVector<PointLayer>& layers)
        {
            layers_ = layers;

            if (view_)
                view_->setLayers(layers_);
        },
        Qt::QueuedConnection);

    connect(controller_, &ImageController::stateChanged, this,
            [this](WorkerState state)
            {
                state_ = state;
                emit stateChanged();
            });

    connect(controller_, &ImageController::textDiagnosticsUpdated, this,
            [this](const QString& text)
            {
                statsText_ = text;
                emit statsTextChanged();
            });

    connect(controller_, &ImageController::errorOccurred, this,
            &ImageSessionModel::setErrorMessage);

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
            &ImageSessionModel::setErrorMessage);
}

bool ImageSessionModel::ready() const
{
    return state_ != WorkerState::Uninitialized && state_ != WorkerState::Initializing;
}

bool ImageSessionModel::started() const
{
    return state_ == WorkerState::Running || state_ == WorkerState::Suspended ||
           state_ == WorkerState::Finished;
}

bool ImageSessionModel::running() const
{
    return state_ == WorkerState::Running;
}

bool ImageSessionModel::suspended() const
{
    return state_ == WorkerState::Suspended;
}

QString ImageSessionModel::statsText() const
{
    return statsText_;
}

QString ImageSessionModel::errorMessage() const
{
    return errorMessage_;
}

void ImageSessionModel::setView(FrameViewItem* view)
{
    view_ = view;

    if (view_ && !image_.isNull())
    {
        showImage(image_);
        view_->setLayers(layers_);
    }
}

void ImageSessionModel::showImage(const QImage& image)
{
    image_ = image;

    if (!view_)
        return;

    DisplayFrame frame;
    frame.image = image;
    // The contour comes on its own: see contourUpdated.
    frame.keepLayers = true;

    view_->setDisplayFrame(frame);
}

QString ImageSessionModel::imageFileFilter() const
{
    return file_utils::buildImageFilter();
}

bool ImageSessionModel::open(const QUrl& url)
{
    setErrorMessage({});

    if (url.isEmpty())
        return false;

    // Not a path on Android: a content URI, which QFile opens.
    QFile file(url.isLocalFile() ? url.toLocalFile() : url.toString());

    if (!file.open(QIODevice::ReadOnly))
    {
        setErrorMessage(tr("Failed to load image: %1").arg(file.errorString()));
        return false;
    }

    QImageReader reader(&file);

    // A photo is often stored turned, with its orientation beside.
    reader.setAutoTransform(true);

    const QSize size = reader.size();

    if (size.isValid() && std::max(size.width(), size.height()) > kMaxImageSide)
        reader.setScaledSize(size.scaled(kMaxImageSide, kMaxImageSide, Qt::KeepAspectRatio));

    const QImage image = reader.read();

    if (image.isNull())
    {
        setErrorMessage(tr("Failed to load image: %1").arg(reader.errorString()));
        return false;
    }

    controller_->setImage(image, url.fileName());
    emit imageOpened();
    return true;
}

void ImageSessionModel::setErrorMessage(const QString& message)
{
    if (errorMessage_ == message)
        return;

    errorMessage_ = message;
    emit errorMessageChanged();
}

void ImageSessionModel::clearError()
{
    setErrorMessage({});
}

void ImageSessionModel::restart()
{
    controller_->restart();
}

void ImageSessionModel::togglePause()
{
    controller_->togglePause();
}

void ImageSessionModel::step()
{
    controller_->step();
}

void ImageSessionModel::converge()
{
    controller_->converge();
}

void ImageSessionModel::saveSnapshot()
{
    if (!view_)
        return;

    const DisplayFrame frame = view_->displayFrame();
    QImage image = frame.image;

    if (!image.isNull())
        frame_rendering_utils::drawLayers(image, frame.layers);

    // As for the video: without the mask, there is nothing to set here.
    SnapshotPreferences preferences = ApplicationSettings::instance().snapshotPreferences();
    preferences.directory = gallery::stagingDirectory();
    preferences.saveMask = false;

    snapshotController_->setSnapshotPreferences(preferences);
    snapshotController_->saveSnapshot(image);
}

void ImageSessionModel::leave()
{
    if (running())
        controller_->togglePause();
}

} // namespace fluvel
