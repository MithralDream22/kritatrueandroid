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

class QHBoxLayout;
class QStackedWidget;
class KisMainWindow;
class KisPenTray;
class KisSignalCompressor;
class KisTouchMenus;
class KisTouchSideBars;

/**
 * The interface made for hands and pen: two bars that slide in from the sides
 * with everything in them, and strips of icons, or thin grips, that open them.
 * It wraps the main window's canvas area and hides the menu bar, the tool bars
 * and the docking of panels; all of it stays reachable through the side bars.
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

    /// The pens are also in a tray at the bottom of the canvas.
    bool penTray() const { return m_penTray; }
    /// Closed side bars leave thin grips instead of strips of icons.
    bool thinGrips() const { return m_thinGrips; }
    bool leftHanded() const { return m_leftHanded; }

    /// Which parts besides the panels go into a saved workspace: pens, tools, controller, hand.
    static QStringList workspaceParts();
    static void setWorkspaceParts(const QStringList &parts);

    /// The window state for the classic interface, as workspaces and the configuration keep it.
    QByteArray classicState() const;
    /// Fits the side bars to a window state from the classic interface.
    void setClassicState(const QByteArray &state);

    KisTouchSideBars *sideBars() const { return m_bars; }

public Q_SLOTS:
    void setActive(bool active);
    void setPenTray(bool shown);
    void setThinGrips(bool thinGrips);
    void setLeftHanded(bool leftHanded);

    /// Hides what the main window brought back, call after restoring its state.
    void refresh();

Q_SIGNALS:
    void sigActiveChanged(bool active);
    void sigWorkspaceChanged();

protected:
    void resizeEvent(QResizeEvent *event) override;

private Q_SLOTS:
    void updateStyle();
    void slotSavingWorkspace(KisWorkspaceResourceSP workspace);
    void slotLoadingWorkspace(KisWorkspaceResourceSP workspace);

private:
    void createParts();
    void place();
    bool canvasShown() const;

private:
    KisMainWindow *m_window;
    QStackedWidget *m_canvasArea;
    QHBoxLayout *m_layout;
    KisTouchSideBars *m_bars {nullptr};
    KisTouchMenus *m_menus;
    KisPenTray *m_pens {nullptr};
    KisSignalCompressor *m_refreshCompressor;
    QByteArray m_classicState;
    bool m_active {false};
    bool m_penTray {false};
    bool m_thinGrips {false};
    bool m_leftHanded {false};
};

#endif
