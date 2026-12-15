// SPDX-License-Identifier: CECILL-2.1

#pragma once

class QOpenGLWidget;

namespace fluvel::gpu_viewport
{

/**
 * @brief Whether the viewers are drawn by the graphics card on this machine.
 *
 * A viewport OpenGL has no fallback of its own in Qt: without a working context, it stays
 * blank. The answer is therefore given beforehand, by creating a context once (the result is
 * kept): it is false when none can be created, and when it is a software one (llvmpipe,
 * a virtual machine...), slower than the processor drawing of Qt.
 *
 * It is an essay, off by default (glitches seen with some drivers): the environment variable
 * FLUVEL_GPU_VIEWER turns it on with 1 (hardware context only), or with "force" even with a
 * software context.
 */
bool isAvailable();

/**
 * @brief Creates the OpenGL viewport of a viewer, or nullptr if isAvailable() is false.
 */
QOpenGLWidget* create();

} // namespace fluvel::gpu_viewport
