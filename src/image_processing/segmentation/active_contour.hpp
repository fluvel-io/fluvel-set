// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "active_contour_types.hpp"
#include "bounded_hausdorff.hpp"
#include "contour_data.hpp"
#include "contour_diagnostics.hpp"
#include "majority_internal_speed.hpp"
#include "point_containers.hpp"
#include "shape.hpp"
#include "speed_model.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>

namespace fluvel_ip
{

/**
 * @brief Initial allocation size for speed arrays.
 *
 * Used to avoid frequent reallocations when computing speeds.
 */
constexpr size_t kInitialSpeedArrayAllocSize{10000u};

/**
 * @brief Mapping used to perform generic boundary switching operations.
 *
 * This structure encapsulates all required parameters to perform
 * either a "switch in" or "switch out" operation on contour boundaries.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
struct BoundarySwitchMappingND
{
    ContourPointsND<N>& fromBoundary;    //!< Source boundary (points to remove from).
    ContourPointsND<N>& toBoundary;      //!< Destination boundary (points to add to).
    SpeedValue requiredSpeedSign{};      //!< Required speed sign to trigger the switch.
    PhiValue currentToAdjacentVal{};     //!< Phi value for adjacent transition.
    PhiValue neighborFromRegionVal{};    //!< Phi value for neighbor in source region.
    PhiValue neighborToBoundaryVal{};    //!< Phi value for neighbor in destination boundary.
    PhiValue redundantToRegionVal{};     //!< Phi value for redundant region update.

    /**
     * @brief Creates a mapping for a "switch in" operation.
     *
     * @param cd Contour data.
     * @return Mapping configured for inward switching.
     */
    static BoundarySwitchMappingND makeSwitchIn(ContourDataND<N>& cd)
    {
        return {cd.outerBoundary(),         cd.innerBoundary(),      SpeedValue::GoOutward,
                PhiValue::InteriorBoundary, PhiValue::OutsideRegion, PhiValue::ExteriorBoundary,
                PhiValue::InsideRegion};
    }

    /**
     * @brief Creates a mapping for a "switch out" operation.
     *
     * @param cd Contour data.
     * @return Mapping configured for outward switching.
     */
    static BoundarySwitchMappingND makeSwitchOut(ContourDataND<N>& cd)
    {
        return {cd.innerBoundary(),         cd.outerBoundary(),     SpeedValue::GoInward,
                PhiValue::ExteriorBoundary, PhiValue::InsideRegion, PhiValue::InteriorBoundary,
                PhiValue::OutsideRegion};
    }
};

/// Boundary switch mapping of a 2D contour.
using BoundarySwitchMapping = BoundarySwitchMappingND<2>;

/**
 * @brief Stores runtime evolution data of the active contour.
 *
 * This structure tracks iteration counts, geometric evolution,
 * convergence metrics, and stopping conditions.
 */
struct EvolutionData
{
    int phaseStepCount{0};  //!< Number of iterations within the current phase.
    int stepCount{0};       //!< Total number of iterations since initialization.
    const int maxStepCount; //!< Maximum allowed number of iterations.

    bool didMove{true}; //!< Indicates if the contour moved during Cycle1.

    Shape lOutShape;     //!< Outer boundary shape at the end of the current Cycle2.
    Shape previousShape; //!< Outer boundary shape at the end of the previous Cycle2.

    int previousStepCount{0}; //!< Step count at the previous Cycle2.

    float previousHausdorff{
        std::numeric_limits<float>::quiet_NaN()}; //!< Previous normalized Hausdorff distance.
    float hausdorffDistance{
        std::numeric_limits<float>::quiet_NaN()}; //!< Current normalized Hausdorff distance.

    PointSet intersection{}; //!< Intersection between current and previous shapes.

    ContourPointsND<3> previousBoundary3D{};    //!< 3D: outer boundary at the previous check.
    BoundedHausdorff<3> boundaryDistance3D;   //!< 3D: distance between two successive boundaries.

    StoppingStatus stoppingStatus{StoppingStatus::None}; //!< Current stopping condition.

    /**
     * @brief Constructor.
     *
     * Initializes buffers and computes the maximum number of iterations
     * based on image dimensions.
     *
     * @param cd Contour data.
     *
     * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
     */
    template <int N>
    EvolutionData(const ContourDataND<N>& cd)
        : maxStepCount(5 * *std::max_element(cd.phi().extents().begin(), cd.phi().extents().end()))
    {
        // The shapes are only used by the 2D Hausdorff stopping condition.
        if constexpr (N == 2)
        {
            lOutShape.reserve(cd.outerBoundary().capacity());
            previousShape.reserve(cd.outerBoundary().capacity());
            intersection.reserve(cd.outerBoundary().capacity());
        }
    }

    /**
     * @brief Resets runtime execution state.
     *
     * Keeps allocated buffers but resets iteration counters and status.
     * Typically used for video tracking scenarios.
     */
    void resetExecutionState()
    {
        phaseStepCount = 0;
        stepCount = 0;
        stoppingStatus = StoppingStatus::None;
    }
};

/**
 * @brief Active contour (level-set based) implementation.
 *
 * This class implements a discrete active contour algorithm using
 * two alternating phases:
 * - Cycle1: data-driven evolution
 * - Cycle2: smoothing / regularization
 *
 * It supports both image segmentation and video tracking scenarios.
 *
 * The algorithm is the fast approximation of level-set curve evolution of
 * Shi and Karl: the level-set function is stored as a few integer values and
 * two lists of pixels, and the two cycles (data, then smoothing) alternate.
 *
 * @see Y. Shi and W. C. Karl, "A Real-Time Algorithm for the Approximation of
 *      Level-Set-Based Curve Evolution", IEEE Transactions on Image Processing,
 *      17(5):645-656, 2008.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
class ActiveContourND
{
public:
    /**
     * @brief Constructs an active contour instance.
     * @param initialContour Initial contour data. Copied or moved into
     *        the active contour instance.
     * @param speedModel External speed model.
     * @param params Algorithm parameters (optional).
     *        Defaults to ActiveContourParams{}.
     */
    ActiveContourND(ContourDataND<N> initialContour, std::unique_ptr<SpeedModelND<N>> speedModel,
                    const ActiveContourParams& params = {});

    /**
     * @brief Updates the contour with a new input image.
     *
     * The image must match the dimensions of the level-set function.
     *
     * ⚠️ Lifetime requirement:
     * The provided ImageView is stored internally and reused across iterations.
     * The underlying image data MUST remain valid for the entire lifetime of
     * the ActiveContour (or until a new image is provided).
     *
     * Passing a temporary or short-lived ImageView will lead to undefined behavior.
     * Use an ImageOwner to guarantee safe lifetime when needed.
     *
     * @param image Input image.
     */
    void update(const AnyView<N>& image);

    /**
     * @brief Runs the contour evolution until a stopping condition is reached.
     */
    void converge();

    /**
     * @brief Performs a single iteration step.
     */
    void step();

    /**
     * @brief Runs a fixed number of full cycles (Cycle1 + Cycle2).
     *
     * Used for stable updates in video tracking.
     *
     * @param nCycles Number of cycles.
     */
    void runCycles(int nCycles);

    /**
     * @brief Exports the outer boundary as a geometric contour.
     *
     * @return Copy of the outer boundary.
     */
    Contour exportOuterBoundary() const
        requires(N == 2)
    {
        return cd_.exportOuterBoundary();
    }

    /**
     * @brief Exports the inner boundary as a geometric contour.
     *
     * @return Copy of the inner boundary.
     */
    Contour exportInnerBoundary() const
        requires(N == 2)
    {
        return cd_.exportInnerBoundary();
    }

    /**
     * @brief Returns the discrete level-set function.
     */
    const DiscreteLevelSetND<N>& phi() const
    {
        return cd_.phi();
    }

    /**
     * @brief Returns the outer boundary.
     */
    const ContourPointsND<N>& outerBoundary() const
    {
        return cd_.outerBoundary();
    }

    /**
     * @brief Returns the inner boundary.
     */
    const ContourPointsND<N>& innerBoundary() const
    {
        return cd_.innerBoundary();
    }

    /**
     * @brief Fills diagnostic information.
     *
     * @param d Output diagnostics structure.
     */
    void fillDiagnostics(ContourDiagnostics& d) const;

    /**
     * @brief Indicates whether the contour has reached a terminal state.
     */
    bool isStopped() const
    {
        return state_ == PhaseState::Stopped;
    }

    /**
     * @brief Indicates whether this is the first iteration.
     */
    bool isFirstIteration() const
    {
        return ed_.stepCount == 0;
    }

private:
    /**
     * @brief Checks for contour-related failure conditions.
     */
    void checkContourFailure();

    /**
     * @brief Checks for failures in the external speed model.
     */
    void checkSpeedModelFailure();

    /**
     * @brief Runs a fixed number of elementary steps.
     */
    void runSteps(int nSteps);

    /**
     * @brief Performs one Cycle1 step (data-driven evolution).
     */
    void stepCycle1();

    /**
     * @brief Performs one Cycle2 step (smoothing phase).
     */
    void stepCycle2();

    /**
     * @brief Selects the current boundary mapping (in/out).
     */
    void selectCurrentMapping(SwitchDirection direction);

    /**
     * @brief Returns the currently selected mapping.
     */
    const BoundarySwitchMappingND<N>& currentMapping() const
    {
        return *currentMapping_;
    }

    /**
     * @brief Performs one directional substep (inward or outward).
     *
     * @return True if any movement occurred.
     */
    bool directionalSubstep(SwitchDirection direction);

    /**
     * @brief Updates speeds for all points in a boundary.
     */
    void updateSpeeds(ContourPointsND<N>& boundary);

    /**
     * @brief Generic speed computation loop.
     */
    template <typename SpeedModel>
    void computeSpeeds(ContourPointsND<N>& boundary, SpeedModel&& model)
    {
        for (auto& point : boundary)
        {
            model.computeSpeed(point, cd_.phi());
        }
    }

    /**
     * @brief Switches a boundary point between inner and outer lists.
     */
    void switchBoundaryPoint(ContourPointND<N>& point);

    /**
     * @brief Promotes a region point to a boundary point.
     */
    void promoteRegionToBoundary(const Offset<N>& neighbor);

    /**
     * @brief Stops the contour evolution.
     */
    void stop();

    /**
     * @brief Enforces iteration limit.
     */
    void enforceIterationLimit();

    /**
     * @brief Updates state after Cycle1.
     */
    void checkStateStep1();

    /**
     * @brief Updates state after Cycle2.
     */
    void updateStateCycle2();

    /**
     * @brief Checks Hausdorff-based stopping condition.
     */
    void checkHausdorffStoppingCondition()
        requires(N == 2);

    /**
     * @brief Checks the 3D equivalent of the Hausdorff stopping condition.
     *
     * Same rule as in 2D, on the outer boundary: the distance (as a percentage of the diagonal
     * of the grid) is computed up to 2 %, which is all the rule needs.
     */
    void checkBoundaryStoppingCondition()
        requires(N == 3);

    /**
     * @brief Computes intersection between current and previous shapes.
     */
    void calculateShapesIntersection()
        requires(N == 2);

    ContourDataND<N> cd_; //!< Core contour representation.

    std::unique_ptr<SpeedModelND<N>> externalSpeedModel_; //!< External speed model.

    const ActiveContourParams params_; //!< Algorithm parameters.

    MajorityInternalSpeedND<N> internalSpeedModel_; //!< Internal smoothing speed model.

    const BoundarySwitchMappingND<N> switchInMapping_;  //!< Mapping for inward switch.
    const BoundarySwitchMappingND<N> switchOutMapping_; //!< Mapping for outward switch.

    const BoundarySwitchMappingND<N>* currentMapping_; //!< Currently selected mapping.

    ContourPointsND<N> pendingBoundaryPoints_; //!< Temporary storage for boundary updates.

    int stepsPerCycle_{0}; //!< Number of steps per full cycle.

    PhaseState state_{PhaseState::Cycle1}; //!< Current phase state.

    EvolutionData ed_; //!< Evolution tracking data.
};

/// Active contour on a 2D image.
using ActiveContour = ActiveContourND<2>;

} // namespace fluvel_ip
