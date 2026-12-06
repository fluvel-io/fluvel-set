// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "speed_model.hpp"
#include "speed_model_types.hpp"

#include <cstdint>
#include <type_traits>

namespace fluvel_ip
{

/**
 * @brief Region-based grayscale speed model for active contours (Chan-Vese), in N dimensions.
 *
 * 2D images are 8-bit (Gray8), handled in exact integer arithmetic (sums, rounded means and
 * speed), which is fast. Volumes accept the voxels of every type (8, 16 and 32-bit integers,
 * signed or not, and floats): they are handled as real numbers (sums and means in double), which
 * covers all their ranges, at a cost that is not measurable next to the memory accesses.
 *
 * This model computes the external speed Fd using intensity statistics
 * (mean gray level inside and outside the contour).
 *
 * It is a simplified version of the Chan-Vese model for single-channel images.
 *
 * The implementation maintains incremental sums to allow efficient updates
 * in O(1) per iteration instead of rescanning the whole image.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
class RegionGraySpeedModelND : public SpeedModelND<N>
{
public:
    using ContourDataN = ContourDataND<N>;
    using ContourPointN = ContourPointND<N>;
    using DiscreteLevelSetN = DiscreteLevelSetND<N>;

    /// Type of the sums of intensities: exact integers in 2D, real numbers in 3D.
    using Sum = std::conditional_t<N == 2, int64_t, double>;

    /// Type of the means: rounded integers in 2D, real numbers in 3D.
    using Mean = std::conditional_t<N == 2, int, double>;

    /**
     * @brief Constructor.
     *
     * @param params Configuration parameters for the region-based model.
     */
    RegionGraySpeedModelND(const RegionParams& params = RegionParams());

    /// Destructor.
    ~RegionGraySpeedModelND() override = default;

    /**
     * @brief Initialize internal statistics from the input image and contour.
     *
     * Computes initial sums and pixel counts for inside and outside regions.
     *
     * @param image Input grayscale image.
     * @param cd Contour data.
     */
    void onImageChanged(const AnyView<N>& image, const ContourDataN& cd) override;

    /**
     * @brief Update region means at the beginning of Cycle 1.
     *
     * Means are computed incrementally from maintained sums,
     * avoiding a full image scan.
     */
    void onStepCycle1() override;

    /**
     * @brief Update region statistics when a point switches region.
     *
     * This updates sums and counters incrementally during contour evolution.
     *
     * @param point Contour point being switched.
     * @param direction Direction of the switch (in/out).
     */
    void onSwitch(const ContourPointN& point, SwitchDirection direction) override;

    /**
     * @brief Compute external speed Fd for a contour point.
     *
     * The speed is computed using the Chan-Vese energy model
     * based on the difference between pixel intensity and region means.
     *
     * @param point Contour point to update.
     * @param DiscreteLevelSet Unused here but required by interface.
     */
    void computeSpeed(ContourPointN& point, const DiscreteLevelSetN&) override;

    /**
     * @brief Fill diagnostic information.
     *
     * @param d Output diagnostics structure.
     */
    void fillDiagnostics(ContourDiagnostics& d) const override;

    /**
     * @brief Get mean intensity outside the contour.
     */
    Mean meanOutside() const
    {
        return meanOutside_;
    }

    /**
     * @brief Get mean intensity inside the contour.
     */
    Mean meanInside() const
    {
        return meanInside_;
    }

private:
    /// Reference to the current image (any supported pixel type).
    AnyView<N> image_;

    /// Configuration parameters for the region-based model.
    const RegionParams params_;

    /// Mean intensity outside the contour (C_out in Chan-Vese).
    Mean meanOutside_{0};

    /// Mean intensity inside the contour (C_in in Chan-Vese).
    Mean meanInside_{0};

    /// Sum of intensities over the whole image.
    Sum sumTotal_{0};

    /// Total number of pixels in the image.
    int64_t pixelCountTotal_{0};

    /// Sum of intensities outside the contour.
    Sum sumOutside_{0};

    /// Number of pixels outside the contour.
    int64_t pixelCountOutside_{0};

    /// Indicates whether initial means have been validated.
    bool initialMeansChecked_{false};

    /// Mean of the pixels outside (or inside) the contour, from the current sums.
    Mean regionMean(bool inside) const;

    /// Sums the intensities over the image, and over the outside of the contour.
    template <typename View>
    void accumulate(const View& image, const DiscreteLevelSetN& phi);
};

using RegionGraySpeedModel = RegionGraySpeedModelND<2>;

extern template class RegionGraySpeedModelND<2>;
extern template class RegionGraySpeedModelND<3>;

} // namespace fluvel_ip
