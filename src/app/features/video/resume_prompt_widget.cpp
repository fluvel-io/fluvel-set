// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "resume_prompt_widget.hpp"
#include "qcolor_utils.hpp"
#include "ui_theme.hpp"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace fluvel
{

ResumePromptWidget::ResumePromptWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName("resumePrompt");
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::StrongFocus);

    // The same panel as the full screen bar.
    setStyleSheet(QString(R"(
#resumePrompt {
    background-color: rgba(32,36,42,210);
    border-radius: 16px;
}

QLabel {
    color: %1;
}

QPushButton {
    color: %1;
    background-color: %2;
    border: none;
    border-radius: %3px;
    padding: 4px 18px;
    min-height: 30px;
}

QPushButton:hover {
    background-color: %4;
}

QPushButton#acceptButton {
    background-color: %5;
}

QPushButton#acceptButton:hover {
    background-color: %6;
}
)")
                      .arg(qcolor_utils::rgba(ui::kTextColor),
                           qcolor_utils::rgba(ui::kControlBackground))
                      .arg(ui::kControlRadius)
                      .arg(qcolor_utils::rgba(ui::kControlHover),
                           qcolor_utils::rgba(ui::kAccentColor),
                           qcolor_utils::rgba(ui::kAccentHoverColor)));

    questionLabel_ = new QLabel;
    questionLabel_->setAlignment(Qt::AlignCenter);

    QFont font = questionLabel_->font();
    font.setBold(true);
    questionLabel_->setFont(font);

    acceptButton_ = new QPushButton;
    acceptButton_->setObjectName("acceptButton");

    declineButton_ = new QPushButton;

    // The keys are handled by the panel, not by the buttons.
    acceptButton_->setFocusPolicy(Qt::NoFocus);
    declineButton_->setFocusPolicy(Qt::NoFocus);
    acceptButton_->setCursor(Qt::PointingHandCursor);
    declineButton_->setCursor(Qt::PointingHandCursor);

    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(ui::kControlSpacing);
    buttons->addWidget(acceptButton_);
    buttons->addWidget(declineButton_);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 16, 24, 16);
    layout->setSpacing(12);
    layout->addWidget(questionLabel_);
    layout->addLayout(buttons);

    connect(acceptButton_, &QPushButton::clicked, this,
            [this]
            {
                answer(true);
            });

    connect(declineButton_, &QPushButton::clicked, this,
            [this]
            {
                answer(false);
            });

    // Stays centered when the viewer is resized.
    if (parent)
        parent->installEventFilter(this);

    hide();
}

void ResumePromptWidget::ask(const QString& question, const QString& acceptText,
                             const QString& declineText)
{
    questionLabel_->setText(question);
    acceptButton_->setText(acceptText);
    declineButton_->setText(declineText);

    // Shown first: the style sheet (padding, minimum heights) is applied to the widgets when they
    // are polished, and the size of the panel is only right after that.
    show();
    reposition();
    raise();
    setFocus();
}

void ResumePromptWidget::dismiss()
{
    hide();
}

bool ResumePromptWidget::event(QEvent* event)
{
    // Enter and Escape are shortcuts of the window: the panel claims them while it is shown.
    if (event->type() == QEvent::ShortcutOverride)
    {
        const auto* keyEvent = static_cast<QKeyEvent*>(event);

        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter ||
            keyEvent->key() == Qt::Key_Escape)
        {
            event->accept();
            return true;
        }
    }

    return QWidget::event(event);
}

void ResumePromptWidget::keyPressEvent(QKeyEvent* event)
{
    switch (event->key())
    {
        case Qt::Key_Return:
        case Qt::Key_Enter:
            answer(true);
            break;

        case Qt::Key_Escape:
            answer(false);
            break;

        default:
            QWidget::keyPressEvent(event);
            break;
    }
}

bool ResumePromptWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == parentWidget() && event->type() == QEvent::Resize && isVisible())
        reposition();

    return QWidget::eventFilter(watched, event);
}

void ResumePromptWidget::answer(bool isAccepted)
{
    hide();

    if (isAccepted)
        emit accepted();
    else
        emit declined();
}

void ResumePromptWidget::reposition()
{
    layout()->activate();
    adjustSize();

    if (const QWidget* parent = parentWidget())
        move((parent->width() - width()) / 2, (parent->height() - height()) / 2);
}

} // namespace fluvel
