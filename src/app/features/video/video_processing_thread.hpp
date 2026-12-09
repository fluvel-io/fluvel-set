// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "active_contour.hpp"
#include "application_settings_types.hpp"
#include "image_view.hpp"
#include "mean_filter_3x3.hpp"
#include "temporal_mean.hpp"
#endif

#include "frame_pipeline.hpp"
#include "video_types.hpp"

#include <QVideoFrame>
#include <QThread>
#include <QMutex>
#include <QWaitCondition>

#include <atomic>
#include <chrono>

namespace fluvel
{

/**
 * @brief Thread for asynchronous video processing and segmentation.
 *
 * VideoProcessingThread executes the video processing pipeline
 * asynchronously on incoming video frames.
 *
 * The processing pipeline includes:
 * - frame reception from the active video source
 * - optional preprocessing (downscaling and filtering)
 * - active contour computation
 * - production of processing-stage results
 *
 * Processed frames are emitted while frame reception continues
 * independently.
 *
 * Internally, the thread maintains the following pipeline:
 *
 * ReceivedFrame → preprocessing → active contour → ProcessedFrame
 *
 * The thread is the consumer of the video source: when it is slower than the
 * source, only the latest received frame is kept and the older ones are
 * dropped, so the latency stays bounded.
 *
 * Thread-safety is ensured through mutexes, condition variables,
 * and atomic synchronization primitives.
 *
 * @note Designed for real-time processing with bounded processing latency.
 */
class VideoProcessingThread : public QThread
{
    Q_OBJECT
public:
    /**
     * @brief Construct the processing thread.
     */
    VideoProcessingThread(QObject* parent);

    /**
     * @brief Submit a new frame for processing.
     *
     * The frame may replace previously unprocessed frames depending on timing.
     *
     * @param frame Frame received from the active video source.
     */
    void submitFrame(const ReceivedFrame& frame);

    /**
     * @brief Stop the processing thread.
     */
    void stop();

    /**
     * @brief Update algorithm configuration.
     */
    void setAlgoConfig(const VideoComputeConfig& config);

    /**
     * @brief Set display mode.
     */
    void setBackground(BackgroundImage mode);

    /**
     * @brief Ask for the current segmentation (mask and contours).
     *
     * Asynchronous and thread-safe. The thread answers between two frames, so
     * it also answers when no frame arrives (paused video). The answer is sent
     * by resultReady().
     */
    void requestResult();

signals:
    /**
     * @brief Answer to requestResult().
     *
     * @param mask Segmentation mask (8-bit, 255 inside, 0 outside), at the size
     *        of the processed (downscaled) frame. Null if there is none.
     * @param outerContour Outer boundary of the same state as the mask.
     * @param innerContour Inner boundary of the same state as the mask.
     */
    void resultReady(const QImage& mask, const fluvel_ip::Contour& outerContour,
                     const fluvel_ip::Contour& innerContour);

    /// Emitted after processing a frame (contour size for diagnostics).
    void frameProcessed(quint64 contourSize);

    /// Emitted when a processed frame is available.
    void processedFrameReady(fluvel::ProcessedFrame frame);

protected:
    /**
     * @brief Main processing loop.
     *
     * Continuously waits for new frames and processes them within a time budget.
     */
    void run() override;

private:
    /**
     * @brief Convert a QVideoFrame to QImage.
     */
    QImage convertFrame(const QVideoFrame& frame) const;

    /**
     * @brief Apply downscaling to input image.
     */
    QImage applyDownscale(const QImage& input, const DownscaleParams& config) const;

    /**
     * @brief Process a single frame through the pipeline.
     */
    ProcessedFrame processFrame(const QVideoFrame& inputFrame);

    /**
     * @brief Export processed image to display frame.
     */
    void exportFilteredImage(const fluvel_ip::ImageView& algoImage, ProcessedFrame& displayFrame);

    /**
     * @brief Emits resultReady() for the current state of the active contour.
     */
    void emitResult();

    /**
     * @brief Export contours to display frame.
     */
    void exportContours(ProcessedFrame& displayFrame);

    /// Maximum processing time slice per iteration.
    static constexpr std::chrono::milliseconds kTimeSliceMs{20};

    /// Current algorithm configuration.
    VideoComputeConfig config_{};

    /// Current display mode.
    BackgroundImage background_{BackgroundImage::Preprocessed};

    /// Mutex protecting frame access.
    QMutex frameMutex_;

    /// Mutex protecting configuration updates.
    QMutex configMutex_;

    /// Condition variable for frame availability.
    QWaitCondition condition_;

    /// Thread running flag (set to false by stop()).
    std::atomic<bool> running_{true};

    /// Flags indicating pending updates.
    bool configChanged_{false};
    bool resetRequested_{false};

    /// Active contour instance.
    std::unique_ptr<fluvel_ip::ActiveContour> activeContour_;

    /// Current frame size.
    QSize currentSize_{0, 0};

    /// Spatial smoothing filter (3x3 mean).
    fluvel_ip::filter::Mean3x3 spatialFilter_;

    /// Temporal smoothing filter.
    fluvel_ip::filter::TemporalMean temporalSmoother_;

    /// Double buffer for received frames.
    ReceivedFrame buffers_[2];

    /// Index of the write buffer.
    int writeIndex_{0};

    /// Indicates if a new frame is available.
    bool hasNewFrame_{false};

    /// Indicates that the segmentation has been asked for (protected by frameMutex_).
    bool resultRequested_{false};
};

} // namespace fluvel
