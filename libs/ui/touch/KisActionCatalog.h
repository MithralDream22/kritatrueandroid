/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_ACTION_CATALOG_H
#define KIS_ACTION_CATALOG_H

#include <QIcon>
#include <QKeySequence>
#include <QString>
#include <QStringList>
#include <QVector>

#include <kritaui_export.h>

class QAction;
class KisMainWindow;

/**
 * Everything the user can start from a button, a finder or a menu, in one
 * searchable list: Krita's actions and tools, the canvas actions that last
 * as long as a button is held, saved workspaces and pens.
 *
 * Entries are named by an id that is stable between sessions:
 *  - "edit_undo", "KritaShape/KisToolBrush": an action by its object name
 *  - "hold:pan": a canvas action that lasts while a button is held
 *  - "workspace:Name", "pen:Name": a saved workspace or brush preset
 *  - "panel:History": a panel in the side bars or one of Krita's dockers
 */
namespace KisActionCatalog
{

struct KRITAUI_EXPORT Entry {
    QString id;
    QString text;
    QString category;
    QString hint;
    QIcon icon;
    QKeySequence shortcut;
    bool isHold {false};
};

/// All entries, sorted by category and text. Presets are only added on request, there are hundreds.
KRITAUI_EXPORT QVector<Entry> entries(KisMainWindow *window, bool withHoldActions, bool withPens);

/// The categories of @p entries in display order.
KRITAUI_EXPORT QStringList categories(const QVector<Entry> &entries);

/// One entry by id; its text is empty when nothing goes by that id.
KRITAUI_EXPORT Entry entry(KisMainWindow *window, const QString &id);

/// The action of the main window with the object name @p id, or null.
KRITAUI_EXPORT QAction *action(KisMainWindow *window, const QString &id);

/// Runs an entry that is not a hold action. Returns false if it could not run right now.
KRITAUI_EXPORT bool run(KisMainWindow *window, const QString &id);

/**
 * How well an entry fits the search, 0 for not at all. Words match in any
 * order, hyphens and accelerator marks are ignored.
 */
KRITAUI_EXPORT int matchScore(const Entry &entry, const QString &search);

KRITAUI_EXPORT bool isHoldAction(const QString &id);

/// True for actions that are useful to repeat while a button stays down, such as undo.
KRITAUI_EXPORT bool isRepeatable(const QString &id);
}

#endif
