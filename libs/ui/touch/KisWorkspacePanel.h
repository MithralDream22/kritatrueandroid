/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_WORKSPACE_PANEL_H
#define KIS_WORKSPACE_PANEL_H

#include <QWidget>

#include <KoResource.h>
#include <kritaui_export.h>

class QVBoxLayout;
class KisMainWindow;

/**
 * The saved workspaces: a short list for switching between them, and the same
 * list with everything needed to look after them.
 */
class KRITAUI_EXPORT KisWorkspacePanel : public QWidget
{
    Q_OBJECT
public:
    KisWorkspacePanel(KisMainWindow *window, bool managing, QWidget *parent);

    static void openQuickList(KisMainWindow *window, QWidget *anchor);
    static void openManager(KisMainWindow *window);

    /// Name of the workspace that was switched to last.
    static QString currentName();
    static QString displayName(const QString &name);

    /// Saves the window as it is now, as a new workspace or over the one with that name.
    static void save(KisMainWindow *window, const QString &name);
    static void switchTo(KisMainWindow *window, const QString &name);

Q_SIGNALS:
    void closeRequested();

private:
    void rebuild();
    void addRow(QVBoxLayout *layout, KoResourceSP workspace);
    void openRowMenu(KoResourceSP workspace, QWidget *anchor);

private:
    KisMainWindow *m_window;
    bool m_managing;
    QVBoxLayout *m_layout;
};

#endif
