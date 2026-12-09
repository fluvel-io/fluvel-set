// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

/**
 * @file dialog_utils.hpp
 * @brief Plumbing shared by the dialogs: saved geometry, dialog buttons and settings tabs.
 */

#pragma once

#include <QSize>
#include <QString>

#include <functional>

class QDialog;
class QDialogButtonBox;
class QWidget;

namespace fluvel
{

class AnimatedTabWidget;

namespace dialog_utils
{

/**
 * @brief Restores the geometry saved under @p key.
 *
 * When nothing was saved yet, the widget is resized to @p defaultSize, if it is valid.
 */
void restoreGeometry(QWidget* widget, const QString& key, const QSize& defaultSize = QSize());

/// Saves the geometry of @p widget under @p key.
void saveGeometry(const QWidget* widget, const QString& key);

/**
 * @brief Removes the icons of the dialog buttons in an AppImage.
 *
 * AppImage may use inconsistent platform dialog icons: text-only buttons give a cleaner
 * cross-platform UI. Does nothing elsewhere.
 */
void useTextOnlyButtonsInAppImage(QDialogButtonBox* buttons);

/**
 * @brief Creates the OK, Cancel and Restore Defaults buttons of a settings dialog.
 *
 * OK and Cancel are connected to QDialog::accept() and QDialog::reject() (so to their
 * overrides), Restore Defaults to @p restoreDefaults.
 */
QDialogButtonBox* createSettingsButtons(QDialog* dialog, std::function<void()> restoreDefaults);

/// Creates the tab widget of a settings dialog: document mode, no scroll buttons, no elision.
AnimatedTabWidget* createSettingsTabs(QWidget* parent);

} // namespace dialog_utils

} // namespace fluvel
