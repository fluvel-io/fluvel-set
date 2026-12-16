// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "processing_worker_types.hpp"

#include <QIcon>
#include <QList>
#include <QObject>

namespace fluvel
{

class AnimatedPushButton;
class FullscreenImageControlBar;

/**
 * @brief The four buttons that drive an active contour: start/restart, pause/resume, step and
 * converge.
 *
 * The image session and the volume session use the same buttons, the same texts and the same
 * rules: this class holds them once. It creates the row of buttons with text of a window, and
 * can follow other sets of the same buttons, such as the bar over a fullscreen or maximized view,
 * whose buttons have no text. setState() brings all the sets up to date.
 *
 * The class holds no logic of the contour: it only emits a signal when a button is clicked, and the
 * window connects the signals to its controller.
 */
class RunControls : public QObject
{
    Q_OBJECT

public:
    explicit RunControls(QObject* parent = nullptr);

    /// The buttons of the row with text of the window, all of the same width. Disabled until the
    /// worker is ready.
    [[nodiscard]] AnimatedPushButton* restartButton() const;
    [[nodiscard]] AnimatedPushButton* pauseButton() const;
    [[nodiscard]] AnimatedPushButton* stepButton() const;
    [[nodiscard]] AnimatedPushButton* convergeButton() const;

    /**
     * @brief Follows the buttons of a bar shown over an image.
     *
     * Its buttons get light icons and no text, and are disabled until the worker is ready.
     * @param bar The bar. It must outlive this object, or be deleted with it.
     */
    void attachBar(FullscreenImageControlBar* bar);

    /// Updates all the buttons (text, tool tip, icon, enabled) to the state of the worker.
    void setState(WorkerState state);

signals:
    void restartRequested();
    void pauseRequested();
    void stepRequested();
    void convergeRequested();

private:
    /// A set of the four buttons, with how it is presented.
    struct ButtonSet
    {
        AnimatedPushButton* restart{nullptr};
        AnimatedPushButton* pause{nullptr};
        AnimatedPushButton* step{nullptr};
        AnimatedPushButton* converge{nullptr};

        bool showText{true}; ///< Text and tool tips, for the row of the window.

        QIcon startResumeIcon;
        QIcon restartIcon;
        QIcon pauseIcon;
    };

    void connectSet(const ButtonSet& set);
    void updateSet(const ButtonSet& set, WorkerState state);

    ButtonSet row_;
    QList<ButtonSet> bars_;
};

} // namespace fluvel
