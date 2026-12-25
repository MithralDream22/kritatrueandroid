/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_PEN_CARD_H
#define KIS_PEN_CARD_H

#include <QWidget>

#include <kis_signal_auto_connection.h>
#include <brushengine/kis_uniform_paintop_property.h>
#include <kis_types.h>
#include <kritaui_export.h>

class QHBoxLayout;
class QLabel;
class QToolButton;
class QVBoxLayout;
class KisMainWindow;

/**
 * The settings of the current pen that are changed all the time, together
 * with its variants and what to do with the changes. Everything else is one
 * touch away in the brush editor.
 */
class KRITAUI_EXPORT KisPenCard : public QWidget
{
    Q_OBJECT
public:
    KisPenCard(KisMainWindow *window, QWidget *parent);

    static void open(KisMainWindow *window, QWidget *anchor);

Q_SIGNALS:
    void closeRequested();

private:
    void rebuild();
    void updateChanged();
    void addPressure(QVBoxLayout *layout, KisPaintOpPresetSP preset);

private:
    KisMainWindow *m_window;
    QVBoxLayout *m_layout;
    QLabel *m_state {nullptr};
    QToolButton *m_undoButton {nullptr};
    QToolButton *m_saveButton {nullptr};
    KisPaintOpPresetSP m_preset;
    QList<KisUniformPaintOpPropertySP> m_properties;
    KisSignalAutoConnectionsStore m_connections;
};

#endif
