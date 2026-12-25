/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisTouchToolRail.h"

#include <QAction>
#include <QGridLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KoCanvasResourceProvider.h>
#include <KoCanvasResourcesIds.h>
#include <KoColorDisplayRendererInterface.h>
#include <KoDualColorButton.h>
#include <KoToolManager.h>
#include <brushengine/kis_paintop_preset.h>
#include <kis_icon_utils.h>
#include <kis_image_config.h>

#include "KisActionCatalog.h"
#include "KisActionFinder.h"
#include "KisMainWindow.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "canvas/kis_canvas2.h"
#include "canvas/kis_display_color_converter.h"
#include "kis_canvas_resource_provider.h"
#include "kis_config.h"

namespace
{
QString plainText(const KisActionCatalog::Entry &entry)
{
    return entry.shortcut.isEmpty() ? entry.text
                                    : entry.text + " (" + entry.shortcut.toString(QKeySequence::NativeText) + ")";
}
}

KisTouchToolRail::KisTouchToolRail(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
{
    setObjectName("touchBar");
    setAttribute(Qt::WA_StyledBackground);
    setFixedWidth(64);

    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(8, 8, 0, 8);
    outer->setSpacing(6);
    QScrollArea *area = KisTouch::scrollArea(this, &m_layout);
    area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(area, 1);

    QToolButton *all = KisTouch::iconButton("hamburger_menu_dots", i18n("All tools"), this);
    connect(all, &QToolButton::clicked, this, &KisTouchToolRail::openAllTools);
    outer->addWidget(all);

    KisCanvasResourceProvider *provider = window->viewManager()->canvasResourceProvider();
    KoDualColorButton *colors = new KoDualColorButton(
        provider, KisDisplayColorConverter::dumbConverterInstance()->displayRendererInterface(), this, window);
    colors->setPopDialog(true);
    colors->setFixedSize(48, 48);
    connect(colors, SIGNAL(foregroundColorChanged(KoColor)), provider, SLOT(slotSetFGColor(KoColor)));
    connect(colors, SIGNAL(backgroundColorChanged(KoColor)), provider, SLOT(slotSetBGColor(KoColor)));
    connect(provider, SIGNAL(sigFGColorChanged(KoColor)), colors, SLOT(setForegroundColor(KoColor)));
    connect(provider, SIGNAL(sigBGColorChanged(KoColor)), colors, SLOT(setBackgroundColor(KoColor)));
    connect(window->viewManager(), &KisViewManager::viewChanged, colors, [window, colors]() {
        KisCanvas2 *canvas = window->viewManager()->canvasBase();
        const KisDisplayColorConverter *converter =
            canvas ? canvas->displayColorConverter() : KisDisplayColorConverter::dumbConverterInstance();
        colors->setDisplayRenderer(converter->displayRendererInterface());
    });
    outer->addWidget(colors);

    m_items = KisConfig(true).readList<QString>("TouchToolRail", defaultItems());
    connect(window->viewManager()->toolManager(), SIGNAL(changedTool(KoCanvasController*)), SLOT(updateChecked()));
    // Shown tools that were chosen before there was a canvas
    connect(window, SIGNAL(activeViewChanged()), SLOT(updateChecked()), Qt::QueuedConnection);
    rebuild();
}

QStringList KisTouchToolRail::defaultItems()
{
    return {"KritaShape/KisToolBrush", "erase_action", "KritaFill/KisToolFill", "KisToolTransform",
            "KritaTransform/KisToolMove", "KisToolSelectOutline", "KisToolSelectContiguous", "deselect",
            "KritaShape/KisToolLine", "KritaShape/KisToolRectangle", "KritaShape/KisToolEllipse", "SvgTextTool",
            "KisAssistantTool", "KisToolCrop"};
}

void KisTouchToolRail::setItems(const QStringList &items)
{
    if (m_items == items) {
        return;
    }
    m_items = items;
    m_items.removeDuplicates();
    KisConfig(false).writeList("TouchToolRail", m_items);
    rebuild();
}

void KisTouchToolRail::rebuild()
{
    KisTouch::clearLayout(m_layout);
    m_buttons.clear();
    QWidget *page = m_layout->parentWidget();

    Q_FOREACH (const QString &id, m_items) {
        const KisActionCatalog::Entry entry = KisActionCatalog::entry(m_window, id);
        if (entry.text.isEmpty()) {
            continue; // from a plugin that isn't there now
        }
        QToolButton *button = KisTouch::iconButton(QString(), plainText(entry), page);
        if (entry.icon.isNull()) {
            button->setText(entry.text.left(3));
        } else {
            button->setIcon(entry.icon);
        }
        connect(button, &QToolButton::clicked, this, [this, id]() {
            KisActionCatalog::run(m_window, id);
            updateChecked();
        });
        new KisTouchLongPress(button, [this, id, button]() { openItemMenu(id, button); });

        QAction *action = KisActionCatalog::action(m_window, id);
        const bool isTool = entry.category == i18n("Tools");
        button->setCheckable(isTool || (action && action->isCheckable()));
        if (action && !isTool) {
            connect(action, &QAction::changed, button, [this]() { updateChecked(); });
        }
        m_layout->addWidget(button);
        m_buttons[id] = button;
    }

    QToolButton *add = KisTouch::iconButton("list-add", i18n("Put something here"), page);
    connect(add, &QToolButton::clicked, this, [this]() {
        KisActionFinder::choose(m_window, i18n("What would you like at the side?"), false, [this](const QString &id) {
            setItems(m_items + QStringList {id});
        });
    });
    m_layout->addWidget(add);
    m_layout->addStretch();
    updateChecked();
}

void KisTouchToolRail::updateChecked()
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

void KisTouchToolRail::openItemMenu(const QString &id, QWidget *anchor)
{
    const int position = m_items.indexOf(id);
    auto move = [this, id, position](int offset) {
        QStringList items = m_items;
        items.move(position, qBound(0, position + offset, items.size() - 1));
        setItems(items);
    };
    QMenu menu(this);
    menu.setStyleSheet(KisTouch::menuStyleSheet(palette()));
    menu.addSection(KisActionCatalog::entry(m_window, id).text);
    QAction *up = menu.addAction(i18n("Move up"));
    up->setEnabled(position > 0);
    connect(up, &QAction::triggered, this, [move]() { move(-1); });
    QAction *down = menu.addAction(i18n("Move down"));
    down->setEnabled(position < m_items.size() - 1);
    connect(down, &QAction::triggered, this, [move]() { move(1); });
    connect(menu.addAction(i18n("Take away from here")), &QAction::triggered, this, [this, id]() {
        QStringList items = m_items;
        items.removeAll(id);
        setItems(items);
    });
    menu.addSeparator();
    connect(menu.addAction(i18n("Back to the usual tools")), &QAction::triggered, this, [this]() { setItems(defaultItems()); });
    menu.exec(anchor->mapToGlobal(QPoint(anchor->width() + 4, 0)));
}

void KisTouchToolRail::openAllTools()
{
    KisTouchOverlay *overlay = new KisTouchOverlay(m_window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(16, 10, 10, 16);
    overlay->addHeader(layout, i18n("All tools"));
    QVBoxLayout *content = nullptr;
    layout->addWidget(KisTouch::scrollArea(overlay->panel(), &content), 1);
    QGridLayout *grid = new QGridLayout;
    grid->setSpacing(6);
    content->addLayout(grid);
    content->addStretch();

    // In the order of the classic toolbox: by section, then priority
    QList<KoToolAction *> tools = m_window->viewManager()->toolManager()->toolActionList();
    std::stable_sort(tools.begin(), tools.end(), [](KoToolAction *a, KoToolAction *b) {
        return a->section() != b->section() ? a->section() < b->section() : a->priority() < b->priority();
    });
    const QString active = m_window->viewManager()->toolManager()->activeToolId();
    int count = 0;
    const int columns = 2;
    Q_FOREACH (KoToolAction *tool, tools) {
        const QString id = tool->id();
        const KisActionCatalog::Entry entry = KisActionCatalog::entry(m_window, id);
        if (entry.text.isEmpty()) {
            continue;
        }
        QToolButton *button = KisTouch::textButton(QStringLiteral(" ") + entry.text, content->parentWidget());
        button->setIcon(entry.icon);
        button->setIconSize(QSize(22, 22));
        button->setCheckable(true);
        button->setChecked(id == active);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        button->setToolTip(plainText(entry));
        connect(button, &QToolButton::clicked, overlay, [this, overlay, id]() {
            KisActionCatalog::run(m_window, id);
            overlay->closeOverlay();
        });
        grid->addWidget(button, count / columns, count % columns);
        count++;
    }
    overlay->openNextTo(this, QSize(480, 640));
}

// ---- KisTouchCanvasControls

KisTouchCanvasControls::KisTouchCanvasControls(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(6);
    auto actionButton = [&](const char *icon, const QString &toolTip, const QString &id) {
        QToolButton *button = KisTouch::iconButton(icon, toolTip, this);
        button->setFixedSize(52, 48);
        button->setAutoRepeat(true);
        button->setAutoRepeatDelay(450);
        button->setAutoRepeatInterval(110);
        connect(button, &QToolButton::clicked, this, [this, id]() { KisActionCatalog::run(m_window, id); });
        layout->addWidget(button);
    };
    actionButton("edit-undo", i18n("Undo"), "edit_undo");

    KisCanvasResourceProvider *provider = window->viewManager()->canvasResourceProvider();
    m_size = new KisTouchSlider(i18n("Brush size"), Qt::Vertical, this);
    m_size->setRange(1, qMin(1000, KisImageConfig(true).maxBrushSize()), 1, 3.0);
    m_size->setToolTip(i18n("Brush size"));
    connect(m_size, &KisTouchSlider::valueChanged, provider, &KisCanvasResourceProvider::setSize);
    layout->addWidget(m_size, 1);

    m_opacity = new KisTouchSlider(i18n("Opacity"), Qt::Vertical, this);
    m_opacity->setRange(0, 100, 0);
    m_opacity->setSuffix("%");
    m_opacity->setToolTip(i18n("Opacity"));
    connect(m_opacity, &KisTouchSlider::valueChanged, provider, [provider](qreal value) { provider->setOpacity(value / 100.0); });
    layout->addWidget(m_opacity, 1);

    actionButton("edit-redo", i18n("Redo"), "edit_redo");

    connect(provider->resourceManager(), SIGNAL(canvasResourceChanged(int,QVariant)),
            SLOT(slotResourceChanged(int,QVariant)));
    connect(provider, &KisCanvasResourceProvider::sigPaintOpPresetChanged, this, [this]() {
        slotResourceChanged(KoCanvasResource::Size, QVariant());
        slotResourceChanged(KoCanvasResource::Opacity, QVariant());
    });
    m_size->setValue(provider->size());
    m_opacity->setValue(provider->opacity() * 100);
}

void KisTouchCanvasControls::slotResourceChanged(int key, const QVariant &)
{
    KisCanvasResourceProvider *provider = m_window->viewManager()->canvasResourceProvider();
    if (key == KoCanvasResource::Size) {
        m_size->setValue(provider->size());
    } else if (key == KoCanvasResource::Opacity) {
        m_opacity->setValue(provider->opacity() * 100);
    }
}

void KisTouchCanvasControls::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    QColor window = palette().color(QPalette::Window);
    window.setAlpha(225);
    painter.setBrush(window);
    painter.drawRoundedRect(rect(), 15, 15);
}

void KisTouchCanvasControls::mousePressEvent(QMouseEvent *event)
{
    event->accept(); // don't draw underneath
}
