/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOUCH_TOOL_RAIL_H
#define KIS_TOUCH_TOOL_RAIL_H

#include <QMap>
#include <QStringList>
#include <QWidget>

#include <kritaui_export.h>

class QToolButton;
class QVBoxLayout;
class KisMainWindow;
class KisTouchSlider;

/**
 * The tools and actions the user wants at hand, at the side of the canvas.
 * Anything from the finder can be put there.
 */
class KRITAUI_EXPORT KisTouchToolRail : public QWidget
{
    Q_OBJECT
public:
    KisTouchToolRail(KisMainWindow *window, QWidget *parent);

    QStringList items() const { return m_items; }
    void setItems(const QStringList &items);
    static QStringList defaultItems();

private Q_SLOTS:
    void rebuild();
    void updateChecked();

private:
    void openItemMenu(const QString &id, QWidget *anchor);
    void openAllTools();

private:
    KisMainWindow *m_window;
    QStringList m_items;
    QVBoxLayout *m_layout;
    QMap<QString, QToolButton *> m_buttons;
};

/// Undo, redo, brush size and opacity, floating over the canvas next to the tools.
class KRITAUI_EXPORT KisTouchCanvasControls : public QWidget
{
    Q_OBJECT
public:
    KisTouchCanvasControls(KisMainWindow *window, QWidget *parent);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private Q_SLOTS:
    void slotResourceChanged(int key, const QVariant &value);

private:
    KisMainWindow *m_window;
    KisTouchSlider *m_size;
    KisTouchSlider *m_opacity;
};

#endif
