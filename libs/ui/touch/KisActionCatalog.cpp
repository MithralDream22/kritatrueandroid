/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisActionCatalog.h"

#include <algorithm>

#include <QDockWidget>
#include <QAction>
#include <QMap>
#include <QMenu>
#include <QPixmap>
#include <QSet>
#include <QWidgetAction>

#include <klocalizedstring.h>
#include <kactioncategory.h>
#include <kactioncollection.h>
#include <kxmlguiclient.h>
#include <kxmlguifactory.h>

#include <KisResourceModel.h>
#include <KoResource.h>
#include <KoResourceServer.h>
#include <KoToolManager.h>
#include <brushengine/kis_paintop_preset.h>
#include <kis_icon_utils.h>

#include "KisMainWindow.h"
#include "KisResourceServerProvider.h"
#include "KisViewManager.h"
#include "kis_action_registry.h"
#include "kis_paintop_box.h"
#include "kis_workspace_resource.h"
#include "KisTouchInterface.h"
#include "KisTouchSideBars.h"

namespace
{
const QString panelPrefix = QStringLiteral("panel:");
const QString workspacePrefix = QStringLiteral("workspace:");
const QString penPrefix = QStringLiteral("pen:");
const QString holdPrefix = QStringLiteral("hold:");

QVector<KisActionCatalog::Entry> holdEntries()
{
    const QString category = i18nc("Category of actions that last while a button is held", "While held");
    auto make = [&](const char *id, const QString &text, const QString &hint, const char *icon) {
        KisActionCatalog::Entry e;
        e.id = holdPrefix + QLatin1String(id);
        e.text = text;
        e.category = category;
        e.hint = hint;
        e.icon = KisIconUtils::loadIcon(QLatin1String(icon));
        e.isHold = true;
        return e;
    };
    return {
        make("radial", i18n("Radial menu"), i18n("Point at a pen and let go to pick it"), "config-popup-palette"),
        make("pan", i18n("Move the canvas"), i18n("Drag with the pen"), "tool_pan"),
        make("zoom", i18n("Zoom the canvas"), i18n("Drag up or down with the pen"), "tool_zoom"),
        make("rotate", i18n("Rotate the canvas"), i18n("Drag around the center with the pen"), "rotate-canvas-right"),
        make("picker", i18n("Pick a color"), i18n("Touch the color with the pen"), "krita_tool_color_sampler"),
        make("size", i18n("Change the brush size"), i18n("Drag sideways with the pen"), "brush-size-increase"),
        make("line", i18n("Draw a straight line"), i18n("Lines follow the shortest way"), "krita_tool_line"),
        make("eraser", i18n("Eraser"), i18n("Back to the pen when you let go"), "draw-eraser"),
        make("layer", i18n("Select a layer by touching it"), i18n("Touch what is on the layer"), "krita_tool_move"),
        make("shift", i18n("Shift key"), i18n("Straight, square or add, depending on the tool"), "config-keyboard"),
        make("ctrl", i18n("Ctrl key"), i18n("The tool's second function"), "config-keyboard"),
        make("alt", i18n("Alt key"), i18n("Subtract from a selection"), "config-keyboard"),
    };
}

QString plain(QString text)
{
    return KLocalizedString::removeAcceleratorMarker(text).remove(QStringLiteral("...")).remove(QChar(0x2026)).trimmed();
}

QString normalized(const QString &text)
{
    QString result = text.toLower();
    result.remove(QLatin1Char('-'));
    result.remove(QLatin1Char('\''));
    return result.simplified();
}

QList<KisKActionCollection *> collections(KisMainWindow *window)
{
    QList<KisKActionCollection *> result;
    if (!window || !window->guiFactory()) {
        return result;
    }
    Q_FOREACH (KisKXMLGUIClient *client, window->guiFactory()->clients()) {
        if (client && client->actionCollection() && !result.contains(client->actionCollection())) {
            result << client->actionCollection();
        }
    }
    if (window->viewManager()) {
        KisKActionCollection *own = window->viewManager()->actionCollection();
        if (own && !result.contains(own)) {
            result << own;
        }
    }
    return result;
}

QList<KoToolAction *> tools(KisMainWindow *window)
{
    return window && window->viewManager() ? window->viewManager()->toolManager()->toolActionList()
                                           : QList<KoToolAction *>();
}

bool isTool(KisMainWindow *window, const QString &id)
{
    Q_FOREACH (KoToolAction *tool, tools(window)) {
        if (tool->id() == id) {
            return true;
        }
    }
    return false;
}

QStringList resourceNames(const QString &type)
{
    KisResourceModel model(type);
    QStringList names;
    for (int row = 0; row < model.rowCount(); row++) {
        const QString name = model.index(row, 0).data(Qt::UserRole + KisAbstractResourceModel::Name).toString();
        if (!name.isEmpty() && !names.contains(name)) {
            names << name;
        }
    }
    return names;
}

QString toolName(KoToolAction *tool)
{
    // Some tools explain themselves after a colon or in brackets
    QString name = plain(tool->iconText().isEmpty() ? tool->toolTip() : tool->iconText());
    const QString full = name;
    for (const char *mark : {":", ".", " ("}) {
        const int end = name.indexOf(QLatin1String(mark));
        if (end > 3) {
            name.truncate(end);
        }
    }
    return name.isEmpty() ? full : name;
}

/// Short names for actions whose own text is long or changes, such as "Undo Freehand Brush Stroke".
QString shortName(const QString &id)
{
    const QMap<QString, QString> names {
        {"edit_undo", i18nc("Short name of an action", "Undo")},
        {"edit_redo", i18nc("Short name of an action", "Redo")},
        {"increase_brush_size", i18nc("Short name of an action", "Bigger brush")},
        {"decrease_brush_size", i18nc("Short name of an action", "Smaller brush")},
        {"erase_action", i18nc("Short name of an action", "Eraser on/off")},
        {"previous_preset", i18nc("Short name of an action", "Previous pen")},
        {"reset_canvas_rotation", i18nc("Short name of an action", "Straighten canvas")},
        {"view_show_canvas_only", i18nc("Short name of an action", "Only the canvas")},
    };
    return names.value(id);
}

KisActionCatalog::Entry fromAction(QAction *action, const QString &category)
{
    KisActionCatalog::Entry e;
    e.id = action->objectName();
    e.text = plain(action->text());
    e.category = category;
    e.icon = action->icon();
    e.shortcut = action->shortcut();
    const QString toolTip = plain(action->toolTip()).section(QLatin1String(" ("), 0, 0);
    if (toolTip != e.text && !toolTip.startsWith(QLatin1Char('<'))) {
        e.hint = toolTip;
    }
    const QString name = shortName(e.id);
    if (!name.isEmpty()) {
        // The usual name stays visible, so that searching for it still works.
        if (!e.text.startsWith(name)) {
            e.hint = e.text;
        }
        e.text = name;
    }
    return e;
}
}

namespace KisActionCatalog
{

namespace
{
Entry fromPanel(const KisTouchSideBars::Panel &panel)
{
    Entry e;
    e.id = panelPrefix + panel.id;
    e.text = panel.name;
    e.category = i18nc("Dockers and other panels", "Panels");
    e.icon = KisIconUtils::loadIcon(panel.icon.isEmpty() ? QStringLiteral("touch-panel") : panel.icon);
    return e;
}
}

QVector<Entry> entries(KisMainWindow *window, bool withHoldActions, bool withPens)
{
    QVector<Entry> result;
    QSet<QString> seen;

    const QString toolCategory = i18n("Tools");
    Q_FOREACH (KoToolAction *tool, tools(window)) {
        if (seen.contains(tool->id())) {
            continue;
        }
        seen.insert(tool->id());
        Entry e;
        e.id = tool->id();
        e.text = toolName(tool);
        e.category = toolCategory;
        e.icon = KisIconUtils::loadIcon(tool->iconName());
        e.shortcut = tool->shortcut();
        result << e;
    }

    KisActionRegistry *registry = KisActionRegistry::instance();
    const QString other = i18n("Other");
    Q_FOREACH (KisKActionCollection *collection, collections(window)) {
        Q_FOREACH (QAction *action, collection->actions()) {
            const QString id = action->objectName();
            if (id.isEmpty() || seen.contains(id) || action->isSeparator() || plain(action->text()).isEmpty()) {
                continue;
            }
            // Containers without an effect of their own. Undo and redo do something besides offering a list.
            const bool acts = !shortName(id).isEmpty() || !action->shortcut().isEmpty();
            if ((action->menu() && !acts) || (qobject_cast<QWidgetAction *>(action) && !acts)) {
                continue;
            }
            seen.insert(id);
            QString category = registry->getActionCategory(id);
            result << fromAction(action, category.isEmpty() ? other : plain(category));
        }
    }

    const QString workspaceCategory = i18n("Workspaces");
    Q_FOREACH (const QString &name, resourceNames(ResourceType::Workspaces)) {
        Entry e;
        e.id = workspacePrefix + name;
        e.text = QString(name).replace(QLatin1Char('_'), QLatin1Char(' '));
        e.category = workspaceCategory;
        e.icon = KisIconUtils::loadIcon("workspace-chooser");
        result << e;
    }

    const QString panelCategory = i18nc("Dockers and other panels", "Panels");
    KisTouchSideBars *bars = window && window->touchInterface() ? window->touchInterface()->sideBars() : nullptr;
    if (bars) {
        Q_FOREACH (const KisTouchSideBars::Panel &panel, bars->allPanels()) {
            result << fromPanel(panel);
        }
    }

    if (withPens) {
        const QString penCategory = i18n("Pens");
        Q_FOREACH (const QString &name, resourceNames(ResourceType::PaintOpPresets)) {
            Entry e;
            e.id = penPrefix + name;
            e.text = QString(name).replace(QLatin1Char('_'), QLatin1Char(' '));
            e.category = penCategory;
            // The picture is loaded by the views that show it, not for the whole list.
            result << e;
        }
    }

    // What people look for most comes first, the rest by name.
    const QStringList first {i18n("Pens"), toolCategory, workspaceCategory, panelCategory};
    std::stable_sort(result.begin(), result.end(), [&first](const Entry &a, const Entry &b) {
        const int rankA = first.contains(a.category) ? first.indexOf(a.category) : first.size();
        const int rankB = first.contains(b.category) ? first.indexOf(b.category) : first.size();
        if (rankA != rankB) {
            return rankA < rankB;
        }
        const int category = QString::localeAwareCompare(a.category, b.category);
        return category != 0 ? category < 0 : QString::localeAwareCompare(a.text, b.text) < 0;
    });

    if (withHoldActions) {
        result = holdEntries() + result;
    }
    return result;
}

QStringList categories(const QVector<Entry> &entries)
{
    QStringList result;
    for (const Entry &e : entries) {
        if (!result.contains(e.category)) {
            result << e.category;
        }
    }
    return result;
}

QAction *action(KisMainWindow *window, const QString &id)
{
    Q_FOREACH (KisKActionCollection *collection, collections(window)) {
        if (QAction *found = collection->action(id)) {
            return found;
        }
    }
    return nullptr;
}

Entry entry(KisMainWindow *window, const QString &id)
{
    if (id.startsWith(holdPrefix)) {
        Q_FOREACH (const Entry &e, holdEntries()) {
            if (e.id == id) {
                return e;
            }
        }
        return Entry();
    }

    Entry e;
    e.id = id;
    if (id.startsWith(workspacePrefix)) {
        e.text = id.mid(workspacePrefix.size());
        e.category = i18n("Workspaces");
        e.icon = KisIconUtils::loadIcon("workspace-chooser");
        return e;
    }
    if (id.startsWith(panelPrefix)) {
        KisTouchInterface *touch = window ? window->touchInterface() : nullptr;
        return touch && touch->sideBars() ? fromPanel(touch->sideBars()->panel(id.mid(panelPrefix.size()))) : Entry();
    }
    if (id.startsWith(penPrefix)) {
        const QString name = id.mid(penPrefix.size());
        e.text = QString(name).replace(QLatin1Char('_'), QLatin1Char(' '));
        e.category = i18n("Pens");
        auto *server = KisResourceServerProvider::instance()->paintOpPresetServer();
        if (KisPaintOpPresetSP preset = server->resource("", "", name)) {
            e.icon = QIcon(QPixmap::fromImage(preset->image()));
        }
        return e;
    }
    Q_FOREACH (KoToolAction *tool, tools(window)) {
        if (tool->id() == id) {
            e.text = toolName(tool);
            e.category = i18n("Tools");
            e.icon = KisIconUtils::loadIcon(tool->iconName());
            e.shortcut = tool->shortcut();
            return e;
        }
    }
    if (QAction *found = action(window, id)) {
        return fromAction(found, plain(KisActionRegistry::instance()->getActionCategory(id)));
    }
    return Entry();
}

bool run(KisMainWindow *window, const QString &id)
{
    if (!window || id.isEmpty() || isHoldAction(id)) {
        return false;
    }

    if (id.startsWith(workspacePrefix)) {
        const QString name = id.mid(workspacePrefix.size());
        KoResourceSP workspace = KisResourceServerProvider::instance()->workspaceServer()->resource("", "", name);
        return workspace && window->restoreWorkspace(workspace);
    }

    if (id.startsWith(panelPrefix)) {
        const QString panel = id.mid(panelPrefix.size());
        KisTouchInterface *touch = window->touchInterface();
        if (touch && touch->isActive() && touch->sideBars()) {
            touch->sideBars()->toggle(panel);
            return true;
        }
        QDockWidget *docker = window->findChild<QDockWidget *>(panel);
        if (docker) {
            docker->toggleViewAction()->trigger();
        }
        return docker;
    }

    if (id.startsWith(penPrefix)) {
        const QString name = id.mid(penPrefix.size());
        KisPaintOpPresetSP preset =
            KisResourceServerProvider::instance()->paintOpPresetServer()->resource("", "", name);
        if (!preset || !window->viewManager()) {
            return false;
        }
        window->viewManager()->paintOpBox()->resourceSelected(preset);
        return true;
    }

    if (isTool(window, id)) {
        window->viewManager()->toolManager()->switchToolRequested(id);
        return true;
    }

    QAction *found = action(window, id);
    if (!found || !found->isEnabled()) {
        return false;
    }
    found->trigger();
    return true;
}

namespace
{
/// What Krita calls something that other programs, or people, call differently.
QString otherWord(const QString &word)
{
    // i18n: pairs of a common word and the one Krita uses for the same, separated by commas
    static const QStringList pairs = i18nc("Pairs of a word people search for and Krita's word for it",
                                           "flip mirror,bucket fill,eyedropper sampler,picker sampler,lasso freehand,"
                                           "wand contiguous,marquee selection,shortcut keyboard,preferences configure,"
                                           "settings configure,smudge blender,layers layer,unselect deselect,"
                                           "colour color,symmetry mirror,stabilizer smoothing,stabiliser smoothing,"
                                           "fullscreen canvas-only,resize scale,brushes brush,pressure curve")
                                         .split(QLatin1Char(','));
    for (const QString &pair : pairs) {
        const QStringList words = pair.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (words.size() == 2 && word.size() > 2 && words.first().startsWith(word)) {
            return normalized(words.last());
        }
    }
    return word;
}
}

int matchScore(const Entry &entry, const QString &search)
{
    const QStringList words = normalized(search).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        return 1;
    }

    const QString text = normalized(entry.text);
    const QString rest = normalized(entry.category + QLatin1Char(' ') + entry.hint);
    int score = 0;
    for (QString word : words) {
        if (!text.contains(word) && !rest.contains(word)) {
            word = otherWord(word);
        }
        if (text.startsWith(word)) {
            score += 40;
        } else if (text.contains(QLatin1Char(' ') + word)) {
            score += 30;
        } else if (text.contains(word)) {
            score += 15;
        } else if (rest.contains(word)) {
            score += 4;
        } else {
            return 0;
        }
    }
    if (text == words.join(QLatin1Char(' '))) {
        score += 100;
    }
    return score;
}

bool isHoldAction(const QString &id)
{
    return id.startsWith(holdPrefix);
}

bool isRepeatable(const QString &id)
{
    static const QSet<QString> ids {
        "edit_undo", "edit_redo", "increase_brush_size", "decrease_brush_size",
        "view_zoom_in", "view_zoom_out", "rotate_canvas_right", "rotate_canvas_left",
        "increase_opacity", "decrease_opacity", "increase_flow", "decrease_flow",
        "increase_fade", "decrease_fade", "increase_scatter", "decrease_scatter",
        "make_brush_color_lighter", "make_brush_color_darker",
        "make_brush_color_saturated", "make_brush_color_desaturated",
        "shift_brush_color_clockwise", "shift_brush_color_counter_clockwise",
        "next_frame", "previous_frame"
    };
    return ids.contains(id);
}

}
