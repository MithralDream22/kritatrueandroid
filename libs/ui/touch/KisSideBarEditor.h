/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SIDE_BAR_EDITOR_H
#define KIS_SIDE_BAR_EDITOR_H

#include <QMap>
#include <QStringList>
#include <QWidget>

class QLabel;
class QTimer;
class KisMainWindow;
class KisTouchSideBars;

/**
 * Choosing which panels are in which side bar, and in which order, by dragging
 * them. A panel is picked up by its handle, by pulling it sideways or by
 * holding it down. Everything else scrolls the list.
 */
class KisSideBarEditor : public QWidget
{
    Q_OBJECT
public:
    KisSideBarEditor(KisTouchSideBars *bars, bool leftHanded, QWidget *parent);

    /// Where the explanation goes, it changes while a panel is dragged.
    void setHintLabel(QLabel *label);
    void useDefaults();

    static void open(KisMainWindow *window, KisTouchSideBars *bars);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    class Card;
    class Column;

    /// Where a dragged panel would go. Column 0 and 1 are the bars, 2 is everything else, -1 is nowhere.
    struct Target {
        int column {-1};
        int index {0};
        bool operator!=(const Target &rhs) const { return column != rhs.column || index != rhs.index; }
    };

    QStringList itemsOf(int column) const;
    bool isUpright() const;
    void arrange();
    void arrangeCards(int column, bool animated);
    Target targetAt(const QPoint &pos) const;
    Card *cardAt(const QPoint &pos) const;
    void startDrag();
    void moveDrag(const QPoint &pos);
    void endDrag(bool drop);
    void updateHint();

private:
    KisTouchSideBars *m_bars;
    bool m_leftHanded;
    QStringList m_items[2];
    Column *m_columns[3];
    QMap<QString, Card *> m_cards;
    QLabel *m_hint {nullptr};

    QTimer *m_holdTimer;
    QTimer *m_scrollTimer;
    Card *m_pressed {nullptr};
    Card *m_dragged {nullptr};
    int m_pressedColumn {-1};
    bool m_scrolling {false};
    QPoint m_pressPos;
    QPoint m_lastPos;
    QPoint m_grabOffset;
    Target m_target;
};

#endif
