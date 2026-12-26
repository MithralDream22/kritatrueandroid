/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PENS_PANEL_H
#define KIS_PENS_PANEL_H

#include <QList>
#include <QWidget>

#include <kis_signal_auto_connection.h>
#include <kritaui_export.h>

class QHBoxLayout;
class QToolButton;
class QVBoxLayout;
class KisMainWindow;
class KisPenCard;
class KisSignalCompressor;
class KisTouchRow;

/**
 * The user's pens in a list. Below the pen in use are its variants, and its
 * settings open beside the list.
 */
class KRITAUI_EXPORT KisPensPanel : public QWidget
{
    Q_OBJECT
public:
    KisPensPanel(KisMainWindow *window, QWidget *parent);

    void showSettings(bool shown);

Q_SIGNALS:
    void sigWideWanted(bool wide);
    /// A dialog comes up, the panel is in its way.
    void sigDone();

protected:
    void resizeEvent(QResizeEvent *event) override;

private Q_SLOTS:
    void rebuild();
    void updateState();
    void slotPresetChanged();

private:
    void arrange();

private:
    KisMainWindow *m_window;
    QWidget *m_list;
    QVBoxLayout *m_rows;
    QWidget *m_settingsArea;
    QToolButton *m_back;
    KisPenCard *m_card {nullptr};
    QWidget *m_changes;
    QToolButton *m_settingsButton {nullptr};
    KisTouchRow *m_currentPen {nullptr};
    KisTouchRow *m_currentVariant {nullptr};
    bool m_settingsShown {false};
    KisSignalCompressor *m_rebuildCompressor;
    KisSignalAutoConnectionsStore m_presetConnections;
};

#endif
