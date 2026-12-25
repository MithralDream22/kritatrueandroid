/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisTouchInterface.h"

#include <QAction>
#include <QDockWidget>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>

#include <klocalizedstring.h>
#include <ktoolbar.h>

#include <kis_icon_utils.h>
#include <kis_signal_compressor.h>

#include "KisActionCatalog.h"
#include "KisActionFinder.h"
#include "KisControllerEditor.h"
#include "KisDocument.h"
#include "KisGamepadManager.h"
#include "KisMainWindow.h"
#include "KisPenStore.h"
#include "KisPenTray.h"
#include "KisTouchToolRail.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "KisWorkspacePanel.h"
#include "kis_action.h"
#include "kis_action_manager.h"
#include "kis_canvas_resource_provider.h"
#include "kis_config.h"

namespace
{
const int topRow = 0;
const int canvasRow = 1;
const int trayRow = 2;
const char wasVisible[] = "touchInterfaceWasVisible";
}

KisTouchInterface::KisTouchInterface(KisMainWindow *window, QStackedWidget *canvasArea)
    : QWidget(window)
    , m_window(window)
    , m_canvasArea(canvasArea)
    , m_layout(new QGridLayout(this))
    , m_refreshCompressor(new KisSignalCompressor(20, KisSignalCompressor::POSTPONE, this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    m_layout->setColumnStretch(1, 1);
    m_layout->setRowStretch(canvasRow, 1);
    m_layout->addWidget(canvasArea, canvasRow, 1);

    KisConfig cfg(true);
    m_pensAtSide = cfg.readEntry("TouchPensAtSide", false);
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
    KisAction *side = addAction("touch_pens_at_side", [this](bool on) { setPensAtSide(on); });
    side->setChecked(m_pensAtSide);
    KisAction *hand = addAction("touch_left_handed", [this](bool on) { setLeftHanded(on); });
    hand->setChecked(m_leftHanded);
    addAction("touch_finder", [this]() { KisActionFinder::open(m_window); });
    addAction("touch_controller", [this]() { KisControllerEditor::open(m_window); });
    addAction("touch_workspaces", [this]() { KisWorkspacePanel::openManager(m_window); });
}

void KisTouchInterface::initialize()
{
    connect(m_canvasArea, SIGNAL(currentChanged(int)), m_refreshCompressor, SLOT(start()));
    connect(m_window, SIGNAL(activeViewChanged()), m_refreshCompressor, SLOT(start()));
    connect(m_window, SIGNAL(restoringDone()), m_refreshCompressor, SLOT(start()));
    connect(m_window, SIGNAL(themeChanged()), SLOT(updateStyle()));
    connect(m_window, SIGNAL(windowTitleChanged(QString)), SLOT(updateTitle()));
    if (QAction *canvasOnly = KisActionCatalog::action(m_window, "view_show_canvas_only")) {
        connect(canvasOnly, SIGNAL(toggled(bool)), m_refreshCompressor, SLOT(start()));
    }
    KisCanvasResourceProvider *provider = m_window->viewManager()->canvasResourceProvider();
    connect(provider, SIGNAL(sigSavingWorkspace(KisWorkspaceResourceSP)), SLOT(slotSavingWorkspace(KisWorkspaceResourceSP)));
    connect(provider, SIGNAL(sigLoadingWorkspace(KisWorkspaceResourceSP)), SLOT(slotLoadingWorkspace(KisWorkspaceResourceSP)));

    setActive(KisConfig(true).readEntry("TouchInterface", true));
}

void KisTouchInterface::createTopBar()
{
    m_topBar = new QWidget(this);
    m_topBar->setObjectName("touchBar");
    m_topBar->setAttribute(Qt::WA_StyledBackground);
    m_topBar->setFixedHeight(60);
    QHBoxLayout *layout = new QHBoxLayout(m_topBar);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(4);

    auto addButton = [&](const char *icon, const QString &toolTip, auto slot) {
        QToolButton *button = KisTouch::iconButton(icon, toolTip, m_topBar);
        button->setProperty("iconName", QLatin1String(icon));
        connect(button, &QToolButton::clicked, this, slot);
        layout->addWidget(button);
        return button;
    };
    m_menuButton = addButton("view-list-text", i18n("Menu"), [this]() { openMenu(); });
    m_canvasButtons << addButton("document-save", i18n("Save"), [this]() { KisActionCatalog::run(m_window, "file_save"); });

    m_title = new QLabel(m_topBar);
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_title->setMargin(6);
    layout->addWidget(m_title, 1);

    m_workspaceButton = KisTouch::textButton(QString(), m_topBar);
    m_workspaceButton->setIcon(KisIconUtils::loadIcon("workspace-chooser"));
    m_workspaceButton->setToolTip(i18n("Switch to another workspace"));
    m_workspaceButton->setMaximumWidth(260);
    connect(m_workspaceButton, &QToolButton::clicked, this,
            [this]() { KisWorkspacePanel::openQuickList(m_window, m_workspaceButton); });
    layout->addWidget(m_workspaceButton);
    m_canvasButtons << m_workspaceButton;
    QWidget *space = new QWidget(m_topBar);
    space->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(space, 1);

    addButton("search-actions", i18n("Find anything"), [this]() { KisActionFinder::open(m_window); });
    addButton("config-keyboard", i18n("Controller buttons"), [this]() { KisControllerEditor::open(m_window); });
    addButton("configure", i18n("Settings"), [this]() { KisActionCatalog::run(m_window, "options_configure"); });
    m_canvasButtons << addButton("view-fullscreen", i18n("Canvas only"),
                                 [this]() { KisActionCatalog::run(m_window, "view_show_canvas_only"); });
    m_canvasButtons << addButton("all-layers", i18n("Show or hide the panels"),
                                 [this]() { KisActionCatalog::run(m_window, "view_toggledockers"); });
}

bool KisTouchInterface::canvasShown() const
{
    return m_canvasArea->currentIndex() == 1;
}

void KisTouchInterface::setActive(bool active)
{
    if (active == m_active) {
        Q_EMIT sigActiveChanged(active);
        return;
    }
    KisConfig(false).writeEntry("TouchInterface", active);
    m_active = active;

    if (active) {
        if (!m_topBar) {
            createTopBar();
            m_rail = new KisTouchToolRail(m_window, this);
            m_pens = new KisPenTray(m_window, this);
            connect(m_pens, &KisPenTray::sigMoveRequested, this, [this]() { setPensAtSide(!m_pensAtSide); });
            m_controls = new KisTouchCanvasControls(m_window, this);
            m_leaveCanvasOnly = KisTouch::iconButton("view-fullscreen", i18n("Show the interface again"), this);
            m_leaveCanvasOnly->setStyleSheet("QToolButton { background: rgba(40, 40, 40, 150); border-radius: 12px; }");
            connect(m_leaveCanvasOnly, &QToolButton::clicked, this,
                    [this]() { KisActionCatalog::run(m_window, "view_show_canvas_only"); });
            connect(this, SIGNAL(sigWorkspaceChanged()), SLOT(updateTitle()));
            updateStyle();
        }
        m_window->menuBar()->setProperty(wasVisible, true);
        Q_FOREACH (KisToolBar *toolBar, m_window->findChildren<KisToolBar *>()) {
            toolBar->setProperty(wasVisible, !toolBar->isHidden());
        }
        if (canvasShown()) {
            arrangeDockers();
        }
    } else {
        const QByteArray classic = QByteArray::fromBase64(KisConfig(true).readEntry("ClassicWindowState", QString()).toLatin1());
        if (canvasShown()) {
            KisConfig(false).writeEntry("TouchWindowState", QString::fromLatin1(m_window->saveState().toBase64()));
            if (!classic.isEmpty()) {
                m_window->restoreWorkspaceState(classic);
            }
        }
        m_window->menuBar()->show();
        Q_FOREACH (QMenu *subMenu, m_window->menuBar()->findChildren<QMenu *>()) {
            subMenu->setStyleSheet(QString());
        }
        Q_FOREACH (KisToolBar *toolBar, m_window->findChildren<KisToolBar *>()) {
            if (canvasShown() || toolBar->objectName() == QLatin1String("mainToolBar")) {
                toolBar->setVisible(toolBar->property(wasVisible).toBool());
            }
        }
        if (canvasShown()) {
            m_window->statusBar()->setVisible(KisConfig(true).showStatusBar());
        }
    }
    arrange();
    refresh();
    Q_EMIT sigActiveChanged(active);
}

void KisTouchInterface::arrangeDockers()
{
    // The classic arrangement comes back when the touch interface is switched off.
    KisConfig cfg(false);
    cfg.writeEntry("ClassicWindowState", QString::fromLatin1(m_window->saveState().toBase64()));
    cfg.writeEntry("TouchDockersArranged", true);

    const QByteArray last = QByteArray::fromBase64(cfg.readEntry("TouchWindowState", QString()).toLatin1());
    if (!last.isEmpty()) {
        m_window->restoreWorkspaceState(last);
        return;
    }

    QMap<QString, QDockWidget *> dockers;
    Q_FOREACH (QDockWidget *docker, m_window->dockWidgets()) {
        dockers[docker->objectName()] = docker;
        docker->hide();
    }
    const Qt::DockWidgetArea area = m_leftHanded ? Qt::LeftDockWidgetArea : Qt::RightDockWidgetArea;
    QDockWidget *color = dockers.value("ColorSelectorNg");
    QDockWidget *layers = dockers.value("KisLayerBox");
    QDockWidget *options = dockers.value("sharedtooldocker");
    QList<QDockWidget *> column;
    Q_FOREACH (QDockWidget *docker, QList<QDockWidget *>() << color << layers) {
        if (docker) {
            docker->setFloating(false);
            m_window->addDockWidget(area, docker);
            docker->show();
            column << docker;
        }
    }
    if (options && layers) {
        options->setFloating(false);
        m_window->addDockWidget(area, options);
        m_window->tabifyDockWidget(layers, options);
        options->show();
        layers->raise();
    }
    if (column.size() == 2) {
        m_window->resizeDocks(column, {300, 500}, Qt::Vertical);
    }
    if (!column.isEmpty()) {
        m_window->resizeDocks({column.first()}, {300}, Qt::Horizontal);
    }
}

void KisTouchInterface::arrange()
{
    if (!m_topBar) {
        return;
    }
    QWidget *parts[] = {m_topBar, m_rail, m_pens};
    for (QWidget *part : parts) {
        m_layout->removeWidget(part);
    }
    m_layout->addWidget(m_topBar, topRow, 0, 1, 3);
    m_layout->addWidget(m_rail, canvasRow, m_leftHanded ? 2 : 0);
    m_pens->setOrientation(m_pensAtSide ? Qt::Vertical : Qt::Horizontal);
    if (m_pensAtSide) {
        m_layout->addWidget(m_pens, canvasRow, m_leftHanded ? 0 : 2);
    } else {
        m_layout->addWidget(m_pens, trayRow, 0, 1, 3);
    }
}

void KisTouchInterface::refresh()
{
    if (!m_topBar) {
        return;
    }
    QAction *canvasOnlyAction = KisActionCatalog::action(m_window, "view_show_canvas_only");
    const bool canvas = canvasShown();
    const bool canvasOnly = canvas && canvasOnlyAction && canvasOnlyAction->isChecked();

    m_topBar->setVisible(m_active && !canvasOnly);
    m_rail->setVisible(m_active && canvas && !canvasOnly);
    m_pens->setVisible(m_active && canvas && !canvasOnly);
    m_controls->setVisible(m_active && canvas);
    m_leaveCanvasOnly->setVisible(m_active && canvasOnly);
    Q_FOREACH (QWidget *button, m_canvasButtons) {
        button->setVisible(canvas);
    }

    if (m_active) {
        if (canvas && !canvasOnly && !KisConfig(true).readEntry("TouchDockersArranged", false)) {
            arrangeDockers();
        }
        m_window->menuBar()->hide();
        m_window->statusBar()->hide();
        Q_FOREACH (KisToolBar *toolBar, m_window->findChildren<KisToolBar *>()) {
            toolBar->hide();
        }
    }
    updateTitle();
    placeFloating();
}

void KisTouchInterface::placeFloating()
{
    if (!m_controls || !m_active) {
        return;
    }
    // The canvas area has its new place only after the layout ran.
    m_layout->activate();
    const QRect area = m_canvasArea->geometry();
    const int margin = 10;
    const int width = 60;
    const int height = qMin(460, area.height() - 2 * margin);
    const int x = m_leftHanded ? area.right() - margin - width : area.left() + margin;
    m_controls->setGeometry(x, area.top() + (area.height() - height) / 2, width, height);
    m_controls->raise();
    m_leaveCanvasOnly->move(m_leftHanded ? area.left() + margin : area.right() - margin - m_leaveCanvasOnly->width(),
                            area.bottom() - margin - m_leaveCanvasOnly->height());
    m_leaveCanvasOnly->raise();
}

void KisTouchInterface::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    placeFloating();
}

void KisTouchInterface::updateTitle()
{
    if (!m_title) {
        return;
    }
    KisDocument *document = canvasShown() ? m_window->viewManager()->document() : nullptr;
    QString title;
    if (document) {
        title = QFileInfo(document->path()).completeBaseName();
        if (title.isEmpty()) {
            title = i18n("Untitled");
        }
        if (document->isModified()) {
            title += i18nc("Added to the name of a picture with unsaved changes", " (not saved)");
        }
    }
    m_title->setText(title);
    const QString workspace = KisWorkspacePanel::displayName(KisWorkspacePanel::currentName());
    m_workspaceButton->setText(QStringLiteral(" ") + (workspace.isEmpty() ? i18n("Workspaces") : workspace));
}

void KisTouchInterface::updateStyle()
{
    if (!m_topBar) {
        return;
    }
    const QString sheet = KisTouch::styleSheet(m_window->palette());
    // Not on the whole widget: the welcome page and the canvas keep their own style.
    QWidget *parts[] = {m_topBar, m_rail, m_pens, m_controls};
    for (QWidget *part : parts) {
        part->setStyleSheet(sheet);
    }
    Q_FOREACH (QToolButton *button, m_topBar->findChildren<QToolButton *>()) {
        const QString icon = button->property("iconName").toString();
        if (!icon.isEmpty()) {
            button->setIcon(KisIconUtils::loadIcon(icon));
        }
    }
}

void KisTouchInterface::openMenu()
{
    QMenu menu(this);
    Q_FOREACH (QAction *action, m_window->menuBar()->actions()) {
        if (action->isVisible()) {
            menu.addAction(action);
        }
    }
    // Lines a finger can hit
    const QPalette colors = m_window->palette();
    const QString sheet = QStringLiteral(
        "QMenu::item { padding: 7px 34px 7px 34px; }"
        "QMenu::item:selected { background: %1; color: %2; }"
        "QMenu::item:disabled { color: %3; }"
        "QMenu::icon, QMenu::indicator { left: 9px; }")
        .arg(colors.color(QPalette::Highlight).name(), colors.color(QPalette::HighlightedText).name(),
             KisTouch::mix(colors.color(QPalette::Window), colors.color(QPalette::WindowText), 0.45).name());
    menu.setStyleSheet(sheet);
    Q_FOREACH (QMenu *subMenu, m_window->menuBar()->findChildren<QMenu *>()) {
        subMenu->setStyleSheet(sheet);
    }
    menu.exec(m_menuButton->mapToGlobal(QPoint(0, m_menuButton->height() + 4)));
}

void KisTouchInterface::setPensAtSide(bool side)
{
    if (m_pensAtSide != side) {
        m_pensAtSide = side;
        KisConfig(false).writeEntry("TouchPensAtSide", side);
        if (QAction *action = KisActionCatalog::action(m_window, "touch_pens_at_side")) {
            action->setChecked(side);
        }
        arrange();
        refresh();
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
        arrange();
        refresh();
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
    store(parts.contains("pens"), "touch/pens", KisPenStore::instance()->pens().join(lineBreak));
    store(parts.contains("tools") && m_rail, "touch/tools", m_rail ? m_rail->items().join(lineBreak) : QString());
    store(parts.contains("controller"), "touch/controllerName", gamepad->currentLayoutName());
    store(parts.contains("controller"), "touch/controller", KisGamepadManager::serialize(gamepad->layout()));
    store(parts.contains("hand"), "touch/pensAtSide", m_pensAtSide ? "1" : "0");
    store(parts.contains("hand"), "touch/leftHanded", m_leftHanded ? "1" : "0");
}

void KisTouchInterface::slotLoadingWorkspace(KisWorkspaceResourceSP workspace)
{
    // Workspaces from before, or saved without a part, leave that part alone.
    const QString pens = workspace->getString("touch/pens");
    if (!pens.isEmpty()) {
        KisPenStore::instance()->setPens(pens.split(QLatin1Char('\n')));
    }
    const QString tools = workspace->getString("touch/tools");
    if (!tools.isEmpty() && m_rail) {
        m_rail->setItems(tools.split(QLatin1Char('\n')));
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
    if (m_active && tools.isEmpty()) {
        // Made for the classic interface: its toolbox would show the tools a second time.
        Q_FOREACH (QDockWidget *docker, m_window->dockWidgets()) {
            if (docker->objectName() == QLatin1String("ToolBox")) {
                QTimer::singleShot(0, docker, &QWidget::hide);
            }
        }
    }
    if (workspace->hasProperty("touch/pensAtSide")) {
        setPensAtSide(workspace->getString("touch/pensAtSide") == QLatin1String("1"));
        setLeftHanded(workspace->getString("touch/leftHanded") == QLatin1String("1"));
    }
    m_refreshCompressor->start();
}
