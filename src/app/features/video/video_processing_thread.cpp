// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "region_color_speed_model.hpp"
#include "speed_model.hpp"
#include "video_processing_thread.hpp"

#include "elapsed_timer.hpp"
#include "frame_clock.hpp"
#include "image_adapters.hpp"
#include "qimage_utils.hpp"

namespace fluvel
{

VideoProcessingThread::VideoProcessingThread(QObject* parent)
    : QThread(parent)

{
    // Needed to queue this type across threads.
    qRegisterMetaType<fluvel_ip::Contour>("fluvel_ip::Contour");
}

void VideoProcessingThread::requestResult()
{
    QMutexLocker locker(&frameMutex_);

    resultRequested_ = true;

    condition_.wakeOne();
}

void VideoProcessingThread::submitFrame(const ReceivedFrame& frame)
{
    QMutexLocker locker(&frameMutex_);

    const int next = writeIndex_ ^ 1;

    buffers_[next] = frame;

    writeIndex_ = next;
    hasNewFrame_ = true;

    condition_.wakeOne();
}

void VideoProcessingThread::run()
{
    int readIndex = 0;

    while (running_)
    {
        ReceivedFrame cf;
        bool haveFrame = false;
        bool resultWanted = false;

        {
            QMutexLocker locker(&frameMutex_);

            while (!hasNewFrame_ && !resultRequested_ && running_)
            {
                condition_.wait(&frameMutex_);
            }

            if (!running_)
                break;

            resultWanted = resultRequested_;
            resultRequested_ = false;

            if (hasNewFrame_)
            {
                readIndex = writeIndex_;

                cf = buffers_[readIndex];

                hasNewFrame_ = false;
                haveFrame = true;
            }
        }

        // Before the next frame changes the contour: the state answered is the
        // one of the last frame processed.
        if (resultWanted)
            emitResult();

        if (!haveFrame)
            continue;

        ProcessedFrame df = processFrame(cf.frame);

        df.receiveTimestampNs = cf.receiveTimestampNs;
        df.streamId = cf.streamId;

        emit frameProcessed(df.outerContour.size() + df.innerContour.size());
        emit processedFrameReady(df);
    }
}

QImage VideoProcessingThread::convertFrame(const QVideoFrame& frame) const
{
    QImage img = frame.toImage();

    if (img.isNull())
        return img;

    switch (img.format())
    {
        case QImage::Format_RGB32:
        case QImage::Format_RGB888:
            return img;

        default:
            return img.convertToFormat(QImage::Format_RGB32);
    }
}

QImage VideoProcessingThread::applyDownscale(const QImage& input,
                                                const DownscaleParams& config) const
{
    if (input.isNull())
        return input;

    if (!config.downscaleEnabled)
        return input;

    const int factor = config.downscaleFactor;

    assert(factor == 2 || factor == 4 || factor == 8 || factor == 16);

    return input.scaled(input.width() / factor, input.height() / factor, Qt::IgnoreAspectRatio,
                        Qt::SmoothTransformation);
}

ProcessedFrame VideoProcessingThread::processFrame(const QVideoFrame& frame)
{
    VideoComputeConfig config;
    BackgroundImage background;

    {
        QMutexLocker locker(&configMutex_);
        config = config_;
        background = background_;
        if (configChanged_)
        {
            configChanged_ = false;
            resetRequested_ = true;
        }
    }

    ProcessedFrame df;
    QImage inputImage = convertFrame(frame);

    if (inputImage.isNull())
        return df;

    QImage preprocessed = applyDownscale(inputImage, config.downscale);

    if (preprocessed.isNull())
        return df;

    auto algoImage = imageViewFromQImage(preprocessed);

    const auto& algoConfig = config.contourConfig;

    const auto newSize = preprocessed.size();
    const bool needReset = !activeContour_ || resetRequested_ || newSize != currentSize_;

    // ------------------------------------------------------------
    // 1) Filtering pipeline
    // ------------------------------------------------------------
    if (config.spatialFilteringEnabled)
    {
        spatialFilter_.apply(algoImage);
        algoImage = spatialFilter_.outputView();
    }

    if (config.temporalFilteringEnabled)
    {
        if (needReset)
            temporalSmoother_.reset(algoImage);
        else
            temporalSmoother_.update(algoImage);

        algoImage = temporalSmoother_.outputView();
    }

    // ------------------------------------------------------------
    // 2) Active contour lifecycle
    // ------------------------------------------------------------
    if (needReset)
    {
        activeContour_ = std::make_unique<fluvel_ip::ActiveContour>(
            fluvel_ip::ContourData(algoImage.width(), algoImage.height(), algoConfig.connectivity),
            std::make_unique<fluvel_ip::RegionColorSpeedModel>(algoConfig.regionParams),
            algoConfig.contourParams);

        currentSize_ = newSize;
        resetRequested_ = false;
    }

    // ------------------------------------------------------------
    // 3) Update
    // ------------------------------------------------------------
    if (algoImage.data() && activeContour_)
    {
        activeContour_->update(algoImage);
    }

    fluvel_ip::ElapsedTimer timeSliceBudget;
    timeSliceBudget.start();

    while (!activeContour_->isStopped() && timeSliceBudget.elapsedLessThan(kTimeSliceMs))
    {
        activeContour_->runCycles(1);
    }

    if (background == BackgroundImage::Source)
    {
        df.image = inputImage;
    }
    else if (background == BackgroundImage::Preprocessed)
    {
        if (config.spatialFilteringEnabled || config.temporalFilteringEnabled)
            exportFilteredImage(algoImage, df);
        else
            df.image = preprocessed;
    }

    exportContours(df);

    df.processTimestampNs = FrameClock::nowNs();

    return df;
}

void VideoProcessingThread::exportFilteredImage(const fluvel_ip::ImageView& algoImage,
                                                   ProcessedFrame& displayFrame)
{
    displayFrame.image = toQImageCopy(algoImage);
}

void VideoProcessingThread::emitResult()
{
    if (!activeContour_)
    {
        emit resultReady(QImage(), {}, {});
        return;
    }

    emit resultReady(qimage_utils::maskFromPhi(activeContour_->phi()),
                     activeContour_->exportOuterBoundary(), activeContour_->exportInnerBoundary());
}

void VideoProcessingThread::exportContours(ProcessedFrame& displayFrame)
{
    if (activeContour_)
    {
        displayFrame.outerContour = activeContour_->exportOuterBoundary();
        displayFrame.innerContour = activeContour_->exportInnerBoundary();
    }
}

void VideoProcessingThread::stop()
{
    QMutexLocker locker(&frameMutex_);

    running_ = false;

    condition_.wakeAll();
}

void VideoProcessingThread::setAlgoConfig(const VideoComputeConfig& config)
{
    QMutexLocker locker(&configMutex_);
    config_ = config;
    configChanged_ = true;
}

void VideoProcessingThread::setBackground(BackgroundImage mode)
{
    QMutexLocker locker(&configMutex_);
    background_ = mode;
}

} // namespace fluvel
