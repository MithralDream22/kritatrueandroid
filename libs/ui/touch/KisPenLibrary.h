/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PEN_LIBRARY_H
#define KIS_PEN_LIBRARY_H

#include <QWidget>

#include <kritaui_export.h>

class QLineEdit;
class QListView;
class KisMainWindow;
class KisTagFilterResourceProxyModel;

/**
 * All pens, by tag and by name. Touching one takes it, touching its star puts
 * it into the user's own pens or takes it out.
 */
class KRITAUI_EXPORT KisPenLibrary : public QWidget
{
    Q_OBJECT
public:
    KisPenLibrary(KisMainWindow *window, QWidget *parent);

    static void open(KisMainWindow *window);

Q_SIGNALS:
    void penChosen(const QString &name);

private:
    class Delegate;

    QLineEdit *m_search;
    QListView *m_list;
    KisTagFilterResourceProxyModel *m_model;
};

#endif
