/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_ACTION_FINDER_H
#define KIS_ACTION_FINDER_H

#include <functional>

#include <QWidget>

#include "KisActionCatalog.h"

class QHBoxLayout;
class QLineEdit;
class QListView;
class QLabel;
class KisMainWindow;
class KisTouchOverlay;

/**
 * A searchable list of everything Krita can do, with categories to narrow it
 * down. Used to run something, and to choose what a button should do.
 */
class KRITAUI_EXPORT KisActionFinder : public QWidget
{
    Q_OBJECT
public:
    /// @p choosing also offers hold actions if @p withHoldActions, and keeps the chosen entry marked.
    KisActionFinder(KisMainWindow *window, bool choosing, bool withHoldActions, QWidget *parent);
    ~KisActionFinder() override;

    void setCurrentId(const QString &id);
    void setWithHoldActions(bool withHoldActions);
    void focusSearch();

    /// Leaves only the list, for a search field elsewhere.
    void setSearchOnly();
    void setSearch(const QString &text);
    void chooseFirst();
    void reload();

    /// Opens the finder over the window; choosing an entry runs it.
    static void open(KisMainWindow *window);

    /// Opens the finder to choose an action.
    static void choose(KisMainWindow *window,
                       const QString &title,
                       bool withHoldActions,
                       std::function<void(const QString &)> chosen);

Q_SIGNALS:
    void entryChosen(const QString &id);

private:
    void refilter();

private:
    class Model;
    class Delegate;

    KisMainWindow *m_window;
    bool m_choosing;
    bool m_withHoldActions;
    QLineEdit *m_search;
    QWidget *m_categories;
    QWidget *m_categoryArea;
    QHBoxLayout *m_categoryLayout;
    QListView *m_list;
    QLabel *m_empty;
    Model *m_model;
    QString m_category;
};

#endif
