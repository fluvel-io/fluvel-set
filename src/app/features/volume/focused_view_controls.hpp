// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>

class QEvent;
class QGraphicsOpacityEffect;
class QPoint;
class QPropertyAnimation;
class QWidget;

namespace fluvel
{

class FullscreenImageControlBar;

/**
 * @brief Controls shown over a view maximized by the volume window.
 *
 * As in the fullscreen mode of the image session, the bar of the four segmentation buttons
 * (start/restart, pause/resume, step, converge) fades in at the bottom of the view when the mouse
 * goes there, and fades out when the mouse stays still. The cursor is hidden at the same moment,
 * and shown again with the next move.
 *
 * The bar holds no logic: the window connects its buttons and keeps their states and icons up to
 * date, as for the buttons of its control bar.
 */
class FocusedViewControls : public QObject
{
    Q_OBJECT

public:
    /// @param window Window that owns the bar while no view is maximized.
    explicit FocusedViewControls(QWidget* window);

    ~FocusedViewControls() override;

    [[nodiscard]]
    FullscreenImageControlBar* bar() const;

    /// Starts to show the bar over @p display, the widget that shows the image of the view.
    void start(QWidget* display);

    /// Hides the bar, shows the cursor again and stops following the mouse.
    void stop();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void onActivity(const QPoint& position);
    void onIdle();
    void positionBar();
    void showBar();
    void hideBar();
    void restoreCursor();

    QWidget* window_{nullptr};
    FullscreenImageControlBar* bar_{nullptr};
    QGraphicsOpacityEffect* opacity_{nullptr};
    QPropertyAnimation* showAnimation_{nullptr};
    QPropertyAnimation* hideAnimation_{nullptr};
    QTimer idleTimer_;

    QPointer<QWidget> display_;
    bool cursorHidden_{false};
};

} // namespace fluvel
