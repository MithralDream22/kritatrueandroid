/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_CONTROLLER_EDITOR_H
#define KIS_CONTROLLER_EDITOR_H

#include <QWidget>

#include <kritaui_export.h>

class QBoxLayout;
class QLabel;
class QToolButton;
class KisActionFinder;
class KisMainWindow;

/**
 * Maps the buttons of a controller. Touching a button in the picture or its
 * label, or pressing it on the controller, selects it; choosing an entry in the list
 * next to it sets what it does.
 */
class KRITAUI_EXPORT KisControllerEditor : public QWidget
{
    Q_OBJECT
public:
    KisControllerEditor(KisMainWindow *window, QWidget *parent);
    ~KisControllerEditor() override;

    /// The buttons that belong to the whole page, to be put into a header.
    QWidget *toolBar() const { return m_toolBar; }

    static void open(KisMainWindow *window);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    class Picture;

    void select(const QString &button);
    void setHoldSide(bool hold);
    void updateTexts();
    void assign(const QString &id);
    void setTurned(bool turned);
    void openLayoutMenu();
    void setTesting(bool testing);

private:
    KisMainWindow *m_window;
    QBoxLayout *m_body;
    QWidget *m_toolBar;
    Picture *m_picture;
    QToolButton *m_levelButton;
    QToolButton *m_turnedButton;
    QWidget *m_editSide;
    QLabel *m_testNote;
    QLabel *m_deviceLabel;
    QLabel *m_selectedLabel;
    QLabel *m_printedLabel;
    QToolButton *m_layoutButton;
    QToolButton *m_testButton;
    QToolButton *m_tapButton;
    QToolButton *m_holdButton;
    QToolButton *m_clearButton;
    KisActionFinder *m_finder;
    QString m_selected;
    bool m_holdSide {false};
    bool m_testing {false};
};

#endif
