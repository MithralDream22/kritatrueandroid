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
class KisPresetLivePreviewView;

/**
 * The settings of the current pen that are changed all the time, with a line
 * drawn by it. Everything else is one touch away in the brush editor.
 */
class KRITAUI_EXPORT KisPenCard : public QWidget
{
    Q_OBJECT
public:
    KisPenCard(KisMainWindow *window, QWidget *parent);

    ~KisPenCard() override;

Q_SIGNALS:
    void closeRequested();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void rebuild();
    void updateChanged();
    void addPressure(QVBoxLayout *layout, KisPaintOpPresetSP preset);

private:
    KisMainWindow *m_window;
    QVBoxLayout *m_layout;
    QLabel *m_state {nullptr};
    KisPresetLivePreviewView *m_preview;
    QWidget *m_content {nullptr};
    KisPaintOpPresetSP m_preset;
    QList<KisUniformPaintOpPropertySP> m_properties;
    KisSignalAutoConnectionsStore m_connections;
};

#endif
