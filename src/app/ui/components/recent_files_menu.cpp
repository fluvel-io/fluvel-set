// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "recent_files_menu.hpp"

#include "file_utils.hpp"
#include "icon_loader.hpp"

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QSettings>

#include <algorithm>

namespace fluvel
{

RecentFilesMenu::RecentFilesMenu(QMenu* menu, const QString& settingsKey, qsizetype maxEntries,
                                 const QString& clearText, QObject* parent)
    : QObject(parent)
    , settingsKey_(settingsKey)
    , maxEntries_(std::max<qsizetype>(maxEntries, 0))
    , describer_(
          [](const QString& entry)
          {
              return RecentEntryView{QStringLiteral("&%1").arg(file_utils::strippedName(entry)),
                                     entry};
          })
{
    const QIcon recentIcon = il::loadIcon(QIcon::ThemeIcon::DocumentOpenRecent,
                                          ":/icons/file/document-open-recent-symbolic.svg");

    separator_ = menu->addSeparator();

    entryActions_.reserve(static_cast<std::size_t>(maxEntries_));

    for (qsizetype i = 0; i < maxEntries_; ++i)
    {
        auto* act = new QAction(this);
        act->setVisible(false);
        act->setIcon(recentIcon);

        connect(act, &QAction::triggered, this,
                [this, act]()
                {
                    const QString entry = act->data().toString();

                    if (!entry.isEmpty())
                        emit entryChosen(entry);
                });

        menu->addAction(act);
        entryActions_.push_back(act);
    }

    clearAct_ = new QAction(clearText, this);
    clearAct_->setIcon(il::loadIcon(QIcon::ThemeIcon::EditClear,
                                    ":/icons/actions/edit-clear-history-symbolic.svg"));

    connect(clearAct_, &QAction::triggered, this, &RecentFilesMenu::clear);

    menu->addAction(clearAct_);

    refresh();
}

void RecentFilesMenu::setDescriber(Describer describer)
{
    if (!describer)
        return;

    describer_ = std::move(describer);
    refresh();
}

void RecentFilesMenu::add(const QString& entry)
{
    if (entry.isEmpty())
        return;

    QSettings settings;
    QStringList entries = settings.value(settingsKey_).toStringList();

    entries.removeAll(entry);
    entries.prepend(entry);

    while (entries.size() > maxEntries_)
        entries.removeLast();

    settings.setValue(settingsKey_, entries);

    refresh();
}

void RecentFilesMenu::clear()
{
    QSettings settings;
    settings.setValue(settingsKey_, QStringList());

    refresh();
}

void RecentFilesMenu::refresh()
{
    QSettings settings;
    const QStringList entries = settings.value(settingsKey_).toStringList();

    const qsizetype shown = std::min<qsizetype>(entries.size(), maxEntries_);

    // Hide all the items, then show only the available entries.
    for (QAction* act : entryActions_)
        act->setVisible(false);

    for (qsizetype i = 0; i < shown; ++i)
    {
        const QString& entry = entries[i];
        const RecentEntryView view = describer_(entry);

        QAction* act = entryActions_[static_cast<std::size_t>(i)];

        act->setText(view.text);
        act->setData(entry);
        act->setStatusTip(view.statusTip);
        act->setVisible(true);
    }

    separator_->setVisible(shown > 0);
    clearAct_->setVisible(!entries.isEmpty());
}

} // namespace fluvel
