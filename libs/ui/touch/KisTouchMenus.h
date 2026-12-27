/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOUCH_MENUS_H
#define KIS_TOUCH_MENUS_H

#include <QMap>
#include <QObject>
#include <QPoint>
#include <QPointer>

#include <kritaui_export.h>

class QCheckBox;
class QComboBox;
class QDialog;
class QMenu;
class QWidget;
class KisMainWindow;

/**
 * Makes everything that pops up in Krita fit for fingers while the touch
 * interface is on: menus become panels with large rows whose submenus open in
 * place, drop-down lists become the same, and the controls in dialogs grow.
 *
 * It works from the outside on the menus, lists and dialogs Krita has, so the
 * code that opens them stays as it is.
 *
 * A menu can say more about itself with the property "touchTitle".
 */
class KRITAUI_EXPORT KisTouchMenus : public QObject
{
    Q_OBJECT
public:
    explicit KisTouchMenus(KisMainWindow *window);
    ~KisTouchMenus() override;

    void setActive(bool active);

    /// Whether the touch interface is in use, for code that can do better than what comes from here.
    static bool isActive();

    /// Shows a check box as a line with a switch at its end.
    static void makeSwitch(QCheckBox *box);

    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showMenu(QMenu *menu);
    bool canOpen(QComboBox *box) const;
    void openList(QComboBox *box);
    void adaptDialog(QDialog *dialog);
    void setDimmed(bool dimmed);

private:
    KisMainWindow *m_window;
    QPointer<QWidget> m_dim;
    QPointer<QComboBox> m_pressedBox;
    QPoint m_pressPos;
    bool m_active {false};
};

#endif
