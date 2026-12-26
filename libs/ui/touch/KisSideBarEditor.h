/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_SIDE_BAR_EDITOR_H
#define KIS_SIDE_BAR_EDITOR_H

#include <QStringList>
#include <QWidget>

class QGridLayout;
class QVBoxLayout;
class KisMainWindow;
class KisTouchSideBars;

/// Choosing which panels are in which side bar, and in which order.
class KisSideBarEditor : public QWidget
{
    Q_OBJECT
public:
    KisSideBarEditor(KisTouchSideBars *bars, bool leftHanded, QWidget *parent);

    static void open(KisMainWindow *window, KisTouchSideBars *bars);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QWidget *createColumn(const QString &title, const QString &note, QVBoxLayout **rows);
    void rebuild();
    void apply();
    /// @p column 0 and 1 are the bars, 2 is everything else.
    void addRow(int column, const QString &id, int position);

private:
    KisTouchSideBars *m_bars;
    bool m_leftHanded;
    QStringList m_items[2];
    QGridLayout *m_grid;
    QWidget *m_columns[3];
    QVBoxLayout *m_rows[3];
};

#endif
