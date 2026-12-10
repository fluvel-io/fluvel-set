// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_comparison_controller.hpp"

#include "elapsed_timer.hpp"
#include "run_in_pool.hpp"

#include <QPromise>

#include <algorithm>
#include <cmath>
#include <utility>

namespace fluvel
{

namespace
{

/// The quantile of the Hausdorff distance (HD95).
constexpr double kQuantile = 0.95;

bool nearlyEqual(double a, double b)
{
    return std::abs(a - b) <= 1e-3 * std::max(std::abs(a), std::abs(b));
}

} // namespace

MaskMismatch mismatchOf(const ComparableMask& first, const ComparableMask& second)
{
    if (first.width != second.width || first.height != second.height || first.depth != second.depth)
        return MaskMismatch::Size;

    if (!nearlyEqual(first.spacing.x, second.spacing.x) ||
        !nearlyEqual(first.spacing.y, second.spacing.y) ||
        !nearlyEqual(first.spacing.z, second.spacing.z))
        return MaskMismatch::Spacing;

    if (first.orientation != second.orientation)
        return MaskMismatch::Orientation;

    if (first.origin && second.origin)
    {
        const double tolerance =
            0.5 * std::min({first.spacing.x, first.spacing.y, first.spacing.z});

        for (std::size_t i = 0; i < 3; ++i)
        {
            if (std::abs((*first.origin)[i] - (*second.origin)[i]) > tolerance)
                return MaskMismatch::Origin;
        }
    }

    return MaskMismatch::None;
}

MaskComparisonController::MaskComparisonController(MaskReader reader, QObject* parent)
    : QObject(parent)
    , reader_(std::move(reader))
{
    connect(&readWatcher_, &QFutureWatcherBase::progressValueChanged, this,
            [this](int done)
            {
                emit loadingProgress(done, readWatcher_.progressMaximum());
            });

    connect(&readWatcher_, &QFutureWatcherBase::finished, this,
            &MaskComparisonController::onMaskRead);
    connect(&computeWatcher_, &QFutureWatcherBase::finished, this,
            &MaskComparisonController::onComputed);
}

MaskComparisonController::~MaskComparisonController()
{
    // The jobs keep what they need by value: they stop at their next step, nothing waits.
    readWatcher_.cancel();
    computeWatcher_.cancel();
}

void MaskComparisonController::loadMask(int index, const QString& path)
{
    if (isLoading() || index < 0 || index > 1)
        return;

    readingIndex_ = index;
    readingPath_ = path;

    emit loadingStarted();

    readWatcher_.setFuture(runInPool<MaskReadResult>(
        [reader = reader_, path](QPromise<MaskReadResult>& promise)
        {
            const MaskReadProgress progress = [&promise](int done, int total)
            {
                promise.setProgressRange(0, total);
                promise.setProgressValue(done);

                return !promise.isCanceled();
            };

            promise.addResult(reader(path, progress));
        }));
}

void MaskComparisonController::cancelLoading()
{
    readWatcher_.cancel();
}

void MaskComparisonController::onMaskRead()
{
    const int index = std::exchange(readingIndex_, -1);
    const QString path = std::exchange(readingPath_, {});

    emit loadingFinished();

    const QFuture<MaskReadResult> future = readWatcher_.future();

    // Cancelled: the result, if any, is not wanted.
    if (index < 0 || future.isCanceled() || future.resultCount() == 0)
        return;

    MaskReadResult result = future.result();

    if (result.cancelled)
        return;

    if (!result.mask)
    {
        emit loadFailed(result.error);
        return;
    }

    const auto& other = masks_[static_cast<std::size_t>(1 - index)];

    if (other)
    {
        const ComparableMask& first = index == 0 ? *result.mask : *other;
        const ComparableMask& second = index == 0 ? *other : *result.mask;

        if (const MaskMismatch reason = mismatchOf(first, second); reason != MaskMismatch::None)
        {
            emit masksMismatch(first, second, index, reason);
            return;
        }
    }

    masks_[static_cast<std::size_t>(index)] = std::move(result.mask);

    // A computation in progress was for the previous masks.
    ++masksVersion_;

    emit maskLoaded(index, path);
}

bool MaskComparisonController::canCompare() const noexcept
{
    return masks_[0].has_value() && masks_[1].has_value() && !comparing_;
}

const ComparableMask* MaskComparisonController::mask(int index) const
{
    if (index < 0 || index > 1)
        return nullptr;

    const auto& mask = masks_[static_cast<std::size_t>(index)];

    return mask ? &*mask : nullptr;
}

void MaskComparisonController::compare()
{
    // As canCompare(), written here so that the masks are seen as checked where they are read.
    const auto& firstMask = masks_[0];
    const auto& secondMask = masks_[1];

    if (!firstMask || !secondMask || comparing_)
        return;

    comparing_ = true;
    computedVersion_ = masksVersion_;

    emit comparingChanged(true);

    // Copies of the descriptions: the voxels are shared, never modified.
    computeWatcher_.setFuture(runInPool<Computed>(
        [first = *firstMask, second = *secondMask](QPromise<Computed>& promise)
        {
            fluvel_ip::ElapsedTimer timer;
            timer.start();

            const auto result =
                fluvel_ip::compareMasks(first.voxels->data(), second.voxels->data(), first.width,
                                        first.height, first.depth, first.spacing, kQuantile,
                                        [&promise]
                                        {
                                            return !promise.isCanceled();
                                        });

            Computed computed;
            computed.elapsedSec = timer.elapsedSec();

            if (result.completed)
                computed.measures = result.measures;

            promise.addResult(computed);
        }));
}

void MaskComparisonController::onComputed()
{
    comparing_ = false;

    const QFuture<Computed> future = computeWatcher_.future();

    // A mask replaced meanwhile: the measures are not those of the masks shown.
    if (!future.isCanceled() && future.resultCount() > 0 && computedVersion_ == masksVersion_)
    {
        const Computed computed = future.result();

        if (computed.measures)
            emit measuresReady(*computed.measures, computed.elapsedSec);
    }

    emit comparingChanged(false);
}

} // namespace fluvel
