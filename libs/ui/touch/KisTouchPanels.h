/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOUCH_PANELS_H
#define KIS_TOUCH_PANELS_H

#include <functional>

#include <QMap>
#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <kritaui_export.h>

class QAbstractButton;
class QCheckBox;
class QLabel;
class QLineEdit;
class QMenu;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;
class KisActionFinder;
class KisMainWindow;

/// The menu bar as a list to step into, with a search over everything.
class KRITAUI_EXPORT KisTouchMenuPanel : public QWidget
{
    Q_OBJECT
public:
    KisTouchMenuPanel(KisMainWindow *window, QWidget *parent);

Q_SIGNALS:
    /// Something was started, the panel is no longer needed.
    void sigDone();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void rebuild();
    void enter(QMenu *menu);
    void addActions(const QList<QAction *> &actions);
    void run(std::function<void()> callback);

private:
    KisMainWindow *m_window;
    QList<QPointer<QMenu>> m_path;
    QLineEdit *m_search;
    QToolButton *m_back;
    QLabel *m_picture;
    QStackedWidget *m_pages;
    QVBoxLayout *m_rows;
    KisActionFinder *m_finder;
};

/// The user's own choice of tools and actions, and below them every other tool.
class KRITAUI_EXPORT KisTouchToolsPanel : public QWidget
{
    Q_OBJECT
public:
    KisTouchToolsPanel(KisMainWindow *window, QWidget *parent);

    QStringList items() const { return m_items; }
    void setItems(const QStringList &items);
    static QStringList defaultItems();

protected:
    void resizeEvent(QResizeEvent *event) override;

private Q_SLOTS:
    void updateChecked();

private:
    void rebuild();
    void addTile(class QGridLayout *grid, const QString &id, bool own);
    void openItemMenu(const QString &id, bool own, QWidget *anchor);

private:
    KisMainWindow *m_window;
    QStringList m_items;
    QVBoxLayout *m_layout;
    QMap<QString, QAbstractButton *> m_buttons;
    int m_columns {3};
};

/// Adding pictures to look at while drawing, and what can be done with them.
class KRITAUI_EXPORT KisTouchReferencePanel : public QWidget
{
    Q_OBJECT
public:
    KisTouchReferencePanel(KisMainWindow *window, QWidget *parent);

protected:
    void showEvent(QShowEvent *event) override;

private:
    /// Clicks a button of the reference images tool.
    void press(const char *buttonName);

private:
    KisMainWindow *m_window;
    QCheckBox *m_shown;
};

#endif
