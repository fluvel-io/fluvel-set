// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_preview_worker.hpp"

#include "elapsed_timer.hpp"
#include "image_adapters.hpp"
#include "volume_drawing.hpp"
#include "volume_preprocess.hpp"
#include "volume_processing.hpp"

#include <QMetaObject>
#include <QMutexLocker>

#include <algorithm>
#include <cmath>

namespace fluvel
{

namespace
{

/// Number of slices of the downscaled volume that the filters reach around a slice: the radius of
/// the median, one per iteration of the diffusion, then the half-width of the Gaussian kernel (see
/// VolumeFilterParams).
int filterReach(const VolumeComputeConfig& config, double sliceSpacing)
{
    int reach = 0;

    if (config.filter.medianEnabled)
        reach += std::clamp(config.filter.medianRadius, 0, fluvel_ip::filter::kMaxMedianRadius);

    if (config.filter.anisoEnabled)
        reach += std::max(config.filter.anisoIterations, 0);

    if (config.filter.gaussianEnabled && sliceSpacing > 0.0)
    {
        const double sigmaSlices = config.filter.gaussianSigma / sliceSpacing;

        if (sigmaSlices >= fluvel_ip::filter::detail::kMinGaussianSigma)
            reach += std::clamp(static_cast<int>(std::ceil(3.0 * sigmaSlices)), 1,
                                fluvel_ip::filter::detail::kMaxGaussianRadius);
    }

    return reach;
}

} // namespace

VolumePreviewWorker::VolumePreviewWorker()
    : QObject(nullptr)
{
    moveToThread(&thread_);
    thread_.start();
}

VolumePreviewWorker::~VolumePreviewWorker()
{
    thread_.quit();
    thread_.wait();
}

void VolumePreviewWorker::submit(quint64 id, std::shared_ptr<const AnyVolume> volume,
                                 const VolumeOrientation& orientation, int slice,
                                 const VolumeComputeConfig& config)
{
    {
        const QMutexLocker lock(&mutex_);
        pending_ = Request{id, std::move(volume), orientation, slice, config};
    }

    QMetaObject::invokeMethod(
        this,
        [this]
        {
            run();
        },
        Qt::QueuedConnection);
}

void VolumePreviewWorker::run()
{
    std::optional<Request> request;

    {
        const QMutexLocker lock(&mutex_);
        request.swap(pending_);
    }

    // Already handled by a previous call: only the latest request is run.
    if (!request)
        return;

    const auto& volume = request->volume;

    if (!volume || volume->isEmpty())
    {
        emit previewReady(request->id, QImage(), QImage(), 0.0);
        return;
    }

    const int depth = volume->depth();
    const int slice = std::clamp(request->slice, 0, depth - 1);

    const auto window = volume->defaultWindow();

    const QImage source = toQImageCopy(volume_drawing::sliceToGray8(
        *volume, request->orientation, fluvel_ip::VolumeAxis::Axial, slice, window));

    const auto& config = request->config;

    const int factor =
        config.downscale.downscaleEnabled ? std::max(config.downscale.downscaleFactor, 1) : 1;

    // The slab: the slice and what the filter reaches around it, in whole blocks of the
    // downscale so that the blocks are the same as those of the whole volume.
    const int reducedDepth = (depth + factor - 1) / factor;
    const int reducedSlice = slice / factor;

    const int reach = filterReach(config, volume->spacing().z * factor);

    const int firstReduced = std::max(reducedSlice - reach, 0);
    const int lastReduced = std::min(reducedSlice + reach, reducedDepth - 1);

    const int firstSlice = firstReduced * factor;
    const int lastSlice = std::min((lastReduced + 1) * factor, depth);

    const auto slab = volume_processing::axialSlab(*volume, firstSlice, lastSlice);

    if (!slab)
    {
        emit previewReady(request->id, source, source, 0.0);
        return;
    }

    fluvel_ip::ElapsedTimer timer;
    timer.start();

    // The strength of the noises comes from the whole volume.
    const auto processed = preprocessVolume(slab, config, volume_processing::noiseRange(*volume));

    const double elapsedSec = timer.elapsedSec();

    const int processedSlice = std::clamp(reducedSlice - firstReduced, 0, processed->depth() - 1);

    // The window of the source volume, so the two images can be compared.
    const QImage result = toQImageCopy(volume_drawing::sliceToGray8(
        *processed, request->orientation, fluvel_ip::VolumeAxis::Axial, processedSlice, window));

    emit previewReady(request->id, source, result, elapsedSec);
}

} // namespace fluvel
