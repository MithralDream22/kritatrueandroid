/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisWorkspacePanel.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisResourceModel.h>
#include <KisResourceModelProvider.h>
#include <KisResourceUserOperations.h>
#include <KoResourceServer.h>

#include "KisMainWindow.h"
#include "KisResourceServerProvider.h"
#include "KisTouchInterface.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "kis_canvas_resource_provider.h"
#include "kis_config.h"
#include "kis_workspace_resource.h"

namespace
{
QVector<KoResourceSP> savedWorkspaces()
{
    KisResourceModel model(ResourceType::Workspaces);
    QVector<KoResourceSP> result;
    for (int row = 0; row < model.rowCount(); row++) {
        KoResourceSP resource = model.resourceForIndex(model.index(row, 0));
        if (resource) {
            result << resource;
        }
    }
    const QStringList order = KisConfig(true).readList<QString>("TouchWorkspaceOrder");
    std::stable_sort(result.begin(), result.end(), [&](KoResourceSP a, KoResourceSP b) {
        auto rank = [&](KoResourceSP r) { return order.contains(r->name()) ? order.indexOf(r->name()) : order.size(); };
        const int ra = rank(a);
        const int rb = rank(b);
        return ra != rb ? ra < rb
                        : QString::localeAwareCompare(KisWorkspacePanel::displayName(a->name()),
                                                      KisWorkspacePanel::displayName(b->name())) < 0;
    });
    return result;
}

QStringList hiddenWorkspaces()
{
    return KisConfig(true).readList<QString>("TouchWorkspacesHidden");
}

void moveWorkspace(const QString &name, int offset)
{
    QStringList order;
    Q_FOREACH (KoResourceSP workspace, savedWorkspaces()) {
        order << workspace->name();
    }
    const int from = order.indexOf(name);
    const int to = qBound(0, from + offset, order.size() - 1);
    if (from >= 0 && from != to) {
        order.move(from, to);
        KisConfig(false).writeList("TouchWorkspaceOrder", order);
    }
}
}

KisWorkspacePanel::KisWorkspacePanel(KisMainWindow *window, bool managing, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
    , m_managing(managing)
    , m_layout(new QVBoxLayout(this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(10);
    rebuild();
}

void KisWorkspacePanel::openQuickList(KisMainWindow *window, QWidget *anchor)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(16, 14, 16, 16);
    KisWorkspacePanel *panel = new KisWorkspacePanel(window, false, overlay->panel());
    layout->addWidget(panel);
    connect(panel, &KisWorkspacePanel::closeRequested, overlay, &KisTouchOverlay::closeOverlay);
    const int rows = qMax(1, savedWorkspaces().size() - hiddenWorkspaces().size());
    overlay->openNextTo(anchor, QSize(400, qBound(300, 190 + rows * 58, 620)));
}

void KisWorkspacePanel::openManager(KisMainWindow *window)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(20, 12, 12, 16);
    overlay->addHeader(layout, i18n("Workspaces"));
    KisWorkspacePanel *panel = new KisWorkspacePanel(window, true, overlay->panel());
    layout->addWidget(panel);
    connect(panel, &KisWorkspacePanel::closeRequested, overlay, &KisTouchOverlay::closeOverlay);
    overlay->openCentered(QSize(760, 720));
}

QString KisWorkspacePanel::currentName()
{
    return KisConfig(true).readEntry<QString>("CurrentWorkspace", QString());
}

QString KisWorkspacePanel::displayName(const QString &name)
{
    return QString(name).replace(QLatin1Char('_'), QLatin1Char(' '));
}

void KisWorkspacePanel::switchTo(KisMainWindow *window, const QString &name)
{
    KoResourceSP workspace = KisResourceServerProvider::instance()->workspaceServer()->resource("", "", name);
    if (workspace) {
        KisConfig(false).writeEntry("CurrentWorkspace", name);
        window->restoreWorkspace(workspace);
    }
}

void KisWorkspacePanel::save(KisMainWindow *window, const QString &name)
{
    KisWorkspaceResourceSP workspace =
        KisResourceServerProvider::instance()->workspaceServer()->resource("", "", name);
    const bool isNew = !workspace;
    if (isNew) {
        workspace.reset(new KisWorkspaceResource(name));
        workspace->setName(name);
        workspace->setValid(true);
        QString fileName = name;
        workspace->setFilename(fileName.replace(QLatin1Char(' '), QLatin1Char('_')).replace(QLatin1Char('/'), QLatin1Char('_'))
                               + workspace->defaultFileExtension());
    }
    workspace->setDockerState(window->saveState());
    workspace->setImage(window->layoutThumbnail());
    window->viewManager()->canvasResourceProvider()->notifySavingWorkspace(workspace);

    const bool saved = isNew ? KisResourceUserOperations::addResourceWithUserInput(window, workspace)
                             : KisResourceUserOperations::updateResourceWithUserInput(window, workspace);
    if (saved) {
        KisConfig(false).writeEntry("CurrentWorkspace", name);
        window->viewManager()->showFloatingMessage(i18n("Workspace \"%1\" saved", displayName(name)), QIcon());
        Q_EMIT window->touchInterface()->sigWorkspaceChanged();
    }
}

void KisWorkspacePanel::rebuild()
{
    KisTouch::clearLayout(m_layout);
    const QString current = currentName();

    if (!m_managing) {
        QHBoxLayout *header = new QHBoxLayout;
        header->addWidget(KisTouch::heading(i18n("Workspaces"), this), 1);
        QToolButton *manage = KisTouch::textButton(i18n("Manage..."), this);
        connect(manage, &QToolButton::clicked, this, [this]() {
            KisMainWindow *window = m_window;
            Q_EMIT closeRequested();
            openManager(window);
        });
        header->addWidget(manage);
        m_layout->addLayout(header);
    }

    QVBoxLayout *rows = nullptr;
    QScrollArea *area = KisTouch::scrollArea(this, &rows);
    m_layout->addWidget(area, 1);
    const QStringList hidden = hiddenWorkspaces();
    Q_FOREACH (KoResourceSP workspace, savedWorkspaces()) {
        if (m_managing || !hidden.contains(workspace->name())) {
            addRow(rows, workspace);
        }
    }
    rows->addStretch();

    if (m_managing) {
        m_layout->addWidget(KisTouch::note(i18n("A workspace always remembers the panels. When you save one, also keep"), this));
        QHBoxLayout *parts = new QHBoxLayout;
        parts->setSpacing(6);
        KisTouchInterface *touch = m_window->touchInterface();
        const QStringList saved = KisTouchInterface::workspaceParts();
        const QVector<QPair<QString, QString>> choices {
            {"pens", i18n("My pens")}, {"tools", i18n("Tools")},
            {"controller", i18n("Controller buttons")}, {"hand", i18n("Hand and sides")}};
        for (const auto &choice : choices) {
            QToolButton *button = KisTouch::textButton(choice.second, this);
            button->setCheckable(true);
            button->setChecked(saved.contains(choice.first));
            const QString part = choice.first;
            connect(button, &QToolButton::clicked, touch, [part](bool on) {
                QStringList list = KisTouchInterface::workspaceParts();
                list.removeAll(part);
                if (on) {
                    list << part;
                }
                KisTouchInterface::setWorkspaceParts(list);
            });
            parts->addWidget(button);
        }
        parts->addStretch();
        m_layout->addLayout(parts);
    }

    QHBoxLayout *actions = new QHBoxLayout;
    actions->setSpacing(6);
    if (!current.isEmpty()) {
        QToolButton *update = KisTouch::textButton(i18n("Update \"%1\"", displayName(current)), this);
        update->setToolTip(i18n("Save the window as it is now into this workspace"));
        update->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect(update, &QToolButton::clicked, this, [this, current]() {
            save(m_window, current);
            m_managing ? rebuild() : closeRequested();
        });
        actions->addWidget(update, 1);
    }
    QToolButton *add = KisTouch::textButton(i18n("Save as new..."), this, true);
    add->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect(add, &QToolButton::clicked, this, [this]() {
        KisMainWindow *window = m_window;
        QPointer<KisWorkspacePanel> self(this);
        kisTouchAskForText(window, i18n("Save as a new workspace"), QString(), i18n("Save"), [=](const QString &name) {
            save(window, name);
            if (self) {
                self->m_managing ? self->rebuild() : self->closeRequested();
            }
        });
    });
    actions->addWidget(add, 1);
    m_layout->addLayout(actions);
}

void KisWorkspacePanel::addRow(QVBoxLayout *layout, KoResourceSP workspace)
{
    QWidget *parent = layout->parentWidget();
    const QString name = workspace->name();

    QHBoxLayout *row = new QHBoxLayout;
    row->setSpacing(4);
    QToolButton *button = new QToolButton(parent);
    button->setText(QStringLiteral("  ") + displayName(name));
    button->setCheckable(true);
    button->setChecked(name == currentName());
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setIconSize(QSize(72, 44));
    button->setIcon(QIcon(QPixmap::fromImage(workspace->image())));
    button->setMinimumHeight(54);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    button->setFocusPolicy(Qt::NoFocus);
    connect(button, &QToolButton::clicked, this, [this, name]() {
        KisMainWindow *window = m_window;
        Q_EMIT closeRequested();
        QTimer::singleShot(0, window, [window, name]() { switchTo(window, name); });
    });
    row->addWidget(button, 1);

    if (m_managing) {
        QToolButton *shown = KisTouch::iconButton(hiddenWorkspaces().contains(name) ? "novisible" : "visible",
                                                  i18n("Show it in the short list"), parent);
        connect(shown, &QToolButton::clicked, this, [this, name]() {
            QStringList hidden = hiddenWorkspaces();
            if (hidden.removeAll(name) == 0) {
                hidden << name;
            }
            KisConfig(false).writeList("TouchWorkspacesHidden", hidden);
            rebuild();
        });
        row->addWidget(shown);
        QToolButton *up = KisTouch::iconButton("arrow-up", i18n("Move up"), parent);
        connect(up, &QToolButton::clicked, this, [this, name]() { moveWorkspace(name, -1); rebuild(); });
        row->addWidget(up);
        QToolButton *down = KisTouch::iconButton("arrow-down", i18n("Move down"), parent);
        connect(down, &QToolButton::clicked, this, [this, name]() { moveWorkspace(name, 1); rebuild(); });
        row->addWidget(down);
        QToolButton *more = KisTouch::iconButton("hamburger_menu_dots", i18n("Rename, replace or delete"), parent);
        connect(more, &QToolButton::clicked, this, [this, workspace, more]() { openRowMenu(workspace, more); });
        row->addWidget(more);
    }
    layout->addLayout(row);
}

void KisWorkspacePanel::openRowMenu(KoResourceSP workspace, QWidget *anchor)
{
    const QString name = workspace->name();
    const QString shown = displayName(name);
    QMenu menu(this);
    menu.setStyleSheet(KisTouch::menuStyleSheet(palette()));
    connect(menu.addAction(i18n("Rename...")), &QAction::triggered, this, [=]() {
        kisTouchAskForText(m_window, i18n("Rename \"%1\"", shown), shown, i18n("Rename"), [=](const QString &newName) {
            if (newName != name && KisResourceUserOperations::renameResourceWithUserInput(m_window, workspace, newName)) {
                if (currentName() == name) {
                    KisConfig(false).writeEntry("CurrentWorkspace", newName);
                    Q_EMIT m_window->touchInterface()->sigWorkspaceChanged();
                }
            }
            rebuild();
        });
    });
    connect(menu.addAction(i18n("Replace with how the window is now")), &QAction::triggered, this, [=]() {
        kisTouchConfirm(m_window, i18n("Replace \"%1\"?", shown),
                        i18n("The panels, and what else you chose to keep, are saved over it."), i18n("Replace"), [=]() {
                            save(m_window, name);
                            rebuild();
                        });
    });
    menu.addSeparator();
    connect(menu.addAction(i18n("Delete")), &QAction::triggered, this, [=]() {
        kisTouchConfirm(m_window, i18n("Delete \"%1\"?", shown),
                        i18n("It disappears from the list. Krita keeps the file, it can be brought back in the resource manager."),
                        i18n("Delete"), [=]() {
                            KisResourceModel model(ResourceType::Workspaces);
                            model.setResourceInactive(model.indexForResource(workspace));
                            rebuild();
                        });
    });
    menu.exec(anchor->mapToGlobal(QPoint(0, anchor->height())));
}
