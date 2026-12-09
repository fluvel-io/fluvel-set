// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "dialog_utils.hpp"

#include "animated_tab_widget.hpp"

#include <QAbstractButton>
#include <QDialog>
#include <QDialogButtonBox>
#include <QIcon>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>

namespace fluvel::dialog_utils
{

void restoreGeometry(QWidget* widget, const QString& key, const QSize& defaultSize)
{
    const QSettings settings;

    if (settings.contains(key))
        widget->restoreGeometry(settings.value(key).toByteArray());
    else if (defaultSize.isValid())
        widget->resize(defaultSize);
}

void saveGeometry(const QWidget* widget, const QString& key)
{
    QSettings settings;
    settings.setValue(key, widget->saveGeometry());
}

void useTextOnlyButtonsInAppImage(QDialogButtonBox* buttons)
{
#ifdef Q_OS_LINUX
    if (!qEnvironmentVariableIsSet("APPIMAGE"))
        return;

    const auto list = buttons->buttons();

    for (QAbstractButton* button : list)
        button->setIcon(QIcon());
#else
    static_cast<void>(buttons);
#endif
}

QDialogButtonBox* createSettingsButtons(QDialog* dialog, std::function<void()> restoreDefaults)
{
    auto* buttons = new QDialogButtonBox(dialog);
    buttons->addButton(QDialogButtonBox::Ok);
    buttons->addButton(QDialogButtonBox::Cancel);
    buttons->addButton(QDialogButtonBox::RestoreDefaults);

    useTextOnlyButtonsInAppImage(buttons);

    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked,
                     dialog, std::move(restoreDefaults));

    return buttons;
}

AnimatedTabWidget* createSettingsTabs(QWidget* parent)
{
    auto* tabs = new AnimatedTabWidget(parent);

    tabs->setDocumentMode(true);
    tabs->setUsesScrollButtons(false);

    QTabBar* tabBar = tabs->tabBar();
    tabBar->setExpanding(false);
    tabBar->setUsesScrollButtons(false);
    tabBar->setElideMode(Qt::ElideNone);

    return tabs;
}

} // namespace fluvel::dialog_utils
