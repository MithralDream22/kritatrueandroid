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

class QBoxLayout;
class QToolButton;
class KisMainWindow;
class KisPenButton;
class KisSignalCompressor;

/**
 * The user's pens, as a tray along the bottom or as a strip at the side.
 * Touching a pen takes it, touching it again opens its settings, holding it
 * down offers to arrange the tray.
 */
class KRITAUI_EXPORT KisPenTray : public QWidget
{
    Q_OBJECT
public:
    KisPenTray(KisMainWindow *window, QWidget *parent);
    ~KisPenTray() override;

    void setOrientation(Qt::Orientation orientation);
    Qt::Orientation orientation() const { return m_orientation; }

    static void selectPen(KisMainWindow *window, const QString &name);

    /// Asks for a name and saves the current settings as a new variant of the current pen.
    static void saveAsVariant(KisMainWindow *window);
    static void saveCurrentPen(KisMainWindow *window);
    static void undoChanges(KisMainWindow *window);

public Q_SLOTS:
    void openPenSettings();
    void openPenLibrary();

Q_SIGNALS:
    void sigMoveRequested();

private Q_SLOTS:
    void rebuild();
    void updateState();
    void slotPresetChanged();

private:
    void openPenMenu(const QString &pen, QWidget *anchor);
    KisPaintOpPresetSP currentPreset() const;

private:
    KisMainWindow *m_window;
    Qt::Orientation m_orientation {Qt::Horizontal};
    QBoxLayout *m_layout;
    QList<KisPenButton *> m_buttons;
    QList<QToolButton *> m_variantButtons;
    QToolButton *m_undoButton {nullptr};
    QToolButton *m_saveButton {nullptr};
    QToolButton *m_settingsButton {nullptr};
    QString m_shownPen;
    KisSignalCompressor *m_rebuildCompressor;
    KisSignalAutoConnectionsStore m_presetConnections;
};

#endif
