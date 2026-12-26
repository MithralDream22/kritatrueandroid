/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOUCH_SIDE_BARS_H
#define KIS_TOUCH_SIDE_BARS_H

#include <QHash>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <kritaui_export.h>

class QDockWidget;
class KisMainWindow;
class KisSideBarStrip;
class KisSlidingBar;
class KisTouchToolsPanel;

/**
 * The two bars that slide in from the sides, and the strips of icons that
 * open their panels.
 *
 * A panel is one of the interface's own (menu, tools, pens, workspaces,
 * reference pictures) or any of Krita's dockers. The dockers leave the main
 * window while the touch interface is on: the ones shown sit in a bar, the
 * others wait in a hidden widget. Whoever shows or hides a docker, such as
 * its entry in the menu, slides its panel in or out.
 *
 * The first bar is on the left for right-handed people, the second one on the
 * other side.
 */
class KRITAUI_EXPORT KisTouchSideBars : public QObject
{
    Q_OBJECT
public:
    enum Bar { First, Second };

    struct Panel {
        QString id;
        QString name;
        QString icon;
    };

    /// What is shown right now.
    enum Mode {
        Off,        ///< nothing, the classic interface is on
        MenuOnly,   ///< no picture is open
        Normal,
        CanvasOnly  ///< just the grips that lead back
    };

    KisTouchSideBars(KisMainWindow *window, QWidget *host);
    ~KisTouchSideBars() override;

    /// Takes the dockers out of the main window.
    void takeDockers();
    /// Gives them back, hidden.
    void giveDockersBack();

    void setMode(Mode mode);
    void setLeftHanded(bool leftHanded);
    void setThinGrips(bool thinGrips);

    /// Places everything in @p area. @return how much of it is left for the canvas.
    QRect arrange(const QRect &area);
    /// What the strips and the open bars leave free, after arrange().
    QRect freeArea() const { return m_free; }

    Panel panel(const QString &id) const;
    /// All panels there are, in the order of their names.
    QVector<Panel> allPanels() const;
    QStringList items(Bar bar) const;
    void setItems(const QStringList &first, const QStringList &second);
    static QStringList defaultItems(Bar bar);

    bool isOpen(const QString &id) const;
    void open(const QString &id);
    void close(const QString &id);
    void toggle(const QString &id);
    /// What a touch on the panel's icon does; with a second panel wanted it opens below the first.
    void tapped(Bar bar, const QString &id);
    /// Slides everything out, or in again as it was.
    void toggleAll();
    void closeUnpinned();

    /// The panels in both bars, which ones are open and pinned, as text for a workspace.
    QString state() const;
    void setState(const QString &state);
    /// Fits the bars to a workspace that was made with dockers in the classic window.
    void setClassicState(const QByteArray &dockerState);

    KisTouchToolsPanel *toolsPanel();

    /// Lets the pens panel make its bar wider for the settings beside the pens.
    void setWide(const QString &id, bool wide);

    /// The rectangles of what is visible, for the picture of a workspace.
    QVector<QRect> shownParts() const;

    void updateStyle();

    /// Everything of the side bars is above this in the stack of widgets.
    QWidget *lowestPart() const;

Q_SIGNALS:
    void sigLayoutChanged();
    void sigLeaveCanvasOnly();

public Q_SLOTS:
    void openEditor();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    friend class KisSlidingBar;
    friend class KisSideBarStrip;

    struct State {
        QStringList items;
        QString upper;
        QString lower;
        bool open {false};
        bool split {false}; ///< waiting for, or showing, a second panel
        bool pinned {false};
        int width {0};
    };

    QWidget *contentOf(const QString &id);
    void release(const QString &id);
    void update();
    void save();
    void closePanel(Bar bar, bool lower);
    int widthOf(Bar bar) const;
    /// Closes the other bar if both don't fit beside a usable piece of canvas.
    bool leaveRoom(Bar keep);
    bool onLeft(Bar bar) const { return (bar == First) != m_leftHanded; }
    bool stripShown(Bar bar) const;
    QStringList knownItems(const QStringList &items) const;

private:
    KisMainWindow *m_window;
    QWidget *m_host;
    QWidget *m_store; ///< where panels wait that aren't shown
    Mode m_mode {Off};
    bool m_leftHanded {false};
    bool m_thinGrips {false};
    bool m_moving {false}; ///< dockers get shown and hidden by us
    QRect m_area;
    QRect m_free;
    State m_state[2];
    State m_before[2];
    KisSlidingBar *m_bars[2];
    KisSideBarStrip *m_strips[2];
    QWidget *m_grips[2];
    QMap<QString, QPointer<QDockWidget>> m_dockers;
    QHash<QString, QPointer<QWidget>> m_titleBars;
    QHash<QString, QPointer<QWidget>> m_own;
    QString m_wide;
    int m_fingers {0};
};

#endif
