// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QThread>

#ifndef Q_MOC_RUN

#include "any_volume.hpp"
#include "application_settings_types.hpp"
#include "volume_geometry.hpp"

#include <memory>
#include <optional>

#endif

namespace fluvel
{

/**
 * @brief Computes, in its own thread, the preview of the preprocessing of a volume.
 *
 * The preview is an axial slice, before and after the preprocessing cascade (downscale, noise,
 * filters). Only the slab of slices that the slice depends on is processed (the slice plus the
 * reach of the filter), not the whole volume, so the preview stays fast on a big volume. The
 * slice is the same as the one of the whole volume, except for the random part of the noises.
 *
 * Only the latest request is run: a request that arrives while another one is computed
 * replaces the pending one.
 */
class VolumePreviewWorker : public QObject
{
    Q_OBJECT

public:
    VolumePreviewWorker();

    /// Stops the thread. Waits for the computation in progress, if any.
    ~VolumePreviewWorker() override;

    VolumePreviewWorker(const VolumePreviewWorker&) = delete;
    VolumePreviewWorker& operator=(const VolumePreviewWorker&) = delete;

    /**
     * @brief Asks for a preview.
     *
     * @param id Identifier of the request, given back with the result.
     * @param volume Source volume.
     * @param orientation How the volume lies relative to the patient, for the display of the
     *                    slices.
     * @param slice Index of the axial slice to show.
     * @param config Settings of the volume session (the preprocessing is used).
     */
    void submit(quint64 id, std::shared_ptr<const AnyVolume> volume,
                const VolumeOrientation& orientation, int slice, const VolumeComputeConfig& config);

signals:
    /**
     * @brief A preview is ready.
     *
     * @param id Identifier of the request.
     * @param source The slice of the source volume.
     * @param processed The same slice after the preprocessing (its size is the one of the
     *                  downscaled volume).
     * @param elapsedSec Time of the preprocessing, in seconds.
     */
    void previewReady(quint64 id, const QImage& source, const QImage& processed, double elapsedSec);

private:
    struct Request
    {
        quint64 id{0};
        std::shared_ptr<const AnyVolume> volume;
        VolumeOrientation orientation;
        int slice{0};
        VolumeComputeConfig config;
    };

    /// Runs the latest pending request (worker thread).
    void run();

    QThread thread_;
    QMutex mutex_;
    std::optional<Request> pending_;
};

} // namespace fluvel
