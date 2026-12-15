// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>

class QBoxLayout;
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
 * As in the fullscreen mode of the image session, a floating panel fades in at the bottom of the
 * view when the mouse goes there, and fades out when the mouse stays still. The cursor is hidden at
 * the same moment, and shown again with the next move.
 *
 * The panel holds, from top to bottom, the bar of the four segmentation buttons (start/restart,
 * pause/resume, step, converge) and the widgets that the view has under its image (slice slider,
 * rendering mode, colors...), which the view gives up while it is maximized. The image then takes
 * the whole window. The panel is dark whatever the theme of the application, as it is drawn over
 * an image.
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

    /**
     * @brief Starts to show the panel over @p display, the widget that shows the image of the view.
     *
     * @param controls The widgets of the view under its image (moved into the panel until stop()),
     *                 or nullptr.
     * @param display The widget that shows the image of the view.
     */
    void start(QWidget* display, QWidget* controls);

    /// Hides the panel, gives the widgets back to their view, shows the cursor again and stops
    /// following the mouse.
    void stop();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void onActivity(const QPoint& position);
    void onIdle();
    void positionPanel();
    void showPanel();
    void hidePanel();
    void restoreCursor();

    QWidget* window_{nullptr};

    /// Holds the bar and the widgets of the view; fades as a whole.
    QWidget* panel_{nullptr};
    FullscreenImageControlBar* bar_{nullptr};
    QWidget* strip_{nullptr};
    QBoxLayout* stripLayout_{nullptr};

    QGraphicsOpacityEffect* opacity_{nullptr};
    QPropertyAnimation* showAnimation_{nullptr};
    QPropertyAnimation* hideAnimation_{nullptr};
    QTimer idleTimer_;

    QPointer<QWidget> display_;

    /// The widgets of the view moved into the strip, and where they come from.
    QPointer<QWidget> controls_;
    QPointer<QWidget> controlsParent_;
    int controlsIndex_{0};

    bool cursorHidden_{false};
};

} // namespace fluvel
