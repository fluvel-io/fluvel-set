// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

namespace fluvel
{

/**
 * @brief Execution mode of the worker.
 *
 * - Interactive: periodic updates with UI refresh.
 * - Converge   : runs as fast as possible until completion, without UI updates.
 */
enum class RunMode
{
    Interactive, ///< UI updates enabled
    Converge     ///< Full-speed execution without intermediate UI updates
};

/**
 * @brief Internal state of the ImageProcessingWorker.
 */
enum class WorkerState
{
    Uninitialized, ///< Worker has not been initialized
    Initializing,  ///< Preparing active contour
    Ready,         ///< Ready to start processing
    Suspended,     ///< Paused state
    Running,       ///< Processing is ongoing (tick chain active)
    Finished       ///< Processing finished and reset prepared for next run
};

} // namespace fluvel
