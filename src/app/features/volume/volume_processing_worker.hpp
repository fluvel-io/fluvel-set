// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QMetaType>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>

// Plain enums, with no dependency: also read by moc.
#include "processing_worker_types.hpp"
#include "volume_contour.hpp"

#ifndef Q_MOC_RUN

#include "active_contour.hpp"
#include "any_volume.hpp"
#include "application_settings_types.hpp"
#include "contour_diagnostics.hpp"
#include "contour_types.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>

#endif

namespace fluvel
{

/// Volume that the algorithm works on, shared with the receivers of the signals.
using ProcessedVolume = std::shared_ptr<const AnyVolume>;

/**
 * @brief Qt worker running the 3D active contour in its own thread.
 *
 * Same principle and same commands as ImageProcessingWorker: the public methods can be called
 * from any thread (typically the GUI thread), they only post a command to the worker thread and
 * return immediately. The results are sent back through Qt signals, queued to the receivers.
 *
 * The contour starts from the default ellipsoid of the volume. Every voxel type of the loaders is
 * supported (8 and 16 bits, signed or not, 32-bit integers and floats).
 *
 * Execution is a chain of short ticks processed by the worker event loop, so commands (pause,
 * step, restart, ...) are handled between two ticks:
 * - Interactive: one frame at most every kFrameIntervalMs, never ahead of the consumer
 *   (see acknowledgeFrame()).
 * - Converge: full speed, nothing is published until the end.
 *
 * As in the image and video sessions, a frame carries the boundaries of the contour (see
 * contourUpdated()), not the level set. The inside of the contour (one byte per voxel, see
 * insideUpdated()) is only sent where it is needed:
 * - each time the contour stops (initial contour, pause, step, end of the run), so that the last
 *   inside received is always the one of the contour shown once it is still;
 * - while it runs, at most every kInsideIntervalMs, and only if someone draws it (see
 *   setInsideWhileRunning()).
 *
 * The inside of the current state can also be asked for at any time (see requestResult()).
 */
class VolumeProcessingWorker : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Construct the worker and start its thread.
     */
    VolumeProcessingWorker();

    /**
     * @brief Stop the worker thread and wait for its termination.
     */
    ~VolumeProcessingWorker() override;

    VolumeProcessingWorker(const VolumeProcessingWorker&) = delete;
    VolumeProcessingWorker& operator=(const VolumeProcessingWorker&) = delete;

    /**
     * @brief Prepare the segmentation of a volume.
     *
     * Asynchronous: the volume is shared with the worker thread and never modified. Only the
     * latest request is run. When it is ready, the worker is in the Ready state and the initial
     * contour is published.
     *
     * @param volume Volume to segment.
     * @param config Computation settings.
     * @return Generation of the request, given back by the signals.
     */
    quint64 initialize(std::shared_ptr<const AnyVolume> volume, const VolumeComputeConfig& config);

    /**
     * @brief Start again from the initial contour, then run interactively.
     */
    void restart();

    /**
     * @brief Pause the execution, or resume it.
     */
    void togglePause();

    /**
     * @brief Advance by one iteration (pauses the execution when it runs).
     */
    void step();

    /**
     * @brief Run until a stopping condition, without publishing intermediate frames.
     */
    void converge();

    /**
     * @brief Abandon the pending request and the run in progress.
     *
     * The worker goes back to the Uninitialized state and releases the volume.
     */
    void cancel();

    /**
     * @brief Tell the worker that the last frame has been shown.
     *
     * In interactive mode, the worker does not compute a new frame before this call (or a
     * timeout), so it never computes ahead of the display.
     */
    void acknowledgeFrame() noexcept;

    /**
     * @brief Whether the inside of the contour is also sent while the contour runs.
     *
     * Thread-safe. It is wanted while a view draws it (the 3D view); otherwise it is only sent
     * when the contour stops, which spares a copy of the whole grid at each frame.
     */
    void setInsideWhileRunning(bool wanted) noexcept;

    /**
     * @brief Ask for the inside of the contour of the current state.
     *
     * Asynchronous: the answer is sent by resultReady(). At the end of a run the contour starts
     * again from the initial one; the inside given is then the one of the end of the run, as in
     * the image session.
     */
    void requestResult();

signals:
    /**
     * @brief The volume that the algorithm works on is ready.
     *
     * It is the volume of the request after the preprocessing (downscale, noise): the same
     * volume when nothing is enabled. Sent before the first level set of the generation.
     */
    void processedVolumeReady(fluvel::ProcessedVolume volume, quint64 generation);

    /// Boundaries of a frame (initial, intermediate or final), for the given generation.
    void contourUpdated(fluvel::VolumeContour contour, quint64 generation);

    /// Inside of the contour of a frame (see the class description), for the given generation.
    void insideUpdated(fluvel::VolumeInside inside, quint64 generation);

    /// Answer to requestResult(): null when there is no segmentation.
    void resultReady(fluvel::VolumeInside inside, quint64 generation);

    /// State of the worker.
    void stateChanged(fluvel::WorkerState state);

    /// Statistics of the run, for the given generation.
    void diagnosticsUpdated(fluvel_ip::ContourDiagnostics diag, bool streaming, quint64 generation);

    /// The request cannot be run (unsupported voxel type, volume too small, ...).
    void initializationFailed(quint64 generation, QString message);

private:
    /// Pending initialization request (latest one wins).
    struct InitRequest
    {
        std::shared_ptr<const AnyVolume> volume;
        VolumeComputeConfig config;
        quint64 generation{0};
    };

    using Clock = std::chrono::steady_clock;

    // Command implementations, always executed in the worker thread.
    void initializeImpl();
    void restartImpl();
    void togglePauseImpl();
    void stepImpl();
    void convergeImpl();
    void cancelImpl();
    void requestResultImpl();

    /// Post a command to the worker thread.
    template <typename F>
    void post(F&& f);

    /// Schedule the next tick (immediately when the delay is zero).
    void scheduleTick(std::chrono::milliseconds delay = std::chrono::milliseconds{0});

    /// Run a slice of work: some iterations, then publication.
    void onTick();

    /**
     * @brief Send the diagnostics, the boundaries and, when it is due, the inside.
     *
     * @param streaming True for a frame of a running contour, false when the contour stops: the
     *        inside is then always sent.
     */
    void publish(bool streaming = false);

    /// The boundaries of the current contour (see VolumeContourData::running).
    VolumeContour makeContour(bool running) const;

    /// The inside of the current contour.
    VolumeInside makeInside() const;

    void suspend();
    void resume();
    void start();

    /// One iteration, then publication (or end of the run).
    void performStep();

    /// One iteration of the algorithm. Returns false when the contour has stopped.
    bool stepOnceAlgo();

    /// Build the contour from the default ellipsoid.
    void initializeActiveContour();

    void finalizeAndPrepareNextRun();

    void setMode(RunMode mode);
    void setState(WorkerState state);
    void resetMeasurement();

    // Shared between threads.
    QThread thread_;

    QTimer* tickTimer_{nullptr};
    QMutex requestMutex_;
    std::optional<InitRequest> pendingInit_;

    /// Size of the volume as loaded, before the preprocessing (the user places the start in it).
    std::array<int, 3> sourceExtents_{0, 0, 0};

    std::atomic<bool> frameInFlight_{false};
    std::atomic<bool> insideWhileRunning_{false};
    std::atomic<bool> shuttingDown_{false};

    /// Stops the preprocessing of the current request (see preprocessVolume()): set by a newer
    /// request, by cancel() and on destruction.
    std::atomic<bool> preprocessCancel_{false};
    std::atomic<quint64> initCount_{0};

    // Used by the worker thread only.
    quint64 generation_{0};

    WorkerState state_{WorkerState::Uninitialized};
    RunMode mode_{RunMode::Interactive};

    std::shared_ptr<const AnyVolume> volume_;
    VolumeComputeConfig config_{};

    std::unique_ptr<fluvel_ip::ActiveContourND<3>> activeContour_;

    /// Duration of a slice of work in Converge mode, which leaves room for the commands.
    static constexpr std::chrono::milliseconds kTimeSliceConvergeMs{50};

    /// Interval between two frames in interactive mode (about 60 frames per second).
    static constexpr std::chrono::milliseconds kFrameIntervalMs{16};

    /// Maximum number of iterations computed for one frame.
    static constexpr int kMaxIterationsPerFrame{10};

    /// Compute time after which no more iteration is started for the current frame.
    static constexpr std::chrono::milliseconds kFrameComputeBudgetMs{12};

    /// Poll interval while the consumer has not acknowledged the last frame.
    static constexpr std::chrono::milliseconds kAckPollMs{2};

    /// Without acknowledgement after this delay, the worker goes on anyway.
    static constexpr std::chrono::milliseconds kAckTimeoutMs{250};

    /// Interval between two insides sent while the contour runs (see setInsideWhileRunning()).
    static constexpr std::chrono::milliseconds kInsideIntervalMs{200};

    Clock::time_point lastPublish_{};
    Clock::time_point lastInsidePublish_{};

    /// The last inside sent, and the one of the end of the last run (see requestResult()).
    VolumeInside publishedInside_;
    VolumeInside finalInside_;
    Clock::time_point nextFrameDue_{};

    bool tickScheduled_{false};

    /// The initial contour has been shown.
    bool initialShown_{false};

    double computeSec_{0.0};
    bool isMeasuring_{false};
};

} // namespace fluvel

Q_DECLARE_METATYPE(fluvel::ProcessedVolume)
