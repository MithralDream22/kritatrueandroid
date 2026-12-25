/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOUCH_INTERFACE_H
#define KIS_TOUCH_INTERFACE_H

#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <kis_workspace_resource.h>
#include <kritaui_export.h>

class QGridLayout;
class QLabel;
class QStackedWidget;
class QToolButton;
class KisMainWindow;
class KisPenTray;
class KisSignalCompressor;
class KisTouchCanvasControls;
class KisTouchToolRail;

/**
 * The interface made for hands and pen: a bar on top, tools at one side,
 * brush size and opacity floating over the canvas and the pens in a tray or a
 * strip. It wraps the main window's canvas area and hides the menu bar and
 * the tool bars; everything in them stays reachable through the menu button
 * and the finder. The dockers are Krita's own.
 *
 * It is the default on Android and works the same with a mouse, so it can be
 * used on the desktop, too. Switching it off brings the classic window back
 * as it was.
 */
class KRITAUI_EXPORT KisTouchInterface : public QWidget
{
    Q_OBJECT
public:
    /// @p canvasArea is the stack of the welcome page (0) and the documents (1).
    KisTouchInterface(KisMainWindow *window, QStackedWidget *canvasArea);
    ~KisTouchInterface() override;

    /// Registers the actions, before the window builds its menus from them.
    void createActions();

    /// Creates the parts that need the window's actions. Call once the window's menus exist.
    void initialize();

    bool isActive() const { return m_active; }

    bool pensAtSide() const { return m_pensAtSide; }
    bool leftHanded() const { return m_leftHanded; }

    /// Which parts besides the panels go into a saved workspace: pens, tools, controller, hand.
    static QStringList workspaceParts();
    static void setWorkspaceParts(const QStringList &parts);

public Q_SLOTS:
    void setActive(bool active);
    void setPensAtSide(bool side);
    void setLeftHanded(bool leftHanded);

    /// Hides what the main window brought back, call after restoring its state.
    void refresh();

    void openMenu();

Q_SIGNALS:
    void sigActiveChanged(bool active);
    void sigWorkspaceChanged();

protected:
    void resizeEvent(QResizeEvent *event) override;

private Q_SLOTS:
    void updateTitle();
    void updateStyle();
    void slotSavingWorkspace(KisWorkspaceResourceSP workspace);
    void slotLoadingWorkspace(KisWorkspaceResourceSP workspace);

private:
    void createTopBar();
    void arrange();
    void arrangeDockers();
    void placeFloating();
    bool canvasShown() const;

private:
    KisMainWindow *m_window;
    QStackedWidget *m_canvasArea;
    QGridLayout *m_layout;
    QWidget *m_topBar {nullptr};
    QToolButton *m_menuButton {nullptr};
    QToolButton *m_homeButton {nullptr};
    QToolButton *m_workspaceButton {nullptr};
    QToolButton *m_leaveCanvasOnly {nullptr};
    QList<QWidget *> m_canvasButtons;
    QLabel *m_title {nullptr};
    KisTouchToolRail *m_rail {nullptr};
    KisPenTray *m_pens {nullptr};
    KisTouchCanvasControls *m_controls {nullptr};
    KisSignalCompressor *m_refreshCompressor;
    bool m_active {false};
    bool m_pensAtSide {false};
    bool m_leftHanded {false};
};

#endif
