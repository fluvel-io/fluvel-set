// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "active_contour.hpp"
#include "active_contour_types.hpp"
#include "hausdorff_distance.hpp"
#include "neighborhood.hpp"
#include "shape_conversion.hpp"
#include "speed_model.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace fluvel_ip
{

// Definitions
template <int N>
BasicActiveContour<N>::BasicActiveContour(BasicContourData<N> initialContour,
                                          std::unique_ptr<BasicSpeedModel<N>> speedModel,
                                          const ActiveContourParams& params)
    : cd_(std::move(initialContour))
    , externalSpeedModel_(std::move(speedModel))
    , params_(params)
    , internalSpeedModel_(params_.diskRadius, cd_.phi_.extents())
    , switchInMapping_(BasicBoundarySwitchMapping<N>::makeSwitchIn(cd_))
    , switchOutMapping_(BasicBoundarySwitchMapping<N>::makeSwitchOut(cd_))
    , currentMapping_(&switchInMapping_)
    , ed_(cd_)
{
    assert(params_.diskRadius >= 1);
    assert(params_.Na >= 1);

    // Only relevant if smoothing is enabled
    if (params_.cycle2Enabled)
        assert(params_.Ns >= 1);

    if (cd_.empty())
    {
        ed_.stoppingStatus = StoppingStatus::EmptyListFailure;
        state_ = PhaseState::Stopped;
    }

    pendingBoundaryPoints_.reserve(cd_.outerBoundary().capacity());

    if (params_.cycle2Enabled)
    {
        stepsPerCycle_ = params_.Na + params_.Ns;
    }
    else
    {
        stepsPerCycle_ = params_.Na;
    }
}

template <int N>
void BasicActiveContour<N>::checkContourFailure()
{
    if (!cd_.empty())
        return;

    ed_.stoppingStatus = StoppingStatus::EmptyListFailure;
    stop();

    // Recovery mode: the failure stops the current iteration,
    // but contour data are repaired to allow a future restart.
    if (params_.failureMode == FailureHandlingMode::RecoverOnFailure)
        cd_.defineFromEllipse();
}

template <int N>
void BasicActiveContour<N>::checkSpeedModelFailure()
{
    if (externalSpeedModel_->status() == SpeedModelStatus::Ok)
        return;

    ed_.stoppingStatus = StoppingStatus::SpeedModelFailure;
    stop();

    // Recovery mode: the failure stops the current iteration,
    // but contour data are repaired to allow a future restart.
    if (params_.failureMode == FailureHandlingMode::RecoverOnFailure)
        cd_.defineFromEllipse();
}

template <int N>
void BasicActiveContour<N>::enforceIterationLimit()
{
    assert(state_ == PhaseState::Cycle1);

    // Condition to handle and avoid infinite loop of the method converge(),
    // The convergence is data-dependent and therefore not guaranteed.
    if (ed_.stepCount >= ed_.maxStepCount)
    {
        ed_.stoppingStatus = StoppingStatus::MaxIteration;

        if (params_.cycle2Enabled)
        {
            state_ = PhaseState::FinalCycle2;
        }
        else
        {
            stop();
        }
    }
}

template <int N>
void BasicActiveContour<N>::converge()
{
    // Fast Two Cycle algorithm

    while (!isStopped())
    {
        while (state_ == PhaseState::Cycle1)
        {
            stepCycle1();
        }

        while (state_ == PhaseState::Cycle2 || state_ == PhaseState::FinalCycle2)
        {
            stepCycle2();
        }
    }
}

template <int N>
void BasicActiveContour<N>::runSteps(int nSteps)
{
    if (nSteps < 1)
    {
        nSteps = 1;
    }

    for (int i = 0; i < nSteps; ++i)
    {
        if (isStopped())
            return;

        if (state_ == PhaseState::Cycle1)
        {
            stepCycle1();
        }
        else if (state_ == PhaseState::Cycle2 || state_ == PhaseState::FinalCycle2)
        {
            stepCycle2();
        }
    }
}

template <int N>
void BasicActiveContour<N>::step()
{
    runSteps(1);
}

template <int N>
void BasicActiveContour<N>::runCycles(int nCycles)
{
    if (nCycles < 1)
    {
        nCycles = 1;
    }

    int nSteps = nCycles * stepsPerCycle_;

    runSteps(nSteps);
}

template <int N>
void BasicActiveContour<N>::stepCycle1()
{
    assert(state_ == PhaseState::Cycle1);

    checkContourFailure();
    if (isStopped())
        return;

    enforceIterationLimit();
    if (state_ != PhaseState::Cycle1)
        return;

    externalSpeedModel_->onStepCycle1();

    checkSpeedModelFailure();
    if (isStopped())
        return;

    bool didOutwardMove = directionalSubstep(SwitchDirection::In);
    bool didInwardMove = directionalSubstep(SwitchDirection::Out);

    ++ed_.stepCount;
    ++ed_.phaseStepCount;

    ed_.didMove = (didOutwardMove || didInwardMove);

    checkStateStep1();
}

template <int N>
void BasicActiveContour<N>::stepCycle2()
{
    assert(state_ == PhaseState::Cycle2 || state_ == PhaseState::FinalCycle2);

    checkContourFailure();
    if (isStopped())
        return;

    directionalSubstep(SwitchDirection::In);
    directionalSubstep(SwitchDirection::Out);

    ++ed_.stepCount;
    ++ed_.phaseStepCount;

    updateStateCycle2();
}

template <int N>
void BasicActiveContour<N>::selectCurrentMapping(SwitchDirection direction)
{
    assert(!isStopped());

    if (direction == SwitchDirection::In)
        currentMapping_ = &switchInMapping_;
    else if (direction == SwitchDirection::Out)
        currentMapping_ = &switchOutMapping_;
}

template <int N>
bool BasicActiveContour<N>::directionalSubstep(SwitchDirection direction)
{
    assert(!isStopped());

    bool didMove = false;

    selectCurrentMapping(direction);
    const auto& cm = currentMapping();

    auto& listToScan = cm.fromBoundary;
    auto& adjacentList = cm.toBoundary;

    pendingBoundaryPoints_.clear();

    updateSpeeds(listToScan);

    for (std::size_t i = 0; i < listToScan.size();)
    {
        auto& point = listToScan[i];

        if (point.speed() == cm.requiredSpeedSign)
        {
            didMove = true;

            externalSpeedModel_->onSwitch(point, direction);

            switchBoundaryPoint(point);
        }
        else
        {
            ++i;
        }
    }

    listToScan.insert(listToScan.end(), pendingBoundaryPoints_.begin(),
                      pendingBoundaryPoints_.end());

    if (didMove)
        cd_.eliminateRedundantPoints(adjacentList, cm.redundantToRegionVal);

    return didMove;
}

namespace
{
} // namespace

template <int N>
void BasicActiveContour<N>::switchBoundaryPoint(BasicContourPoint<N>& point)
{
    assert(!isStopped());

    const Offset<N> position = point.position();

    // Face neighbors first, then the others: the first neighborCount() entries
    // are the neighbors of the connectivity.
    static constexpr auto kOffsets = neighborOffsets<N, N>();
    const std::size_t count = neighborCount<N>(cd_.connectivity());

    if (fullyInside<N>(position, cd_.phi().extents()))
    {
        // ---------- FAST PATH: no neighbor can leave the domain ----------
        for (std::size_t i = 0; i < count; ++i)
            promoteRegionToBoundary(shifted<N>(position, kOffsets[i]));
    }
    else
    {
        // ---------- SLOW PATH (borders) ----------
        for (std::size_t i = 0; i < count; ++i)
        {
            const Offset<N> neighbor = shifted<N>(position, kOffsets[i]);

            if (!inBounds<N>(neighbor, cd_.phi().extents()))
                continue;

            promoteRegionToBoundary(neighbor);
        }
    }

    const auto& cm = currentMapping();

    // switch the current point
    cd_.phi().at(position) = cm.currentToAdjacentVal;

    // move into the adjacent boundary
    cm.toBoundary.emplace_back(position);

    point = cm.fromBoundary.back();
    cm.fromBoundary.pop_back();
}

template <int N>
void BasicActiveContour<N>::promoteRegionToBoundary(const Offset<N>& neighbor)
{
    assert(!isStopped());

    const auto& cm = currentMapping();

    auto& phiNeighbor = cd_.phi().at(neighbor);

    // neighbor ∈ region ?
    if (phiNeighbor == cm.neighborFromRegionVal)
    {
        phiNeighbor = cm.neighborToBoundaryVal;

        // neighbor pending to the scanned boundary
        pendingBoundaryPoints_.emplace_back(neighbor);
    }
}

template <int N>
void BasicActiveContour<N>::updateSpeeds(BasicContourPoints<N>& boundary)
{
    assert(!isStopped());

    if (state_ == PhaseState::Cycle1)
        computeSpeeds(boundary, *externalSpeedModel_);
    else if (state_ == PhaseState::Cycle2 || state_ == PhaseState::FinalCycle2)
        computeSpeeds(boundary, internalSpeedModel_);
}

template <int N>
void BasicActiveContour<N>::stop()
{
    assert(state_ != PhaseState::Stopped);

    state_ = PhaseState::Stopped;
}

template <int N>
void BasicActiveContour<N>::checkStateStep1()
{
    assert(state_ == PhaseState::Cycle1);

    if (!ed_.didMove)
    {
        ed_.stoppingStatus = StoppingStatus::ListsConverged;

        if (params_.cycle2Enabled)
        {
            ed_.phaseStepCount = 0;
            state_ = PhaseState::FinalCycle2;
        }
        else
        {
            stop();
        }
    }
    else if (ed_.phaseStepCount >= params_.Na && params_.cycle2Enabled)
    {
        ed_.phaseStepCount = 0;
        state_ = PhaseState::Cycle2;
    }
}

template <int N>
void BasicActiveContour<N>::updateStateCycle2()
{
    assert(state_ == PhaseState::Cycle2 || state_ == PhaseState::FinalCycle2);

    // if at the end of one cycle 2
    if (ed_.phaseStepCount >= params_.Ns)
    {
        if (state_ == PhaseState::FinalCycle2)
        {
            stop();
        }
        else if (state_ == PhaseState::Cycle2 &&
                 params_.failureMode == FailureHandlingMode::StopOnFailure)
        {
            // The distance between two successive contours is the Hausdorff distance in 2D,
            // and its capped version in 3D.
            if constexpr (N == 2)
                checkHausdorffStoppingCondition();
            else if constexpr (N == 3)
                checkBoundaryStoppingCondition();
        }

        if (!isStopped())
        {
            ed_.phaseStepCount = 0;
            state_ = PhaseState::Cycle1;
        }
    }
}

template <int N>
void BasicActiveContour<N>::checkHausdorffStoppingCondition()
    requires(N == 2)
{
    assert(state_ == PhaseState::Cycle2 &&
           params_.failureMode == FailureHandlingMode::StopOnFailure);

    const float stepDelta = float(ed_.stepCount - ed_.previousStepCount);

    const int w = cd_.phi().width();
    const int h = cd_.phi().height();
    const int diagonal = Shape::gridDiagonal(w, h);

    // normalize in function of l_outshape/phi size
    // to handle different images sizes.
    if (stepDelta >= diagonal / 20.f)
    {
        contourToShape(cd_.outerBoundary(), ed_.lOutShape);

        calculateShapesIntersection();

        // Exact Hausdorff distance in absolute coordinates: it is the largest
        // displacement of the contour since the previous check, so it covers
        // both a change of shape and a translation.
        HausdorffDistance hd(ed_.lOutShape, ed_.previousShape, &ed_.intersection);

        const float sizeFactor = 100.f / diagonal;
        ed_.hausdorffDistance = sizeFactor * hd.distance();
        const float deltaHausdorff = ed_.previousHausdorff - ed_.hausdorffDistance;

        if (ed_.hausdorffDistance < 1.f || (ed_.hausdorffDistance < 2.f && deltaHausdorff < 0.f))
        {
            ed_.stoppingStatus = StoppingStatus::Hausdorff;
            stop();
        }

        // swap the shapes in constant time O(1)
        // to prepare data for the next periodic check of the hausdorff condition
        ed_.lOutShape.swap(ed_.previousShape);
        ed_.previousStepCount = ed_.stepCount;
        ed_.previousHausdorff = ed_.hausdorffDistance;
    }
}

template <int N>
void BasicActiveContour<N>::checkBoundaryStoppingCondition()
    requires(N == 3)
{
    assert(state_ == PhaseState::Cycle2 &&
           params_.failureMode == FailureHandlingMode::StopOnFailure);

    const float stepDelta = float(ed_.stepCount - ed_.previousStepCount);

    const Offset<3>& extents = cd_.phi().extents();

    // Diagonal of the grid, between the first and the last voxel (as in 2D).
    const float dx = float(extents[0] - 1);
    const float dy = float(extents[1] - 1);
    const float dz = float(extents[2] - 1);
    const float diagonal = std::sqrt(dx * dx + dy * dy + dz * dz);

    // Same cadence and thresholds as the 2D condition, relative to the size of the grid.
    if (stepDelta >= diagonal / 20.f)
    {
        constexpr float kMaxNormalizedDistance = 2.f;

        const float sizeFactor = 100.f / diagonal;

        // The first check only records the boundary: there is nothing to compare it to.
        if (!ed_.previousBoundary3D.empty())
        {
            const float maxDistance = kMaxNormalizedDistance / sizeFactor;

            const float distance = ed_.boundaryDistance3D.distance(
                cd_.outerBoundary(), ed_.previousBoundary3D, extents, maxDistance);

            ed_.hausdorffDistance = sizeFactor * distance;
            const float deltaHausdorff = ed_.previousHausdorff - ed_.hausdorffDistance;

            if (ed_.hausdorffDistance < 1.f ||
                (ed_.hausdorffDistance < 2.f && deltaHausdorff < 0.f))
            {
                ed_.stoppingStatus = StoppingStatus::Hausdorff;
                stop();
            }
        }

        ed_.previousBoundary3D = cd_.outerBoundary();
        ed_.previousStepCount = ed_.stepCount;
        ed_.previousHausdorff = ed_.hausdorffDistance;
    }
}

template <int N>
void BasicActiveContour<N>::calculateShapesIntersection()
    requires(N == 2)
{
    assert(state_ == PhaseState::Cycle2);

    ed_.intersection.clear();

    for (const auto& point : ed_.previousShape.points())
    {
        // if a point of ed.previousShape ∈ ed.l_out_shape
        if (cd_.phi().at(point.x, point.y) == PhiValue::ExteriorBoundary)
            ed_.intersection.insert(point);
    }
}

template <int N>
void BasicActiveContour<N>::update(const AnyView<N>& image)
{
    assert(viewExtents(image) == cd_.phi().extents());

    state_ = PhaseState::Cycle1;
    ed_.resetExecutionState();

    externalSpeedModel_->onImageChanged(image, cd_);
    externalSpeedModel_->onStepCycle1();
}

template <int N>
void BasicActiveContour<N>::fillDiagnostics(ContourDiagnostics& d) const
{
    d.stepCount = ed_.stepCount;
    d.state = state_;
    d.stoppingStatus = ed_.stoppingStatus;

    d.hausdorffDistance = ed_.hausdorffDistance;

    d.contourSize = cd_.outerBoundary().size() + cd_.innerBoundary().size();

    externalSpeedModel_->fillDiagnostics(d);
}

// The 2D and 3D cases are instantiated; other dimensions fail at link time.
template class BasicActiveContour<2>;
template class BasicActiveContour<3>;

} // namespace fluvel_ip
