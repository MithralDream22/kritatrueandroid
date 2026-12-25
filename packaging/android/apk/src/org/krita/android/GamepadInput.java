/*
 * This file is part of the KDE project
 * SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

package org.krita.android;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.util.HashSet;
import java.util.Locale;
import java.util.Set;

/**
 * Reads game controllers and drawing remotes and reports their buttons to the
 * native side by name. Covers the modes such remotes can be switched to:
 * <ul>
 * <li>X-input and Android mode: buttons with proper key codes, the D-pad and
 * the triggers as axes</li>
 * <li>D-input mode: some controllers only send numbered buttons</li>
 * <li>keyboard mode: plain keys, taken only from devices that call themselves
 * 8BitDo and only for keys the user has mapped</li>
 * </ul>
 */
class GamepadInput {
    private static final float PRESS = 0.55f;
    private static final float RELEASE = 0.35f;

    private final Set<String> pressed = new HashSet<>();

    boolean handleKey(KeyEvent event) {
        final int action = event.getAction();
        if (action != KeyEvent.ACTION_DOWN && action != KeyEvent.ACTION_UP) {
            return false;
        }

        final InputDevice device = event.getDevice();
        String button = null;
        if (KeyEvent.isGamepadButton(event.getKeyCode()) || isGamepad(device)) {
            button = buttonName(event.getKeyCode());
        }
        if (button == null && isRemote(device) && !KeyEvent.isModifierKey(event.getKeyCode())) {
            final String key = keyName(event.getKeyCode());
            // Also let go of a key that got unmapped while it was down.
            if (JNIWrappers.gamepadWantsButton(key) || pressed.contains(key)) {
                button = key;
            }
        }
        if (button == null) {
            return false;
        }

        // Holding is timed on the native side, auto-repeat would confuse it.
        if (event.getRepeatCount() == 0) {
            set(button, action == KeyEvent.ACTION_DOWN, nameOf(device));
        }
        return true;
    }

    boolean handleMotion(MotionEvent event) {
        if (!event.isFromSource(InputDevice.SOURCE_JOYSTICK) || event.getActionMasked() != MotionEvent.ACTION_MOVE) {
            return false;
        }
        final String device = nameOf(event.getDevice());

        axisPair(event.getAxisValue(MotionEvent.AXIS_HAT_X), "left", "right", device);
        axisPair(event.getAxisValue(MotionEvent.AXIS_HAT_Y), "up", "down", device);
        axisPair(event.getAxisValue(MotionEvent.AXIS_X), "ls_left", "ls_right", device);
        axisPair(event.getAxisValue(MotionEvent.AXIS_Y), "ls_up", "ls_down", device);

        // Most controllers have trigger axes and the right stick on Z and RZ.
        // Some older ones have the stick on RX and RY and the triggers on Z
        // and RZ, where a resting trigger may read -1.
        final InputDevice input = event.getDevice();
        final boolean hasTriggers = hasAxis(input, MotionEvent.AXIS_LTRIGGER) || hasAxis(input, MotionEvent.AXIS_BRAKE);
        if (!hasTriggers && hasAxis(input, MotionEvent.AXIS_RX) && hasAxis(input, MotionEvent.AXIS_RY)) {
            trigger("l2", event.getAxisValue(MotionEvent.AXIS_Z), device);
            trigger("r2", event.getAxisValue(MotionEvent.AXIS_RZ), device);
            axisPair(event.getAxisValue(MotionEvent.AXIS_RX), "rs_left", "rs_right", device);
            axisPair(event.getAxisValue(MotionEvent.AXIS_RY), "rs_up", "rs_down", device);
        } else {
            trigger("l2", Math.max(event.getAxisValue(MotionEvent.AXIS_LTRIGGER),
                    event.getAxisValue(MotionEvent.AXIS_BRAKE)), device);
            trigger("r2", Math.max(event.getAxisValue(MotionEvent.AXIS_RTRIGGER),
                    event.getAxisValue(MotionEvent.AXIS_GAS)), device);
            axisPair(event.getAxisValue(MotionEvent.AXIS_Z), "rs_left", "rs_right", device);
            axisPair(event.getAxisValue(MotionEvent.AXIS_RZ), "rs_up", "rs_down", device);
        }
        return true;
    }

    void releaseAll() {
        pressed.clear();
        JNIWrappers.gamepadButton(null, null, false);
    }

    private void axisPair(float value, String negative, String positive, String device) {
        trigger(negative, -value, device);
        trigger(positive, value, device);
    }

    private void trigger(String button, float value, String device) {
        // Buttons that also report as a key are left alone while the axis rests.
        final String source = "axis:" + button;
        final boolean down = pressed.contains(source);
        if (!down && value > PRESS) {
            pressed.add(source);
            set(button, true, device);
        } else if (down && value < RELEASE) {
            pressed.remove(source);
            set(button, false, device);
        }
    }

    private void set(String button, boolean down, String device) {
        final boolean changed = down ? pressed.add(button) : pressed.remove(button);
        if (changed) {
            JNIWrappers.gamepadButton(button, device, down);
        }
    }

    private static boolean hasAxis(InputDevice device, int axis) {
        return device != null && device.getMotionRange(axis) != null;
    }

    private static boolean isGamepad(InputDevice device) {
        // Some keyboard covers claim to be controllers; their arrow keys are just arrow keys.
        if (device == null || device.isVirtual()
                || device.getKeyboardType() == InputDevice.KEYBOARD_TYPE_ALPHABETIC) {
            return false;
        }
        final int sources = device.getSources();
        return (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    private static boolean isRemote(InputDevice device) {
        return device != null && device.getName() != null
                && device.getName().toLowerCase(Locale.ROOT).contains("8bitdo");
    }

    private static String nameOf(InputDevice device) {
        return device == null || device.getName() == null ? "" : device.getName();
    }

    private static String keyName(int keyCode) {
        return "key_" + KeyEvent.keyCodeToString(keyCode).replace("KEYCODE_", "").toLowerCase(Locale.ROOT);
    }

    /** The name of a controller button, or null for keys that aren't one. */
    private static String buttonName(int keyCode) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_BUTTON_A: return "a";
            case KeyEvent.KEYCODE_BUTTON_B: return "b";
            case KeyEvent.KEYCODE_BUTTON_C: return "c";
            case KeyEvent.KEYCODE_BUTTON_X: return "x";
            case KeyEvent.KEYCODE_BUTTON_Y: return "y";
            case KeyEvent.KEYCODE_BUTTON_Z: return "z";
            case KeyEvent.KEYCODE_BUTTON_L1: return "l1";
            case KeyEvent.KEYCODE_BUTTON_R1: return "r1";
            case KeyEvent.KEYCODE_BUTTON_L2: return "l2";
            case KeyEvent.KEYCODE_BUTTON_R2: return "r2";
            case KeyEvent.KEYCODE_BUTTON_THUMBL: return "l3";
            case KeyEvent.KEYCODE_BUTTON_THUMBR: return "r3";
            case KeyEvent.KEYCODE_BUTTON_START: return "start";
            case KeyEvent.KEYCODE_BUTTON_SELECT:
            case KeyEvent.KEYCODE_BACK: return "select";
            case KeyEvent.KEYCODE_BUTTON_MODE: return "home";
            case KeyEvent.KEYCODE_DPAD_UP: return "up";
            case KeyEvent.KEYCODE_DPAD_DOWN: return "down";
            case KeyEvent.KEYCODE_DPAD_LEFT: return "left";
            case KeyEvent.KEYCODE_DPAD_RIGHT: return "right";
            default:
                if (keyCode >= KeyEvent.KEYCODE_BUTTON_1 && keyCode <= KeyEvent.KEYCODE_BUTTON_16) {
                    return "button" + (keyCode - KeyEvent.KEYCODE_BUTTON_1 + 1);
                }
                return null;
        }
    }
}
