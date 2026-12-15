// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>

#ifndef Q_MOC_RUN
#include "mask_comparison.hpp"
#include "volume_view.hpp"
#endif

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace fluvel
{

/**
 * @brief A mask read from a file: its voxels (1 inside, 0 outside) and its geometry.
 *
 * A 2D mask is a mask of depth 1.
 */
struct ComparableMask
{
    QString name;
    int width{0};
    int height{0};
    int depth{1};
    fluvel_ip::VoxelSpacing spacing;
    std::array<bool, 3> orientation{};
    std::optional<std::array<double, 3>> origin;
    std::size_t inside{0};
    std::shared_ptr<const std::vector<std::uint8_t>> voxels;
};

/**
 * @brief Result of reading a mask file: a mask, or why there is none.
 */
struct MaskReadResult
{
    std::optional<ComparableMask> mask;
    QString error;
    bool cancelled{false}; ///< The user cancelled: no error to show.
};

/**
 * @brief Progress of the reading of a mask: @p done steps out of @p total.
 *
 * @return false to stop the reading (the user cancelled it).
 */
using MaskReadProgress = std::function<bool(int done, int total)>;

/**
 * @brief Reads a mask file (see MaskComparisonController).
 *
 * Called in a thread of the pool: it must use its arguments only, never a window or a widget.
 */
using MaskReader = std::function<MaskReadResult(const QString& path, const MaskReadProgress&)>;

/// Why two masks cannot be compared (see mismatchOf()).
enum class MaskMismatch
{
    None,        ///< They can be compared.
    Size,        ///< Not the same number of voxels along an axis.
    Spacing,     ///< Not the same voxel spacing.
    Orientation, ///< Not the same orientation.
    Origin       ///< The files give origins that are not the same.
};

/**
 * @brief Why two masks cannot be compared: a measure on masks that do not cover the same voxels
 *        would not be exact.
 *
 * The spacings may differ by a thousandth, the origins (when both files give one) by half a
 * voxel.
 */
[[nodiscard]] MaskMismatch mismatchOf(const ComparableMask& first, const ComparableMask& second);

/**
 * @brief Controller of the comparison of two masks.
 *
 * The bridge between a window that compares masks (MaskComparisonWindowBase) and the measures
 * (fluvel_ip::compareMasks()), as the controllers of the sessions are for their windows. It holds
 * the two masks and has no widget:
 * - reading a mask file in a thread of the pool, with its progress and its cancellation; the
 *   format is the one of the reader given at construction (volumes or images);
 * - keeping a mask only when it fits with the other one (see mismatchOf());
 * - computing the measures in a thread of the pool; the results of the masks shown before are
 *   dropped.
 *
 * The window shows what the signals send and calls the slots on the actions of the user.
 */
class MaskComparisonController : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Constructs the controller.
     *
     * @param reader How a mask file is read (see MaskReader).
     * @param parent Owner of the controller.
     */
    explicit MaskComparisonController(MaskReader reader, QObject* parent = nullptr);

    /// A reading or a computation in progress stops; nothing waits for it.
    ~MaskComparisonController() override;

    MaskComparisonController(const MaskComparisonController&) = delete;
    MaskComparisonController& operator=(const MaskComparisonController&) = delete;

    /**
     * @brief Reads the file @p path for the slot @p index (0 or 1).
     *
     * Asynchronous: loadingStarted(), loadingProgress() while it is read, loadingFinished(), then
     * maskLoaded(), masksMismatch() or loadFailed() (nothing more when it was cancelled). One
     * reading at a time: a call during a reading is ignored.
     */
    void loadMask(int index, const QString& path);

    /// Stops the reading in progress: the slots keep their masks.
    void cancelLoading();

    /// True from loadingStarted() to loadingFinished().
    [[nodiscard]] bool isLoading() const noexcept
    {
        return readingIndex_ >= 0;
    }

    /**
     * @brief Computes the measures of the two masks.
     *
     * Asynchronous: comparingChanged(true), then measuresReady() unless a mask was replaced
     * meanwhile, then comparingChanged(false). Nothing is done without two masks or during a
     * computation (see canCompare()).
     */
    void compare();

    /// True when two masks are loaded and no computation runs.
    [[nodiscard]] bool canCompare() const noexcept;

    /// True during a computation.
    [[nodiscard]] bool isComparing() const noexcept
    {
        return comparing_;
    }

    /// The mask in the slot @p index (0 or 1), or nullptr.
    [[nodiscard]] const ComparableMask* mask(int index) const;

signals:
    /// A reading starts.
    void loadingStarted();

    /// The file is being read: @p done steps out of @p total.
    void loadingProgress(int done, int total);

    /// A reading ended (loaded or not); what follows tells how.
    void loadingFinished();

    /// The mask read from @p path is now in the slot @p index: the measures shown before are
    /// no longer those of the masks.
    void maskLoaded(int index, const QString& path);

    /// The file could not be read.
    void loadFailed(const QString& message);

    /**
     * @brief The mask read does not fit with the one of the other slot, which stays.
     *
     * @param first The mask of the slot 0, read or kept.
     * @param second The mask of the slot 1, read or kept.
     * @param readIndex The slot the mask was read for.
     * @param reason Why they cannot be compared.
     */
    void masksMismatch(const fluvel::ComparableMask& first, const fluvel::ComparableMask& second,
                       int readIndex, fluvel::MaskMismatch reason);

    /// A computation starts or ends.
    void comparingChanged(bool comparing);

    /// The measures of the two masks, computed in @p elapsedSec seconds.
    void measuresReady(const fluvel_ip::MaskComparison& measures, double elapsedSec);

private:
    /// Measures and their duration, or nothing when the computation was stopped.
    struct Computed
    {
        std::optional<fluvel_ip::MaskComparison> measures;
        double elapsedSec{0.0};
    };

    void onMaskRead();
    void onComputed();

    MaskReader reader_;
    std::array<std::optional<ComparableMask>, 2> masks_;

    // Reading (see loadMask()).
    QFutureWatcher<MaskReadResult> readWatcher_;
    int readingIndex_{-1};
    QString readingPath_;

    // Computation (see compare()).
    QFutureWatcher<Computed> computeWatcher_;
    bool comparing_{false};

    /// Changed by each new mask: a computation started before gives no result.
    quint64 masksVersion_{0};
    quint64 computedVersion_{0};
};

} // namespace fluvel

Q_DECLARE_METATYPE(fluvel::ComparableMask)
Q_DECLARE_METATYPE(fluvel::MaskMismatch)
Q_DECLARE_METATYPE(fluvel_ip::MaskComparison)
