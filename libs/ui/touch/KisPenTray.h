/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PEN_TRAY_H
#define KIS_PEN_TRAY_H

#include <QList>
#include <QWidget>

#include <kis_signal_auto_connection.h>
#include <kis_types.h>
#include <kritaui_export.h>

class QHBoxLayout;
class KisMainWindow;
class KisPenButton;
class KisSignalCompressor;

/**
 * The user's pens in a small panel over the bottom of the canvas, for those
 * who want them there besides the side bar. Touching a pen takes it, touching
 * it again asks for its settings, holding it down offers to arrange the pens.
 *
 * Everything else that can be done with pens is here, too, as functions.
 */
class KRITAUI_EXPORT KisPenTray : public QWidget
{
    Q_OBJECT
public:
    KisPenTray(KisMainWindow *window, QWidget *parent);
    ~KisPenTray() override;

    /// The size it wants if there is no more than @p width.
    QSize sizeFor(int width) const;

    /// The user's own pens, or the ones of the radial menu until there are any.
    static QStringList shownPens(KisMainWindow *window);
    static void selectPen(KisMainWindow *window, const QString &name);

    /// Asks for a name and saves the current settings as a new variant of the current pen.
    static void saveAsVariant(KisMainWindow *window);
    static void saveCurrentPen(KisMainWindow *window);
    static void undoChanges(KisMainWindow *window);

    /// Offers to move, join and remove a pen of the user's.
    static void openPenMenu(KisMainWindow *window, const QString &pen, bool horizontal, QWidget *anchor);

    /// Offers to rename, duplicate and delete a variant.
    static void openVariantMenu(KisMainWindow *window, const QString &variant, QWidget *anchor);

Q_SIGNALS:
    void sigSettingsWanted();
    void sigSizeChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private Q_SLOTS:
    void rebuild();
    void updateState();
    void slotPresetChanged();

private:
    KisMainWindow *m_window;
    QHBoxLayout *m_pens;
    QList<KisPenButton *> m_buttons;
    KisSignalCompressor *m_rebuildCompressor;
    KisSignalAutoConnectionsStore m_presetConnections;
};

#endif
