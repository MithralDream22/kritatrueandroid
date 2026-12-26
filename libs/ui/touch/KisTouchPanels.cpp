/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisTouchPanels.h"

#include <algorithm>

#include <QAbstractButton>
#include <QAction>
#include <QCheckBox>
#include <QDockWidget>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <klocalizedstring.h>

#include <KoToolManager.h>
#include <kis_icon_utils.h>

#include "KisActionCatalog.h"
#include "KisActionFinder.h"
#include "KisDocument.h"
#include "KisMainWindow.h"
#include "KisTouchInterface.h"
#include "KisTouchSideBars.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "kis_config.h"

namespace
{
QString plainText(const QAction *action)
{
    return KLocalizedString::removeAcceleratorMarker(action->text());
}
}

// ---- KisTouchMenuPanel

KisTouchMenuPanel::KisTouchMenuPanel(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 0, 4, 4);
    layout->setSpacing(6);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(i18n("Find any action"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);

    m_picture = KisTouch::note(QString(), this);
    m_picture->setContentsMargins(8, 0, 8, 0);
    layout->addWidget(m_picture);
    m_back = KisTouch::textButton(QString(), this);
    m_back->setIcon(KisIconUtils::loadIcon("touch-left"));
    m_back->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_back, &QToolButton::clicked, this, [this]() {
        m_path.removeLast();
        rebuild();
    });
    layout->addWidget(m_back);

    m_pages = new QStackedWidget(this);
    QScrollArea *area = KisTouch::scrollArea(this, &m_rows);
    m_rows->setSpacing(0);
    m_pages->addWidget(area);
    m_finder = new KisActionFinder(window, false, false, this);
    m_finder->setSearchOnly();
    m_pages->addWidget(m_finder);
    layout->addWidget(m_pages, 1);

    QHBoxLayout *bottom = new QHBoxLayout;
    bottom->setSpacing(6);
    auto addButton = [&](const QString &text, const char *icon, const char *action) {
        QToolButton *button = KisTouch::textButton(QStringLiteral(" ") + text, this);
        button->setIcon(KisIconUtils::loadIcon(QLatin1String(icon)));
        button->setIconSize(QSize(20, 20));
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        const QString id = QLatin1String(action);
        connect(button, &QToolButton::clicked, this,
                [this, id]() { run([this, id]() { KisActionCatalog::run(m_window, id); }); });
        bottom->addWidget(button, 1);
    };
    addButton(i18n("Save"), "touch-save", "file_save");
    addButton(i18n("Settings"), "touch-settings", "options_configure");
    layout->addLayout(bottom);

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        const bool searching = !text.trimmed().isEmpty();
        m_finder->setSearch(text);
        m_pages->setCurrentIndex(searching ? 1 : 0);
        m_back->setVisible(!searching && !m_path.isEmpty());
    });
    connect(m_search, &QLineEdit::returnPressed, m_finder, &KisActionFinder::chooseFirst);
    connect(m_finder, &KisActionFinder::entryChosen, this, [this](const QString &id) {
        m_search->clear();
        run([this, id]() { KisActionCatalog::run(m_window, id); });
    });
}

void KisTouchMenuPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_path.clear();
    m_search->clear();
    m_finder->reload();
    KisDocument *document = m_window->viewManager()->document();
    QString name;
    if (document) {
        name = QFileInfo(document->path()).fileName();
        if (name.isEmpty()) {
            name = i18n("Untitled");
        }
        if (document->isModified()) {
            name += i18nc("Added to the name of a picture with unsaved changes", " (not saved)");
        }
    }
    m_picture->setText(name);
    m_picture->setVisible(!name.isEmpty());
    rebuild();
}

void KisTouchMenuPanel::run(std::function<void()> callback)
{
    Q_EMIT sigDone();
    // Let the bar go first, the action may open a dialog of its own.
    QTimer::singleShot(0, m_window, callback);
}

void KisTouchMenuPanel::enter(QMenu *menu)
{
    m_path << menu;
    rebuild();
}

void KisTouchMenuPanel::rebuild()
{
    KisTouch::clearLayout(m_rows);
    if (!m_path.isEmpty() && !m_path.last()) {
        m_path.clear();
    }
    m_back->setVisible(!m_path.isEmpty());
    if (m_path.isEmpty()) {
        addActions(m_window->menuBar()->actions());
    } else {
        QMenu *menu = m_path.last();
        m_back->setText(QStringLiteral(" ") + plainText(menu->menuAction()));
        Q_EMIT menu->aboutToShow(); // some fill themselves only now
        addActions(menu->actions());
    }
    m_rows->addStretch();
    if (QScrollArea *area = qobject_cast<QScrollArea *>(m_pages->widget(0))) {
        area->verticalScrollBar()->setValue(0);
    }
}

void KisTouchMenuPanel::addActions(const QList<QAction *> &actions)
{
    QWidget *page = m_rows->parentWidget();
    bool gap = false;
    Q_FOREACH (QAction *action, actions) {
        if (!action->isVisible()) {
            continue;
        }
        if (action->isSeparator()) {
            gap = m_rows->count() > 0;
            continue;
        }
        const QString text = plainText(action);
        if (text.isEmpty()) {
            continue;
        }
        if (gap) {
            m_rows->addSpacing(10);
            gap = false;
        }
        KisTouchRow *row = new KisTouchRow(text, page);
        row->setEnabled(action->isEnabled());
        row->setIcon(action->icon());
        row->setToolTip(action->toolTip());
        QPointer<QAction> target(action);
        if (QMenu *menu = action->menu()) {
            row->setDetail(QChar(0x203A));
            connect(row, &QAbstractButton::clicked, this, [this, menu]() { enter(menu); });
        } else {
            row->setDetail(action->shortcut().toString(QKeySequence::NativeText));
            row->setCheckable(action->isCheckable());
            row->setChecked(action->isChecked());
            const bool stays = action->isCheckable();
            connect(row, &QAbstractButton::clicked, this, [this, target, stays]() {
                if (!target) {
                    return;
                }
                if (stays) {
                    target->trigger();
                    QTimer::singleShot(0, this, [this]() {
                        if (isVisible()) {
                            rebuild();
                        }
                    });
                } else {
                    run([target]() {
                        if (target) {
                            target->trigger();
                        }
                    });
                }
            });
        }
        m_rows->addWidget(row);
    }
}

// ---- KisTouchToolsPanel

KisTouchToolsPanel::KisTouchToolsPanel(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 0, 0, 0);
    layout->addWidget(KisTouch::scrollArea(this, &m_layout));
    m_layout->setContentsMargins(0, 0, 8, 8);
    m_layout->setSpacing(8);

    m_items = KisConfig(true).readList<QString>("TouchToolRail", defaultItems());
    connect(window->viewManager()->toolManager(), SIGNAL(changedTool(KoCanvasController*)), SLOT(updateChecked()));
    // Shown tools that were chosen before there was a canvas
    connect(window, SIGNAL(activeViewChanged()), SLOT(updateChecked()), Qt::QueuedConnection);
    rebuild();
}

QStringList KisTouchToolsPanel::defaultItems()
{
    return {"KritaShape/KisToolBrush", "erase_action", "KritaFill/KisToolFill", "KisToolTransform",
            "KritaTransform/KisToolMove", "KisToolSelectOutline", "KisToolSelectContiguous", "deselect",
            "KritaShape/KisToolLine", "KritaShape/KisToolRectangle", "KritaShape/KisToolEllipse", "SvgTextTool",
            "KisAssistantTool", "KisToolCrop"};
}

void KisTouchToolsPanel::setItems(const QStringList &items)
{
    if (m_items == items) {
        return;
    }
    m_items = items;
    m_items.removeDuplicates();
    KisConfig(false).writeList("TouchToolRail", m_items);
    rebuild();
}

void KisTouchToolsPanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    const int columns = qBound(2, width() / 88, 8);
    if (columns != m_columns) {
        m_columns = columns;
        QTimer::singleShot(0, this, [this]() { rebuild(); });
    }
}

void KisTouchToolsPanel::addTile(QGridLayout *grid, const QString &id, bool own)
{
    const KisActionCatalog::Entry entry = KisActionCatalog::entry(m_window, id);
    if (entry.text.isEmpty()) {
        return; // from a plugin that isn't there now
    }
    QString name = entry.text;
    if (name.endsWith(QLatin1String(" Tool"))) {
        name.chop(5); // that they are tools is clear here
    }
    KisTouchTile *tile = new KisTouchTile(entry.icon, name, m_layout->parentWidget());
    if (!entry.shortcut.isEmpty()) {
        tile->setToolTip(entry.text + " (" + entry.shortcut.toString(QKeySequence::NativeText) + ")");
    }
    QAction *action = KisActionCatalog::action(m_window, id);
    const bool isTool = entry.category == i18n("Tools");
    tile->setCheckable(isTool || (action && action->isCheckable()));
    if (action && !isTool) {
        connect(action, &QAction::changed, tile, [this]() { updateChecked(); });
    }
    connect(tile, &QAbstractButton::clicked, this, [this, id]() {
        KisActionCatalog::run(m_window, id);
        updateChecked();
    });
    new KisTouchLongPress(tile, [this, id, own, tile]() { openItemMenu(id, own, tile); });
    const int count = grid->count();
    grid->addWidget(tile, count / m_columns, count % m_columns);
    m_buttons[id] = tile;
}

void KisTouchToolsPanel::rebuild()
{
    KisTouch::clearLayout(m_layout);
    m_buttons.clear();
    QWidget *page = m_layout->parentWidget();
    auto addGrid = [&]() {
        QGridLayout *grid = new QGridLayout;
        grid->setSpacing(6);
        for (int i = 0; i < m_columns; i++) {
            grid->setColumnStretch(i, 1);
        }
        m_layout->addLayout(grid);
        return grid;
    };

    QGridLayout *own = addGrid();
    Q_FOREACH (const QString &id, m_items) {
        addTile(own, id, true);
    }
    KisTouchTile *add = new KisTouchTile(KisIconUtils::loadIcon("touch-plus"), i18nc("Add a tool or action", "Add"), page);
    connect(add, &QAbstractButton::clicked, this, [this]() {
        KisActionFinder::choose(m_window, i18n("What would you like among your tools?"), false,
                                [this](const QString &id) { setItems(m_items + QStringList {id}); });
    });
    own->addWidget(add, own->count() / m_columns, own->count() % m_columns);

    m_layout->addWidget(KisTouch::heading(i18n("Other tools"), page));
    // In the order of the classic toolbox: by section, then priority
    QList<KoToolAction *> tools = m_window->viewManager()->toolManager()->toolActionList();
    std::stable_sort(tools.begin(), tools.end(), [](KoToolAction *a, KoToolAction *b) {
        return a->section() != b->section() ? a->section() < b->section() : a->priority() < b->priority();
    });
    QGridLayout *others = addGrid();
    Q_FOREACH (KoToolAction *tool, tools) {
        if (!m_items.contains(tool->id())) {
            addTile(others, tool->id(), false);
        }
    }
    m_layout->addWidget(KisTouch::note(i18n("Hold a tool to move it, or to put it among yours above."), page));
    m_layout->addStretch();
    updateChecked();
}

void KisTouchToolsPanel::updateChecked()
{
    const QString activeTool = m_window->viewManager()->toolManager()->activeToolId();
    for (auto it = m_buttons.begin(); it != m_buttons.end(); ++it) {
        if (!it.value()->isCheckable()) {
            continue;
        }
        QAction *action = KisActionCatalog::action(m_window, it.key());
        const bool isCheckableAction = action && action->isCheckable() && action->isChecked();
        it.value()->setChecked(it.key() == activeTool || (isCheckableAction && !it.key().contains(QLatin1String("Tool"))));
    }
}

void KisTouchToolsPanel::openItemMenu(const QString &id, bool own, QWidget *anchor)
{
    QMenu menu(this);
    menu.setStyleSheet(KisTouch::menuStyleSheet(palette()));
    menu.addSection(KisActionCatalog::entry(m_window, id).text);
    if (own) {
        const int position = m_items.indexOf(id);
        auto move = [this, position](int offset) {
            QStringList items = m_items;
            items.move(position, qBound(0, position + offset, items.size() - 1));
            setItems(items);
        };
        QAction *back = menu.addAction(i18n("Move back"));
        back->setEnabled(position > 0);
        connect(back, &QAction::triggered, this, [move]() { move(-1); });
        QAction *forward = menu.addAction(i18n("Move forward"));
        forward->setEnabled(position < m_items.size() - 1);
        connect(forward, &QAction::triggered, this, [move]() { move(1); });
        connect(menu.addAction(i18n("Take out of my tools")), &QAction::triggered, this, [this, id]() {
            QStringList items = m_items;
            items.removeAll(id);
            setItems(items);
        });
        menu.addSeparator();
        connect(menu.addAction(i18n("Back to the usual tools")), &QAction::triggered, this,
                [this]() { setItems(defaultItems()); });
    } else {
        connect(menu.addAction(i18n("Put among my tools")), &QAction::triggered, this,
                [this, id]() { setItems(m_items + QStringList {id}); });
    }
    menu.exec(anchor->mapToGlobal(QPoint(0, anchor->height() + 4)));
}

// ---- KisTouchReferencePanel

KisTouchReferencePanel::KisTouchReferencePanel(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
{
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(4, 0, 0, 0);
    QVBoxLayout *layout = nullptr;
    outer->addWidget(KisTouch::scrollArea(this, &layout));
    layout->setContentsMargins(0, 0, 8, 8);
    layout->setSpacing(8);
    QWidget *page = layout->parentWidget();

    auto addButton = [&](const QString &text, const char *button, bool primary = false) {
        QToolButton *result = KisTouch::textButton(text, page, primary);
        result->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect(result, &QToolButton::clicked, this, [this, button]() { press(button); });
        layout->addWidget(result);
    };
    addButton(i18n("Add a picture"), "bnAddReferenceImage", true);
    addButton(i18n("Paste a picture"), "bnPasteReferenceImage");
    addButton(i18n("From the current layer"), "bnAddReferenceImageFromCurrentLayer");
    addButton(i18n("From everything visible"), "bnAddReferenceImageFromVisible");

    m_shown = new QCheckBox(i18n("Show the reference pictures"), page);
    m_shown->setMinimumHeight(KisTouch::targetSize);
    connect(m_shown, &QCheckBox::clicked, this,
            [this]() { KisActionCatalog::run(m_window, "view_toggle_reference_images"); });
    layout->addWidget(m_shown);

    QToolButton *arrange = KisTouch::textButton(i18n("Move, resize or remove them"), page);
    arrange->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect(arrange, &QToolButton::clicked, this, [this]() {
        KisActionCatalog::run(m_window, "ToolReferenceImages");
        m_window->touchInterface()->sideBars()->open("sharedtooldocker");
    });
    layout->addWidget(arrange);
    layout->addWidget(KisTouch::note(i18n("The pictures lie around your drawing and are saved with it. "
                                          "Their opacity and color are in the tool settings."), page));
    layout->addStretch();
}

void KisTouchReferencePanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (QAction *action = KisActionCatalog::action(m_window, "view_toggle_reference_images")) {
        m_shown->setChecked(action->isChecked());
    }
}

void KisTouchReferencePanel::press(const char *buttonName)
{
    KisActionCatalog::run(m_window, "ToolReferenceImages");
    const QString name = QLatin1String(buttonName);
    // The tool brings its settings along, wherever they are shown
    QTimer::singleShot(0, this, [this, name]() {
        if (QAbstractButton *button = m_window->findChild<QAbstractButton *>(name)) {
            button->click();
        }
        m_shown->setChecked(true);
    });
}
