/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisDesktopGamepads.h"

#include <QGuiApplication>
#include <QMap>
#include <QSet>
#include <QTimer>

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <kis_debug.h>

#include "KisGamepadManager.h"

namespace
{
const int pollInterval = 10; // ms, while a controller is in use
const int searchInterval = 1000; // ms, while there is none

// How far a stick or trigger has to go to count as pressed and to let go again
const int pressAt = 32767 * 6 / 10;
const int releaseAt = 32767 * 4 / 10;

struct ButtonName {
    SDL_GameControllerButton button;
    const char *name;
};

const ButtonName buttonNames[] = {
    {SDL_CONTROLLER_BUTTON_A, "a"},
    {SDL_CONTROLLER_BUTTON_B, "b"},
    {SDL_CONTROLLER_BUTTON_X, "x"},
    {SDL_CONTROLLER_BUTTON_Y, "y"},
    {SDL_CONTROLLER_BUTTON_BACK, "select"},
    {SDL_CONTROLLER_BUTTON_GUIDE, "home"},
    {SDL_CONTROLLER_BUTTON_START, "start"},
    {SDL_CONTROLLER_BUTTON_LEFTSTICK, "l3"},
    {SDL_CONTROLLER_BUTTON_RIGHTSTICK, "r3"},
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, "l1"},
    {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, "r1"},
    {SDL_CONTROLLER_BUTTON_DPAD_UP, "up"},
    {SDL_CONTROLLER_BUTTON_DPAD_DOWN, "down"},
    {SDL_CONTROLLER_BUTTON_DPAD_LEFT, "left"},
    {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, "right"},
};

struct AxisNames {
    SDL_GameControllerAxis axis;
    const char *negative;
    const char *positive;
};

const AxisNames axisNames[] = {
    {SDL_CONTROLLER_AXIS_LEFTX, "ls_left", "ls_right"},
    {SDL_CONTROLLER_AXIS_LEFTY, "ls_up", "ls_down"},
    {SDL_CONTROLLER_AXIS_RIGHTX, "rs_left", "rs_right"},
    {SDL_CONTROLLER_AXIS_RIGHTY, "rs_up", "rs_down"},
    {SDL_CONTROLLER_AXIS_TRIGGERLEFT, nullptr, "l2"},
    {SDL_CONTROLLER_AXIS_TRIGGERRIGHT, nullptr, "r2"},
};
}

struct KisDesktopGamepads::Private {
    struct Device {
        SDL_GameController *controller {nullptr}; ///< if SDL knows its layout
        SDL_Joystick *joystick {nullptr}; ///< if it doesn't
        QString name;
        QSet<QString> pressed;
    };

    KisGamepadManager *manager {nullptr};
    QTimer timer;
    QMap<SDL_JoystickID, Device> devices;
    bool ready {false};

    void openNew();
    QSet<QString> read(const Device &device) const;
    void report(Device &device, const QSet<QString> &now);
    static void close(Device &device);
};

KisDesktopGamepads::KisDesktopGamepads(KisGamepadManager *manager)
    : QObject(manager)
    , d(new Private)
{
    d->manager = manager;

    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    // SDL has no window of its own here, so it always believes to be in the background.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        warnUI << "Game controllers are not available:" << SDL_GetError();
        return;
    }
    d->ready = true;
    // The state is read directly. Without this, events nobody takes would pile up.
    SDL_GameControllerEventState(SDL_IGNORE);
    SDL_JoystickEventState(SDL_IGNORE);

    connect(&d->timer, &QTimer::timeout, this, &KisDesktopGamepads::poll);
    d->timer.start(searchInterval);
}

KisDesktopGamepads::~KisDesktopGamepads()
{
    if (d->ready) {
        for (Private::Device &device : d->devices) {
            Private::close(device);
        }
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    }
}

void KisDesktopGamepads::Private::close(Device &device)
{
    if (device.controller) {
        SDL_GameControllerClose(device.controller);
    } else if (device.joystick) {
        SDL_JoystickClose(device.joystick);
    }
}

void KisDesktopGamepads::Private::openNew()
{
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        if (id < 0 || devices.contains(id)) {
            continue;
        }
        Device device;
        if (SDL_IsGameController(i)) {
            device.controller = SDL_GameControllerOpen(i);
            device.name = QString::fromUtf8(SDL_GameControllerNameForIndex(i));
        } else {
            device.joystick = SDL_JoystickOpen(i);
            device.name = QString::fromUtf8(SDL_JoystickNameForIndex(i));
        }
        // One that can't be opened is remembered as well, so that it isn't tried again and again
        devices.insert(id, device);
    }
}

QSet<QString> KisDesktopGamepads::Private::read(const Device &device) const
{
    QSet<QString> now;
    auto axis = [&](int value, const char *name) {
        if (name && value > (device.pressed.contains(name) ? releaseAt : pressAt)) {
            now.insert(name);
        }
    };

    if (device.controller) {
        for (const ButtonName &item : buttonNames) {
            if (SDL_GameControllerGetButton(device.controller, item.button)) {
                now.insert(item.name);
            }
        }
        for (const AxisNames &item : axisNames) {
            const int value = SDL_GameControllerGetAxis(device.controller, item.axis);
            axis(-value, item.negative);
            axis(value, item.positive);
        }
    } else if (device.joystick) {
        for (int i = 0; i < SDL_JoystickNumButtons(device.joystick); i++) {
            if (SDL_JoystickGetButton(device.joystick, i)) {
                now.insert(QStringLiteral("button%1").arg(i + 1));
            }
        }
        if (SDL_JoystickNumHats(device.joystick) > 0) {
            const Uint8 hat = SDL_JoystickGetHat(device.joystick, 0);
            if (hat & SDL_HAT_UP) now.insert("up");
            if (hat & SDL_HAT_DOWN) now.insert("down");
            if (hat & SDL_HAT_LEFT) now.insert("left");
            if (hat & SDL_HAT_RIGHT) now.insert("right");
        }
    }
    return now;
}

void KisDesktopGamepads::Private::report(Device &device, const QSet<QString> &now)
{
    // An action can open a dialog with an event loop of its own, and the next
    // poll comes from there. So the state has to be up to date before.
    const QSet<QString> released = device.pressed - now;
    const QSet<QString> pressed = now - device.pressed;
    const QString name = device.name;
    KisGamepadManager *target = manager;
    device.pressed = now;

    Q_FOREACH (const QString &button, released) {
        target->buttonEvent(button, false, name);
    }
    Q_FOREACH (const QString &button, pressed) {
        target->buttonEvent(button, true, name);
    }
}

void KisDesktopGamepads::poll()
{
    SDL_GameControllerUpdate();
    SDL_FlushEvents(SDL_JOYAXISMOTION, SDL_CONTROLLERSENSORUPDATE);
    d->openNew();

    const bool active = qApp->applicationState() == Qt::ApplicationActive;
    bool connected = false;
    Q_FOREACH (SDL_JoystickID id, d->devices.keys()) {
        if (!d->devices.contains(id)) {
            continue; // gone while an action was running
        }
        Private::Device &device = d->devices[id];
        if (!device.controller && !device.joystick) {
            continue;
        }
        const bool attached = device.controller ? SDL_GameControllerGetAttached(device.controller)
                                                : SDL_JoystickGetAttached(device.joystick);
        if (!attached) {
            Private::Device gone = device;
            d->devices.remove(id);
            d->report(gone, QSet<QString>());
            Private::close(gone);
            continue;
        }
        connected = true;
        // While another program is in front the buttons belong to that one
        d->report(device, active ? d->read(device) : QSet<QString>());
    }

    const int interval = connected && active ? pollInterval : searchInterval;
    if (d->timer.interval() != interval) {
        d->timer.setInterval(interval);
    }
}
