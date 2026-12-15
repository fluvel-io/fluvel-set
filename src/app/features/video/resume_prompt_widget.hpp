// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QWidget>

class QEvent;
class QKeyEvent;
class QLabel;
class QPushButton;

namespace fluvel
{

/**
 * @brief Question shown over the video, in full screen, in place of a dialog.
 *
 * A dialog is another window: in full screen it does not fit with the rest of the player. This
 * panel is a child of the viewer, with the style of the full screen bar. It stays until the user
 * answers, with the buttons or with the keys (Enter accepts, Escape declines), and it does not
 * stop the playback.
 *
 * The texts are given by the caller, which translates them.
 */
class ResumePromptWidget : public QWidget
{
    Q_OBJECT

public:
    /// @param parent Viewer over which the panel is shown, and which it is centered in.
    explicit ResumePromptWidget(QWidget* parent);

    /// Shows the panel with a question and the texts of its two buttons.
    void ask(const QString& question, const QString& acceptText, const QString& declineText);

    /// Hides the panel without answering.
    void dismiss();

signals:
    void accepted();
    void declined();

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void answer(bool isAccepted);
    void reposition();

    QLabel* questionLabel_{nullptr};
    QPushButton* acceptButton_{nullptr};
    QPushButton* declineButton_{nullptr};
};

} // namespace fluvel
