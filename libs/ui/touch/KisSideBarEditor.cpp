/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisSideBarEditor.h"

#include <functional>

#include <QGridLayout>
#include <QLabel>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <kis_icon_utils.h>

#include "KisMainWindow.h"
#include "KisTouchInterface.h"
#include "KisTouchSideBars.h"
#include "KisTouchWidgets.h"

KisSideBarEditor::KisSideBarEditor(KisTouchSideBars *bars, bool leftHanded, QWidget *parent)
    : QWidget(parent)
    , m_bars(bars)
    , m_leftHanded(leftHanded)
    , m_grid(new QGridLayout(this))
{
    m_items[0] = bars->items(KisTouchSideBars::First);
    m_items[1] = bars->items(KisTouchSideBars::Second);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setSpacing(12);
    const QString left = i18n("Left bar");
    const QString right = i18n("Right bar");
    const QString hint = i18n("Touch an arrow to move a panel.");
    m_columns[0] = createColumn(leftHanded ? right : left, hint, &m_rows[0]);
    m_columns[1] = createColumn(leftHanded ? left : right, hint, &m_rows[1]);
    m_columns[2] = createColumn(i18n("Not in a bar"), i18n("The menu still opens these, under Settings, Dockers."), &m_rows[2]);
    rebuild();
}

QWidget *KisSideBarEditor::createColumn(const QString &title, const QString &note, QVBoxLayout **rows)
{
    QWidget *column = new QWidget(this);
    column->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    QVBoxLayout *layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(KisTouch::heading(title, column));
    layout->addWidget(KisTouch::note(note, column));
    QScrollArea *area = KisTouch::scrollArea(column, rows);
    layout->addWidget(area, 1);
    return column;
}

void KisSideBarEditor::rebuild()
{
    for (QVBoxLayout *rows : m_rows) {
        KisTouch::clearLayout(rows);
    }
    for (int column = 0; column < 2; column++) {
        for (int i = 0; i < m_items[column].size(); i++) {
            addRow(column, m_items[column][i], i);
        }
    }
    Q_FOREACH (const KisTouchSideBars::Panel &panel, m_bars->allPanels()) {
        if (!m_items[0].contains(panel.id) && !m_items[1].contains(panel.id)) {
            addRow(2, panel.id, 0);
        }
    }
    for (QVBoxLayout *rows : m_rows) {
        rows->addStretch();
    }
}

void KisSideBarEditor::addRow(int column, const QString &id, int position)
{
    QWidget *parent = m_rows[column]->parentWidget();
    const KisTouchSideBars::Panel panel = m_bars->panel(id);
    QHBoxLayout *row = new QHBoxLayout;
    row->setSpacing(0);
    QLabel *icon = new QLabel(parent);
    icon->setFixedWidth(36);
    icon->setAlignment(Qt::AlignCenter);
    icon->setPixmap(KisIconUtils::loadIcon(panel.icon.isEmpty() ? QStringLiteral("touch-panel") : panel.icon).pixmap(22, 22));
    row->addWidget(icon);
    QLabel *name = new QLabel(panel.name, parent);
    name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    name->setToolTip(panel.name);
    row->addWidget(name, 1);

    auto addButton = [&](const char *iconName, const QString &toolTip, std::function<void()> change) {
        QToolButton *button = KisTouch::iconButton(QLatin1String(iconName), toolTip, parent);
        connect(button, &QToolButton::clicked, this, [this, change]() {
            change();
            apply();
        });
        row->addWidget(button);
        return button;
    };
    const char *toFirst = m_leftHanded ? "touch-right" : "touch-left";
    const char *toSecond = m_leftHanded ? "touch-left" : "touch-right";
    if (column == 2) {
        addButton(toFirst, m_leftHanded ? i18n("To the right bar") : i18n("To the left bar"), [this, id]() { m_items[0] << id; });
        addButton(toSecond, m_leftHanded ? i18n("To the left bar") : i18n("To the right bar"), [this, id]() { m_items[1] << id; });
    } else {
        QToolButton *up = addButton("touch-up", i18n("Move up"), [this, column, position]() {
            if (position > 0) {
                m_items[column].move(position, position - 1);
            }
        });
        up->setEnabled(position > 0);
        QToolButton *out = addButton("touch-close", i18n("Take out of the bar"), [this, column, id]() { m_items[column].removeAll(id); });
        out->setEnabled(id != QLatin1String("menu"));
        addButton(column == 0 ? toSecond : toFirst, i18n("To the other bar"), [this, column, id]() {
            m_items[column].removeAll(id);
            m_items[1 - column] << id;
        });
    }
    m_rows[column]->addLayout(row);
}

void KisSideBarEditor::apply()
{
    m_bars->setItems(m_items[0], m_items[1]);
    rebuild();
}

void KisSideBarEditor::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    for (QWidget *column : m_columns) {
        m_grid->removeWidget(column);
    }
    const int first = m_leftHanded ? 1 : 0;
    // Upright, the panels that aren't in a bar go below the bars
    if (width() < 760) {
        m_grid->addWidget(m_columns[0], 0, first);
        m_grid->addWidget(m_columns[1], 0, 1 - first);
        m_grid->addWidget(m_columns[2], 1, 0, 1, 2);
        m_grid->setColumnStretch(2, 0);
        m_grid->setRowStretch(1, 1);
    } else {
        m_grid->addWidget(m_columns[0], 0, 2 * first);
        m_grid->addWidget(m_columns[2], 0, 1);
        m_grid->addWidget(m_columns[1], 0, 2 - 2 * first);
        m_grid->setColumnStretch(2, 1);
        m_grid->setRowStretch(1, 0);
    }
    m_grid->setColumnStretch(0, 1);
    m_grid->setColumnStretch(1, 1);
    m_grid->setRowStretch(0, 1);
}

void KisSideBarEditor::open(KisMainWindow *window, KisTouchSideBars *bars)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(20, 12, 12, 16);
    layout->setSpacing(10);
    overlay->addHeader(layout, i18n("Panels in the side bars"));
    KisSideBarEditor *editor = new KisSideBarEditor(bars, window->touchInterface()->leftHanded(), overlay->panel());
    layout->addWidget(editor, 1);
    QHBoxLayout *actions = new QHBoxLayout;
    actions->addWidget(KisTouch::note(i18n("A saved workspace remembers this."), overlay->panel()), 1);
    QToolButton *reset = KisTouch::textButton(i18n("Back to the usual panels"), overlay->panel());
    connect(reset, &QToolButton::clicked, editor, [editor]() {
        editor->m_items[0] = editor->m_bars->defaultItems(KisTouchSideBars::First);
        editor->m_items[1] = editor->m_bars->defaultItems(KisTouchSideBars::Second);
        editor->apply();
    });
    actions->addWidget(reset);
    QToolButton *done = KisTouch::textButton(i18n("Done"), overlay->panel(), true);
    connect(done, &QToolButton::clicked, overlay, &KisTouchOverlay::closeOverlay);
    actions->addWidget(done);
    layout->addLayout(actions);
    overlay->openCentered();
}
