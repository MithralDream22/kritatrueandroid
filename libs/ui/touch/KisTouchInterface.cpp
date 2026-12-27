/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisTouchInterface.h"

#include <QAction>

#include <QHBoxLayout>
#include <QMenuBar>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>

#include <klocalizedstring.h>
#include <ktoolbar.h>

#include <kis_signal_compressor.h>

#include "KisActionCatalog.h"
#include "KisActionFinder.h"
#include "KisControllerEditor.h"
#include "KisGamepadManager.h"
#include "KisMainWindow.h"
#include "KisPenStore.h"
#include "KisPenTray.h"
#include "KisPensPanel.h"
#include "KisTouchMenus.h"
#include "KisTouchPanels.h"
#include "KisTouchSideBars.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "KisWorkspacePanel.h"
#include "kis_action.h"
#include "kis_action_manager.h"
#include "kis_canvas_resource_provider.h"
#include "kis_config.h"

namespace
{
const char wasVisible[] = "touchInterfaceWasVisible";

QByteArray fromConfig(const QString &text)
{
    return QByteArray::fromBase64(text.toLatin1());
}

QString toConfig(const QByteArray &state)
{
    return QString::fromLatin1(state.toBase64());
}
}

KisTouchInterface::KisTouchInterface(KisMainWindow *window, QStackedWidget *canvasArea)
    : QWidget(window)
    , m_window(window)
    , m_canvasArea(canvasArea)
    , m_layout(new QHBoxLayout(this))
    , m_menus(new KisTouchMenus(window))
    , m_refreshCompressor(new KisSignalCompressor(20, KisSignalCompressor::POSTPONE, this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    m_layout->addWidget(canvasArea);

    KisConfig cfg(true);
    m_penTray = cfg.readEntry("TouchPenTray", false);
    m_thinGrips = cfg.readEntry("TouchThinGrips", false);
    m_leftHanded = cfg.readEntry("TouchLeftHanded", false);
    connect(m_refreshCompressor, SIGNAL(timeout()), SLOT(refresh()));
    KisGamepadManager::instance(); // controllers work in both interfaces
}

KisTouchInterface::~KisTouchInterface()
{
}

QStringList KisTouchInterface::workspaceParts()
{
    return KisConfig(true).readList<QString>("TouchWorkspaceParts", {"pens", "tools", "controller", "hand"});
}

void KisTouchInterface::setWorkspaceParts(const QStringList &parts)
{
    KisConfig(false).writeList("TouchWorkspaceParts", parts);
}

void KisTouchInterface::createActions()
{
    KisActionManager *actionManager = m_window->viewManager()->actionManager();
    auto addAction = [&](const char *name, auto slot) {
        KisAction *action = actionManager->createAction(QLatin1String(name));
        connect(action, &QAction::triggered, this, slot);
        return action;
    };
    KisAction *toggle = addAction("touch_interface", [this](bool on) { setActive(on); });
    connect(this, &KisTouchInterface::sigActiveChanged, toggle, &QAction::setChecked);
    addAction("touch_pen_tray", [this](bool on) { setPenTray(on); })->setChecked(m_penTray);
    addAction("touch_thin_grips", [this](bool on) { setThinGrips(on); })->setChecked(m_thinGrips);
    addAction("touch_left_handed", [this](bool on) { setLeftHanded(on); })->setChecked(m_leftHanded);
    addAction("touch_finder", [this]() { KisActionFinder::open(m_window); });
    addAction("touch_controller", [this]() { KisControllerEditor::open(m_window); });
    addAction("touch_workspaces", [this]() { KisWorkspacePanel::openManager(m_window); });

    // These need the side bars
    auto addBarAction = [&](const char *name, auto callback) {
        KisAction *action = addAction(name, [this, callback]() {
            if (m_active) {
                callback(m_bars);
            }
        });
        action->setEnabled(false);
        connect(this, &KisTouchInterface::sigActiveChanged, action, &QAction::setEnabled);
    };
    addBarAction("touch_side_bars", [](KisTouchSideBars *bars) { bars->toggleAll(); });
    addBarAction("touch_panels", [](KisTouchSideBars *bars) { bars->openEditor(); });
    addBarAction("touch_menu", [](KisTouchSideBars *bars) { bars->toggle("menu"); });
    addBarAction("touch_tools", [](KisTouchSideBars *bars) { bars->toggle("tools"); });
    addBarAction("touch_pens", [](KisTouchSideBars *bars) { bars->toggle("pens"); });
}

void KisTouchInterface::initialize()
{
    connect(m_canvasArea, SIGNAL(currentChanged(int)), m_refreshCompressor, SLOT(start()));
    connect(m_window, SIGNAL(activeViewChanged()), m_refreshCompressor, SLOT(start()));
    connect(m_window, SIGNAL(restoringDone()), m_refreshCompressor, SLOT(start()));
    connect(m_window, SIGNAL(themeChanged()), SLOT(updateStyle()));
    if (QAction *canvasOnly = KisActionCatalog::action(m_window, "view_show_canvas_only")) {
        connect(canvasOnly, SIGNAL(toggled(bool)), m_refreshCompressor, SLOT(start()));
    }
    if (QAction *dockers = KisActionCatalog::action(m_window, "view_toggledockers")) {
        connect(dockers, &QAction::triggered, this, [this]() {
            if (m_active) {
                m_bars->toggleAll();
            }
        });
    }
    KisCanvasResourceProvider *provider = m_window->viewManager()->canvasResourceProvider();
    connect(provider, SIGNAL(sigSavingWorkspace(KisWorkspaceResourceSP)), SLOT(slotSavingWorkspace(KisWorkspaceResourceSP)));
    connect(provider, SIGNAL(sigLoadingWorkspace(KisWorkspaceResourceSP)), SLOT(slotLoadingWorkspace(KisWorkspaceResourceSP)));

    // Before the first time, the window is as the user knows it from Krita.
    KisConfig cfg(true);
    m_classicState = fromConfig(cfg.readEntry("ClassicWindowState", QString()));
    if (m_classicState.isEmpty()) {
        m_classicState = fromConfig(m_window->windowStateConfig().readEntry("State", QString()));
    }
    setActive(cfg.readEntry("TouchInterface", true));
}

bool KisTouchInterface::canvasShown() const
{
    return m_canvasArea->currentIndex() == 1;
}

void KisTouchInterface::createParts()
{
    m_bars = new KisTouchSideBars(m_window, this);
    m_bars->setLeftHanded(m_leftHanded);
    m_bars->setThinGrips(m_thinGrips);
    connect(m_bars, &KisTouchSideBars::sigLayoutChanged, this, &KisTouchInterface::place);
    connect(m_bars, &KisTouchSideBars::sigLeaveCanvasOnly, this,
            [this]() { KisActionCatalog::run(m_window, "view_show_canvas_only"); });

    m_pens = new KisPenTray(m_window, this);
    connect(m_pens, &KisPenTray::sigSizeChanged, this, &KisTouchInterface::place);
    connect(m_pens, &KisPenTray::sigSettingsWanted, this, [this]() { m_bars->toggle("pens"); });
}

void KisTouchInterface::setActive(bool active)
{
    if (active == m_active) {
        Q_EMIT sigActiveChanged(active);
        return;
    }
    KisConfig(false).writeEntry("TouchInterface", active);

    if (active) {
        if (!m_bars) {
            createParts();
        }
        if (canvasShown() || m_classicState.isEmpty()) {
            // Comes back when the touch interface is switched off
            m_classicState = m_window->saveState();
        }
        KisConfig(false).writeEntry("ClassicWindowState", toConfig(m_classicState));
        m_window->menuBar()->setProperty(wasVisible, true);
        Q_FOREACH (KisToolBar *toolBar, m_window->findChildren<KisToolBar *>()) {
            toolBar->setProperty(wasVisible, !toolBar->isHidden());
        }
        m_bars->takeDockers();
        m_active = true;
    } else {
        m_active = false;
        m_bars->giveDockersBack();
        KConfigGroup(m_window->windowStateConfig()).writeEntry("State", toConfig(m_classicState));
        m_window->menuBar()->show();
        Q_FOREACH (KisToolBar *toolBar, m_window->findChildren<KisToolBar *>()) {
            if (canvasShown() || toolBar->objectName() == QLatin1String("mainToolBar")) {
                toolBar->setVisible(toolBar->property(wasVisible).toBool());
            }
        }
        if (canvasShown()) {
            m_window->restoreWorkspaceState(m_classicState);
            m_window->statusBar()->setVisible(KisConfig(true).showStatusBar());
        }
    }
    m_menus->setActive(active);
    refresh();
    Q_EMIT sigActiveChanged(active);
}

QByteArray KisTouchInterface::classicState() const
{
    return m_active ? m_classicState : m_window->saveState();
}

void KisTouchInterface::setClassicState(const QByteArray &state)
{
    if (m_active) {
        m_bars->setClassicState(state);
    }
}

void KisTouchInterface::refresh()
{
    if (!m_bars) {
        return;
    }
    QAction *canvasOnly = KisActionCatalog::action(m_window, "view_show_canvas_only");
    const bool canvas = canvasShown();
    const KisTouchSideBars::Mode mode = !m_active        ? KisTouchSideBars::Off
        : !canvas                                         ? KisTouchSideBars::MenuOnly
        : canvasOnly && canvasOnly->isChecked()           ? KisTouchSideBars::CanvasOnly
                                                          : KisTouchSideBars::Normal;
    m_bars->setMode(mode);
    m_pens->setVisible(mode == KisTouchSideBars::Normal && m_penTray);

    if (m_active) {
        m_window->menuBar()->hide();
        m_window->statusBar()->hide();
        Q_FOREACH (KisToolBar *toolBar, m_window->findChildren<KisToolBar *>()) {
            toolBar->hide();
        }
    }
    place();
}

void KisTouchInterface::place()
{
    if (!m_bars) {
        return;
    }
    const QRect canvas = m_bars->arrange(rect()); // hides all when it is off
    m_layout->setContentsMargins(canvas.left(), 0, width() - 1 - canvas.right(), 0);
    if (m_pens->isVisible()) {
        // Beside the open bars, or below them if a few pens don't fit there
        const QRect space = m_bars->freeArea().width() >= 280 ? m_bars->freeArea() : canvas;
        const QSize size = m_pens->sizeFor(space.width() - 24);
        m_pens->setGeometry(QRect(QPoint(space.center().x() - size.width() / 2, canvas.bottom() - size.height() - 11), size));
        m_pens->stackUnder(m_bars->lowestPart());
    }
}

void KisTouchInterface::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    place();
}

void KisTouchInterface::updateStyle()
{
    if (m_bars) {
        m_bars->updateStyle();
    }
}

void KisTouchInterface::setPenTray(bool shown)
{
    if (m_penTray != shown) {
        m_penTray = shown;
        KisConfig(false).writeEntry("TouchPenTray", shown);
        if (QAction *action = KisActionCatalog::action(m_window, "touch_pen_tray")) {
            action->setChecked(shown);
        }
        refresh();
    }
}

void KisTouchInterface::setThinGrips(bool thinGrips)
{
    if (m_thinGrips != thinGrips) {
        m_thinGrips = thinGrips;
        KisConfig(false).writeEntry("TouchThinGrips", thinGrips);
        if (QAction *action = KisActionCatalog::action(m_window, "touch_thin_grips")) {
            action->setChecked(thinGrips);
        }
        if (m_bars) {
            m_bars->setThinGrips(thinGrips);
        }
    }
}

void KisTouchInterface::setLeftHanded(bool leftHanded)
{
    if (m_leftHanded != leftHanded) {
        m_leftHanded = leftHanded;
        KisConfig(false).writeEntry("TouchLeftHanded", leftHanded);
        if (QAction *action = KisActionCatalog::action(m_window, "touch_left_handed")) {
            action->setChecked(leftHanded);
        }
        if (m_bars) {
            m_bars->setLeftHanded(leftHanded);
        }
    }
}

void KisTouchInterface::slotSavingWorkspace(KisWorkspaceResourceSP workspace)
{
    const QStringList parts = workspaceParts();
    KisGamepadManager *gamepad = KisGamepadManager::instance();
    auto store = [&](bool wanted, const char *key, const QString &value) {
        if (wanted) {
            workspace->setProperty(QLatin1String(key), value);
        } else {
            workspace->removeProperty(QLatin1String(key));
        }
    };
    const QString lineBreak = QStringLiteral("\n");
    store(m_active, "touch/sideBars", m_active ? m_bars->state() : QString());
    store(parts.contains("pens"), "touch/pens", KisPenStore::instance()->pens().join(lineBreak));
    store(parts.contains("tools") && m_bars, "touch/tools", m_bars ? m_bars->toolsPanel()->items().join(lineBreak) : QString());
    store(parts.contains("controller"), "touch/controllerName", gamepad->currentLayoutName());
    store(parts.contains("controller"), "touch/controller", KisGamepadManager::serialize(gamepad->layout()));
    store(parts.contains("hand"), "touch/penTray", m_penTray ? "1" : "0");
    store(parts.contains("hand"), "touch/thinGrips", m_thinGrips ? "1" : "0");
    store(parts.contains("hand"), "touch/leftHanded", m_leftHanded ? "1" : "0");
}

void KisTouchInterface::slotLoadingWorkspace(KisWorkspaceResourceSP workspace)
{
    // Workspaces from before, or saved without a part, leave that part alone.
    if (m_active) {
        const QString bars = workspace->getString("touch/sideBars");
        bars.isEmpty() ? m_bars->setClassicState(workspace->dockerState()) : m_bars->setState(bars);
    }
    const QString pens = workspace->getString("touch/pens");
    if (!pens.isEmpty()) {
        KisPenStore::instance()->setPens(pens.split(QLatin1Char('\n')));
    }
    const QString tools = workspace->getString("touch/tools");
    if (!tools.isEmpty() && m_bars) {
        m_bars->toolsPanel()->setItems(tools.split(QLatin1Char('\n')));
    }
    const QString controllerName = workspace->getString("touch/controllerName");
    if (!controllerName.isEmpty()) {
        KisGamepadManager *gamepad = KisGamepadManager::instance();
        const bool known = gamepad->layoutNames().contains(controllerName);
        gamepad->setCurrentLayoutName(controllerName);
        if (!known) {
            gamepad->setLayout(KisGamepadManager::deserialize(workspace->getString("touch/controller")));
        }
    }
    if (workspace->hasProperty("touch/leftHanded")) {
        setLeftHanded(workspace->getString("touch/leftHanded") == QLatin1String("1"));
    }
    if (workspace->hasProperty("touch/penTray")) {
        setPenTray(workspace->getString("touch/penTray") == QLatin1String("1"));
        setThinGrips(workspace->getString("touch/thinGrips") == QLatin1String("1"));
    }
    m_refreshCompressor->start();
    Q_EMIT sigWorkspaceChanged();
}
