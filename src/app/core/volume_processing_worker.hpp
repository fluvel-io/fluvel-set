// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QMetaType>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QThread>

#ifndef Q_MOC_RUN

#include "any_volume.hpp"
#include "application_settings_types.hpp"
#include "contour_diagnostics.hpp"
#include "contour_types.hpp"

#include <atomic>
#include <memory>
#include <optional>

#endif

namespace fluvel
{

/**
 * @brief Final result of a volume segmentation.
 */
struct VolumeSegmentationResult
{
    /// Statistics of the run (steps, stopping status, means, time, boundary size).
    fluvel_ip::ContourDiagnostics diagnostics;

    /// Final level-set function, one value per voxel.
    std::shared_ptr<const fluvel_ip::BasicDiscreteLevelSet<3>> phi;
};

/**
 * @brief Qt worker running the 3D active contour in its own thread.
 *
 * The worker owns a QThread and lives in it. run() only posts a request, so it returns
 * immediately and never blocks the interface. The segmentation runs until a stopping
 * condition is reached, then the final result is sent through a signal (queued to the
 * receivers). No intermediate result is published.
 *
 * The contour starts from the default ellipsoid of the volume. 8-bit and 16-bit voxels
 * (signed or not) are supported.
 *
 * @note Consecutive calls to run() are coalesced: only the latest request is run, and a
 *       run in progress is abandoned as soon as a newer request or cancel() arrives.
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
     * @brief Run the segmentation of a volume.
     *
     * Asynchronous. The volume is shared with the worker thread: it is never modified.
     *
     * @param volume Volume to segment.
     * @param config Computation settings.
     * @return Generation of the request, given back by the result signals.
     */
    quint64 run(std::shared_ptr<const AnyVolume> volume, const VolumeComputeConfig& config);

    /**
     * @brief Abandon the run in progress and the pending request, if any.
     *
     * No result signal is sent for an abandoned request.
     */
    void cancel();

signals:
    /// The run of a request starts.
    void runStarted(quint64 generation);

    /// The run of a request is over.
    void runFinished(quint64 generation, fluvel::VolumeSegmentationResult result);

    /// The request cannot be run (unsupported voxel type, volume too small, ...).
    void runFailed(quint64 generation, QString message);

private:
    struct Request
    {
        std::shared_ptr<const AnyVolume> volume;
        VolumeComputeConfig config;
        quint64 generation{0};
    };

    /// Run the pending request (worker thread).
    void runImpl();

    /// Segment a volume of a supported voxel type (worker thread).
    template <typename View>
    void segment(const View& view, const Request& request);

    /// True when a newer request or a cancellation has made @p generation obsolete.
    bool isObsolete(quint64 generation) const noexcept;

    QThread thread_;

    QMutex requestMutex_;
    std::optional<Request> pending_;

    /// Generation of the latest request (any thread). Incremented by cancel() too.
    std::atomic<quint64> latestGeneration_{0};
};

} // namespace fluvel

Q_DECLARE_METATYPE(fluvel::VolumeSegmentationResult)
