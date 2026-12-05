// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QThread>
#include <QTimer>

// Plain enums, with no dependency: also read by moc.
#include "processing_worker_types.hpp"

#ifndef Q_MOC_RUN

#include "active_contour.hpp"
#include "application_settings_types.hpp"
#include "contour_diagnostics.hpp"
#include "elapsed_timer.hpp"
#include "image_owner.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>

#endif

namespace fluvel
{

/**
 * @brief Qt worker running image processing and segmentation in its own thread.
 *
 * The worker owns a QThread and lives in it. The public methods can be called
 * from any thread (typically the GUI thread): they only post a command to the
 * worker thread, so they return immediately and never block the interface.
 * Results are sent back through Qt signals, which are queued to the receivers.
 *
 * Execution is a chain of short ticks processed by the worker event loop, so
 * commands (pause, step, restart, ...) are handled between two ticks.
 *
 * - Interactive mode: the worker is paced by the clock. Every ~16 ms (60 FPS)
 *   it runs iterations until kMaxIterationsPerFrame is reached or the compute
 *   budget (kFrameComputeBudgetMs) is used up, then publishes the result, so
 *   the evolution of the contour stays visible even on small images that
 *   would converge in a few milliseconds. With big images, where one iteration
 *   takes longer than the budget, it runs one iteration per frame (as fast as
 *   it can) instead of a fixed batch that makes the display stutter. It never
 *   computes a frame ahead of the consumer: if the previous one has not been
 *   acknowledged (see acknowledgeFrame()), it waits.
 * - Converge mode: the algorithm runs at full speed, without pacing and
 *   without intermediate publications. Only the final result is published.
 *
 * This is a producer/consumer scheme where the worker is the producer: when the
 * consumer is slower, the producer waits (back-pressure) instead of dropping
 * or storing frames.
 *
 * Events that matter to the user (initial contour, pause, single step, end of
 * run) are always published immediately.
 *
 * Responsibilities:
 * - Manage image processing and segmentation lifecycle
 * - Control execution flow (interactive vs converge)
 * - Emit processed images and contour updates
 * - Provide diagnostics and performance measurements
 *
 * @note The preprocessing filters also run in the worker thread. Consecutive
 *       calls to initialize() are coalesced: only the latest request is run.
 *
 * @note The display policy lives in onTick(). A future user option (for
 *       example the maximum number of iterations per frame) would only
 *       change kMaxIterationsPerFrame.
 */
class ImageProcessingWorker : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Construct the worker and start its thread.
     */
    ImageProcessingWorker();

    /**
     * @brief Stop the worker thread and wait for its termination.
     */
    ~ImageProcessingWorker() override;

    ImageProcessingWorker(const ImageProcessingWorker&) = delete;
    ImageProcessingWorker& operator=(const ImageProcessingWorker&) = delete;

    /**
     * @brief Initialize the worker with an input image and configuration.
     *
     * Asynchronous. If several requests are pending, only the latest is run.
     *
     * @param image Input image.
     * @param config Processing configuration.
     */
    quint64 initialize(const QImage& image, const ImageComputeConfig& config);

    /**
     * @brief Restart processing from scratch.
     *
     * Resets internal state and starts execution.
     */
    void restart();

    /**
     * @brief Toggle pause/resume state.
     */
    void togglePause();

    /**
     * @brief Execute a single iteration of the algorithm.
     */
    void step();

    /**
     * @brief Run the algorithm until convergence.
     *
     * Disables intermediate UI updates and emits only the final result.
     */
    void converge();

    /**
     * @brief Ask for the current segmentation (mask and contours).
     *
     * Asynchronous: the answer is sent by resultReady(). The mask and the two
     * contours always come from the same state of the algorithm, so they are
     * consistent with each other.
     */
    void requestResult();

    /**
     * @brief Tell the worker that the last published contour has been consumed.
     *
     * Thread-safe, can be called from any thread. Allows the worker to publish
     * the next interactive frame.
     */
    void acknowledgeFrame() noexcept;

signals:
    /**
     * @brief Emitted when a processed image is available.
     *
     * @param img Processed image.
     * @param generation Value returned by the initialize() call this image
     *        belongs to. An image of an older call, still on its way when a
     *        new one has been requested, must be ignored by the receiver.
     */
    void processedImageReady(const QImage& img, quint64 generation);

    /**
     * @brief Emitted when contour geometry is updated.
     */
    void contourUpdated(const fluvel_ip::Contour& outerContour,
                        const fluvel_ip::Contour& innerContour);

    /**
     * @brief Answer to requestResult().
     *
     * @param mask Segmentation mask (8-bit grayscale, same size as the image
     *        processed by the algorithm): 255 where the level set is negative
     *        (inside region and inner boundary), 0 elsewhere. Null if there is
     *        no segmentation to give.
     * @param outerContour Outer boundary of the same state.
     * @param innerContour Inner boundary of the same state.
     */
    void resultReady(const QImage& mask, const fluvel_ip::Contour& outerContour,
                     const fluvel_ip::Contour& innerContour);

    /**
     * @brief Emitted when the worker state changes.
     */
    void stateChanged(fluvel::WorkerState state);

    /**
     * @brief Emitted when diagnostics are updated.
     */
    void diagnosticsUpdated(fluvel_ip::ContourDiagnostics diag, bool streaming);

private:
    /// Pending initialization request (latest one wins).
    struct InitRequest
    {
        QImage image;
        ImageComputeConfig config;
        quint64 generation{0};
    };

    /// Mask and contours of one state of the algorithm (see resultReady()).
    struct SegmentationResult
    {
        QImage mask;
        fluvel_ip::Contour outerContour;
        fluvel_ip::Contour innerContour;
    };

    using Clock = std::chrono::steady_clock;

    // Command implementations, always executed in the worker thread.
    void initializeImpl();
    void restartImpl();
    void togglePauseImpl();
    void stepImpl();
    void convergeImpl();
    void requestResultImpl();

    /// Builds the result of the current state of the active contour.
    [[nodiscard]] SegmentationResult makeResult() const;

    /// Run a command in the worker thread (queued call: it is executed by the
    /// worker event loop, never in the caller thread).
    template <typename F>
    void post(F&& f);

    /**
     * @brief Schedule the next tick (at most one is pending).
     *
     * With a zero delay the tick is posted to the worker event loop and runs
     * as soon as the loop is free. With a positive delay it is started on
     * tickTimer_ (single shot). Nothing is done if a tick is already pending
     * or if the worker is shutting down.
     */
    void scheduleTick(std::chrono::milliseconds delay = std::chrono::milliseconds{0});

    /**
     * @brief One tick of the execution loop.
     *
     * Ticks are not periodic: each one decides when the next one runs (see
     * scheduleTick()). The chain stops by itself when the worker is no longer
     * Running or when the contour is finished, so nothing is rescheduled.
     *
     * - Converge mode: iterates for kTimeSliceConvergeMs, without publishing,
     *   then yields to the event loop so that pending commands are handled.
     * - Interactive mode: waits for the frame deadline (nextFrameDue_) and for
     *   the acknowledgement of the previous frame (frameInFlight_), then runs
     *   iterations (see kMaxIterationsPerFrame and kFrameComputeBudgetMs) and
     *   publishes one frame.
     */
    void onTick();

    /// Publish diagnostics and contour.
    void publish(bool streaming = false);

    /// Emit current contour data.
    void emitContour();

    /// Update diagnostics structure.
    void updateDiagnostics(bool streaming);

    /// Suspend execution.
    void suspend();

    /// Resume execution.
    void resume();

    /// Start execution.
    void start();

    /// Perform one processing step (wrapper).
    void performStep();

    /**
     * @brief Execute one algorithm step.
     * @return true if the algorithm should continue, false if finished.
     */
    bool stepOnceAlgo();

    /// Apply pre-processing pipeline.
    void applyProcessing();

    /// Initialize the active contour instance.
    void initializeActiveContour();

    /// Finalize current run and prepare next execution.
    void finalizeAndPrepareNextRun();

    /// Finish execution.
    void finish();

    /// Set execution mode.
    void setMode(RunMode mode);

    /// Set worker state and emit signal.
    void setState(WorkerState state);

    /// Reset performance measurement.
    void resetMeasurement();

    // Shared between threads.
    QThread thread_;

    /// Single-shot timer used by scheduleTick() for delayed ticks (lives in the
    /// worker thread).
    QTimer* tickTimer_{nullptr};
    QMutex requestMutex_;
    std::optional<InitRequest> pendingInit_;

    /// True between the publication of a frame and its acknowledgement by the
    /// consumer (see acknowledgeFrame()). Set by the worker, cleared by the
    /// consumer thread.
    std::atomic<bool> frameInFlight_{false};
    std::atomic<bool> shuttingDown_{false};

    // Used by the worker thread only.
    /// Number of initialize() calls made (any thread).
    std::atomic<quint64> initCount_{0};

    /// Generation of the image being processed (worker thread only).
    quint64 generation_{0};

    WorkerState state_{WorkerState::Uninitialized};
    RunMode mode_{RunMode::Interactive};
    std::unique_ptr<fluvel_ip::ActiveContour> activeContour_;

    /// Result of the last finished run. A finished run is followed at once by
    /// the re-initialization of the active contour, so its level set is no
    /// longer the result: the result is kept here until a new run starts.
    std::optional<SegmentationResult> finalResult_;

    QImage image_;
    QImage processedImage_;
    fluvel_ip::ImageOwner processedOwner_;

    /// Time slice of one tick in converge mode. The worker has its own thread,
    /// so a slice only bounds the delay before a pending command (pause,
    /// restart, ...) is handled.
    static constexpr std::chrono::milliseconds kTimeSliceConvergeMs{50};

    /// Delay between two published frames in interactive mode (~60 FPS).
    static constexpr std::chrono::milliseconds kFrameIntervalMs{16};

    /// Maximum number of iterations computed between two published frames in
    /// interactive mode (keeps the evolution readable on small images).
    static constexpr int kMaxIterationsPerFrame{10};

    /// Compute time budget of one frame in interactive mode. At least one
    /// iteration is always computed, so large images get fewer iterations per
    /// frame instead of a stuttering display.
    static constexpr std::chrono::milliseconds kFrameComputeBudgetMs{12};

    /// Delay before checking again if the consumer has acknowledged a frame.
    static constexpr std::chrono::milliseconds kAckPollMs{2};

    /// Safety net: go on if a frame has not been acknowledged after this delay.
    static constexpr std::chrono::milliseconds kAckTimeoutMs{250};

    /// Time of the last publication (used by the acknowledgement timeout).
    Clock::time_point lastPublish_{};

    /// Earliest start time of the next interactive frame.
    Clock::time_point nextFrameDue_{};

    /// True while a tick is pending (posted or on tickTimer_). Worker thread only.
    bool tickScheduled_{false};

    bool initialShown_{false};

    ImageComputeConfig config_{};

    fluvel_ip::ContourDiagnostics diag_;
    /// Time spent computing iterations since the start of the run (waits and
    /// pauses excluded).
    double computeSec_{0.0};
    bool isMeasuring_{false};

    bool processingDirty_{true};
};

} // namespace fluvel
