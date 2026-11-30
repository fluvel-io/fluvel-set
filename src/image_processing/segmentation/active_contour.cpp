// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "active_contour.hpp"
#include "active_contour_types.hpp"
#include "hausdorff_distance.hpp"
#include "neighborhood.hpp"
#include "shape_conversion.hpp"
#include "speed_model.hpp"

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <utility>

namespace fluvel_ip
{

// Definitions
template <int N>
BasicActiveContour<N>::BasicActiveContour(ContourData initialContour, std::unique_ptr<ISpeedModel> speedModel,
                             const ActiveContourParams& params)
    : cd_(std::move(initialContour))
    , externalSpeedModel_(std::move(speedModel))
    , params_(params)
    , internalSpeedModel_(params_.diskRadius, cd_.phi_.width())
    , switchInMapping_(BoundarySwitchMapping::makeSwitchIn(cd_))
    , switchOutMapping_(BoundarySwitchMapping::makeSwitchOut(cd_))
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

template <int N>
void BasicActiveContour<N>::switchBoundaryPoint(ContourPoint& point)
{
    assert(!isStopped());

    const int x = point.x();
    const int y = point.y();

    const int w = cd_.phi().width();
    const int h = cd_.phi().height();

    const auto connected = cd_.connectivity();

    // ---------- FAST PATH ----------
    if (x > 0 && x + 1 < w && y > 0 && y + 1 < h)
    {
        // 4-connected neighbors
        for (const auto& d : kNeighbors4)
        {
            promoteRegionToBoundary(x + d.dx, y + d.dy);
        }

        // diagonal extension
        if (connected == Connectivity::Eight)
        {
            for (const auto& d : kNeighbors4Diag)
            {
                promoteRegionToBoundary(x + d.dx, y + d.dy);
            }
        }
    }
    else
    {
        // ---------- SLOW PATH (borders) ----------
        for (const auto& d : kNeighbors4)
        {
            const int nx = x + d.dx;
            const int ny = y + d.dy;

            if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                continue;

            promoteRegionToBoundary(nx, ny);
        }

        if (connected == Connectivity::Eight)
        {
            for (const auto& d : kNeighbors4Diag)
            {
                const int nx = x + d.dx;
                const int ny = y + d.dy;

                if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                    continue;

                promoteRegionToBoundary(nx, ny);
            }
        }
    }

    const auto& cm = currentMapping();

    // switch the current point
    cd_.phi().at(x, y) = cm.currentToAdjacentVal;

    // move into the adjacent boundary
    cm.toBoundary.emplace_back(x, y);

    point = cm.fromBoundary.back();
    cm.fromBoundary.pop_back();
}

template <int N>
void BasicActiveContour<N>::promoteRegionToBoundary(int nx, int ny)
{
    assert(!isStopped());

    const auto& cm = currentMapping();

    auto& phiNeighbor = cd_.phi().at(nx, ny);

    // neighbor ∈ region ?
    if (phiNeighbor == cm.neighborFromRegionVal)
    {
        phiNeighbor = cm.neighborToBoundaryVal;

        // neighbor pending to the scanned boundary
        pendingBoundaryPoints_.emplace_back(nx, ny);
    }
}

template <int N>
void BasicActiveContour<N>::updateSpeeds(ContourPoints& boundary)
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
            checkHausdorffStoppingCondition();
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
void BasicActiveContour<N>::calculateShapesIntersection()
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
    assert(image.width() == cd_.phi().width() && image.height() == cd_.phi().height());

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

// Only the 2D case exists for now; other dimensions fail at link time.
template class BasicActiveContour<2>;

} // namespace fluvel_ip
