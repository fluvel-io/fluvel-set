// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QObject>
#include <QString>

#include <functional>
#include <vector>

class QAction;
class QMenu;

namespace fluvel
{

/**
 * @brief How an entry of the recent files menu is shown.
 */
struct RecentEntryView
{
    QString text;      ///< Text of the menu item.
    QString statusTip; ///< Text shown in the status bar when the item is hovered.
};

/**
 * @brief Recent files part of a menu.
 *
 * Appends to a menu a separator, one item per recent entry (most recent first) and an item that
 * clears the list. The entries are stored in QSettings under the given key.
 *
 * An entry is a string the menu does not interpret: a window can store a path, or a path with
 * what is needed to open it. Choosing an item emits entryChosen() with the entry.
 */
class RecentFilesMenu : public QObject
{
    Q_OBJECT

public:
    /// Describes how an entry is shown.
    using Describer = std::function<RecentEntryView(const QString& entry)>;

    /**
     * @brief Appends the recent files to a menu.
     *
     * @param menu Menu that receives the items (the items already in it are kept before).
     * @param settingsKey Key of the QSettings that stores the entries.
     * @param maxEntries Maximum number of entries kept.
     * @param clearText Text of the item that clears the list (translated by the caller).
     * @param parent Parent object.
     */
    RecentFilesMenu(QMenu* menu, const QString& settingsKey, qsizetype maxEntries,
                    const QString& clearText, QObject* parent = nullptr);

    /**
     * @brief Sets how the entries are shown.
     *
     * By default an entry is a path: its text is the file name and its status tip the path.
     */
    void setDescriber(Describer describer);

    /// Puts an entry first in the list (an entry already there moves to the first place).
    void add(const QString& entry);

    /// Reads the entries again: another menu may have changed the list since it was shown.
    void refresh();

signals:
    /// Emitted when the user chooses a recent entry.
    void entryChosen(const QString& entry);

private:
    void clear();

    QString settingsKey_;
    qsizetype maxEntries_;
    Describer describer_;

    QAction* separator_{nullptr};
    std::vector<QAction*> entryActions_;
    QAction* clearAct_{nullptr};
};

} // namespace fluvel
