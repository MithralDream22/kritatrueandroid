/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISDESKTOPGAMEPADS_H
#define KISDESKTOPGAMEPADS_H

#include <QObject>
#include <QScopedPointer>

class KisGamepadManager;

/**
 * Reads game controllers on desktop systems through SDL and reports them to
 * KisGamepadManager with the same button names that Android uses.
 *
 * The state is polled on the main thread: often while a controller is
 * connected and Krita is in front, rarely otherwise.
 */
class KisDesktopGamepads : public QObject
{
    Q_OBJECT
public:
    explicit KisDesktopGamepads(KisGamepadManager *manager);
    ~KisDesktopGamepads() override;

private Q_SLOTS:
    void poll();

private:
    struct Private;
    const QScopedPointer<Private> d;
};

#endif // KISDESKTOPGAMEPADS_H
