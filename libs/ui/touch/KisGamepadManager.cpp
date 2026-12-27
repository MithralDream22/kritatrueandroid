/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisGamepadManager.h"

#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QGlobalStatic>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QSet>
#include <QTimer>
#include <QVector>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include "KisActionCatalog.h"
#include "KisMainWindow.h"
#include "KisPart.h"
#include "KisViewManager.h"
#include "canvas/kis_canvas2.h"
#include "canvas/kis_abstract_canvas_widget.h"
#include "input/kis_abstract_input_action.h"
#include "input/kis_input_manager.h"
#include "input/kis_input_profile.h"
#include "input/kis_input_profile_manager.h"
#include "input/kis_shortcut_configuration.h"
#include "kis_popup_palette.h"

#ifdef Q_OS_ANDROID
#include <jni.h>
#endif
#ifdef HAVE_DESKTOP_GAMEPADS
#include "KisDesktopGamepads.h"
#endif

Q_GLOBAL_STATIC(KisGamepadManager, s_instance)

namespace
{
const int holdDelay = 220;
const int repeatDelay = 400;
const int repeatInterval = 90;
const char configGroup[] = "GamepadLayouts";

/**
 * The keys that start a canvas action together with the left button (or the
 * pen), as set in the user's canvas input profile.
 */
QVector<Qt::Key> keysForCanvasAction(const QString &actionId, int mode, const QVector<Qt::Key> &fallback)
{
    KisInputProfileManager *manager = KisInputProfileManager::instance();
    KisInputProfile *profile = manager->currentProfile();
    if (!profile) {
        return fallback;
    }
    Q_FOREACH (KisAbstractInputAction *action, manager->actions()) {
        if (action->id() != actionId) {
            continue;
        }
        Q_FOREACH (KisShortcutConfiguration *shortcut, profile->shortcutsForAction(action)) {
            if (shortcut->type() == KisShortcutConfiguration::MouseButtonType && int(shortcut->mode()) == mode
                && shortcut->buttons() == Qt::LeftButton && !shortcut->keys().isEmpty()) {
                return shortcut->keys().toVector();
            }
        }
    }
    return fallback;
}

QVector<Qt::Key> keysForHold(const QString &id)
{
    using K = QVector<Qt::Key>;
    if (id == QLatin1String("hold:pan")) {
        return keysForCanvasAction("Pan Canvas", 0, K{Qt::Key_Space});
    } else if (id == QLatin1String("hold:zoom")) {
        return keysForCanvasAction("Zoom Canvas", 7, K{Qt::Key_Control, Qt::Key_Space});
    } else if (id == QLatin1String("hold:rotate")) {
        return keysForCanvasAction("Rotate Canvas", 0, K{Qt::Key_Shift, Qt::Key_Space});
    } else if (id == QLatin1String("hold:picker")) {
        return keysForCanvasAction("Alternate Invocation", 4, K{Qt::Key_Control});
    } else if (id == QLatin1String("hold:size")) {
        return keysForCanvasAction("Change Primary Setting", 0, K{Qt::Key_Shift});
    } else if (id == QLatin1String("hold:line")) {
        return keysForCanvasAction("Temporary Straight Ruler", 0, K{Qt::Key_V});
    } else if (id == QLatin1String("hold:layer")) {
        return keysForCanvasAction("Select Layer", 0, K{Qt::Key_R});
    } else if (id == QLatin1String("hold:shift")) {
        return K{Qt::Key_Shift};
    } else if (id == QLatin1String("hold:ctrl")) {
        return K{Qt::Key_Control};
    } else if (id == QLatin1String("hold:alt")) {
        return K{Qt::Key_Alt};
    }
    return K();
}

KisCanvas2 *activeCanvas()
{
    KisMainWindow *window = KisPart::instance()->currentMainwindow();
    return window && window->viewManager() ? window->viewManager()->canvasBase() : nullptr;
}
}

struct KisGamepadManager::Private {
    QString deviceName;
    QString layoutName;
    QMap<QString, Layout> layouts;
    bool paused {false};

    QSet<QString> pressed;
    QMap<QString, QString> running; ///< button -> hold action it keeps going
    QString pending; ///< button that may still become a tap or a hold
    QString repeating;
    bool eraserWasOn {false};

    QTimer holdTimer;
    QTimer repeatTimer;

    mutable QMutex wantedMutex;
    QSet<QString> wanted;
    bool wantsAll {false};
};

KisGamepadManager::KisGamepadManager()
    : d(new Private)
{
    d->holdTimer.setSingleShot(true);
    d->holdTimer.setInterval(holdDelay);
    connect(&d->holdTimer, SIGNAL(timeout()), SLOT(slotHoldTimeout()));
    connect(&d->repeatTimer, SIGNAL(timeout()), SLOT(slotRepeat()));
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive) {
            releaseAll();
        }
    });
    load();
#ifdef HAVE_DESKTOP_GAMEPADS
    new KisDesktopGamepads(this);
#endif
}

KisGamepadManager::~KisGamepadManager()
{
}

KisGamepadManager *KisGamepadManager::instance()
{
    return s_instance;
}

QStringList KisGamepadManager::standardButtons()
{
    return {"up", "down", "left", "right", "a", "b", "x", "y", "l1", "r1", "l2", "r2",
            "select", "start", "l3", "r3", "home"};
}

QString KisGamepadManager::buttonLabel(const QString &button)
{
    static const QMap<QString, QString> labels {
        {"up", i18nc("Controller button", "D-pad up")},
        {"down", i18nc("Controller button", "D-pad down")},
        {"left", i18nc("Controller button", "D-pad left")},
        {"right", i18nc("Controller button", "D-pad right")},
        {"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"}, {"c", "C"}, {"z", "Z"},
        // The names of X-input
        {"l1", "LB"}, {"r1", "RB"}, {"l2", "LT"}, {"r2", "RT"},
        {"l3", i18nc("Controller button", "Left stick click")},
        {"r3", i18nc("Controller button", "Right stick click")},
        {"select", i18nc("Controller button", "View")},
        {"start", i18nc("Controller button", "Menu")},
        {"home", i18nc("Controller button", "Home")},
        {"star", i18nc("Controller button", "Star")},
        {"ls_up", i18nc("Controller button", "Left stick up")},
        {"ls_down", i18nc("Controller button", "Left stick down")},
        {"ls_left", i18nc("Controller button", "Left stick left")},
        {"ls_right", i18nc("Controller button", "Left stick right")},
        {"rs_up", i18nc("Controller button", "Right stick up")},
        {"rs_down", i18nc("Controller button", "Right stick down")},
        {"rs_left", i18nc("Controller button", "Right stick left")},
        {"rs_right", i18nc("Controller button", "Right stick right")},
    };
    if (labels.contains(button)) {
        return labels.value(button);
    }
    if (button.startsWith(QLatin1String("key_"))) {
        return i18nc("Key sent by a remote in keyboard mode", "Key %1",
                     button.mid(4).replace(QLatin1Char('_'), QLatin1Char(' ')).toUpper());
    }
    if (button.startsWith(QLatin1String("button"))) {
        return i18nc("Unnamed controller button", "Button %1", button.mid(6));
    }
    return button;
}

QString KisGamepadManager::deviceName() const
{
    return d->deviceName;
}

QString KisGamepadManager::currentLayoutName() const
{
    return d->layoutName;
}

QStringList KisGamepadManager::layoutNames() const
{
    return d->layouts.keys();
}

KisGamepadManager::Layout KisGamepadManager::layout() const
{
    return d->layouts.value(d->layoutName);
}

KisGamepadManager::Binding KisGamepadManager::binding(const QString &button) const
{
    return layout().value(button);
}

KisGamepadManager::Layout KisGamepadManager::suggestedLayout()
{
    Layout layout;
    layout["up"] = {"increase_brush_size", ""};
    layout["down"] = {"decrease_brush_size", ""};
    layout["left"] = {"edit_undo", ""};
    layout["right"] = {"edit_redo", ""};
    layout["a"] = {"KritaShape/KisToolBrush", "hold:picker"};
    layout["b"] = {"erase_action", ""};
    layout["x"] = {"", "hold:radial"};
    layout["y"] = {"previous_preset", "hold:line"};
    layout["l1"] = {"", "hold:pan"};
    layout["r1"] = {"", "hold:zoom"};
    layout["l2"] = {"reset_canvas_rotation", "hold:rotate"};
    layout["r2"] = {"", "hold:size"};
    layout["select"] = {"view_show_canvas_only", ""};
    layout["start"] = {"touch_finder", ""};
    return layout;
}

void KisGamepadManager::setBinding(const QString &button, const Binding &binding)
{
    if (binding.isEmpty()) {
        d->layouts[d->layoutName].remove(button);
    } else {
        d->layouts[d->layoutName][button] = binding;
    }
    save();
}

void KisGamepadManager::setLayout(const Layout &layout)
{
    releaseAll();
    d->layouts[d->layoutName] = layout;
    save();
}

void KisGamepadManager::setCurrentLayoutName(const QString &name)
{
    if (name.isEmpty() || name == d->layoutName) {
        return;
    }
    releaseAll();
    if (!d->layouts.contains(name)) {
        d->layouts[name] = layout();
    }
    d->layoutName = name;
    save();
}

void KisGamepadManager::removeLayoutByName(const QString &name)
{
    if (d->layouts.size() < 2 || !d->layouts.contains(name)) {
        return;
    }
    releaseAll();
    d->layouts.remove(name);
    if (d->layoutName == name) {
        d->layoutName = d->layouts.firstKey();
    }
    save();
}

QString KisGamepadManager::serialize(const Layout &layout)
{
    QJsonObject root;
    for (auto it = layout.begin(); it != layout.end(); ++it) {
        QJsonObject binding;
        binding["tap"] = it->tap;
        binding["hold"] = it->hold;
        root[it.key()] = binding;
    }
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

KisGamepadManager::Layout KisGamepadManager::deserialize(const QString &data)
{
    Layout layout;
    const QJsonObject root = QJsonDocument::fromJson(data.toUtf8()).object();
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QJsonObject binding = it.value().toObject();
        const Binding b {binding["tap"].toString(), binding["hold"].toString()};
        if (!b.isEmpty()) {
            layout[it.key()] = b;
        }
    }
    return layout;
}

void KisGamepadManager::load()
{
    KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    d->layoutName = group.readEntry("CurrentLayout", QString());
    Q_FOREACH (const QString &name, group.readEntry("Layouts", QStringList())) {
        d->layouts[name] = deserialize(group.readEntry("Layout_" + name, QString()));
    }
    if (d->layouts.isEmpty()) {
        d->layouts[i18nc("Name of the first controller layout", "Default")] = suggestedLayout();
    }
    if (!d->layouts.contains(d->layoutName)) {
        d->layoutName = d->layouts.firstKey();
    }
    updateWantedButtons();
}

void KisGamepadManager::save()
{
    KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    group.deleteGroup();
    group.writeEntry("CurrentLayout", d->layoutName);
    group.writeEntry("Layouts", layoutNames());
    for (auto it = d->layouts.begin(); it != d->layouts.end(); ++it) {
        group.writeEntry("Layout_" + it.key(), serialize(it.value()));
    }
    group.sync();
    updateWantedButtons();
    Q_EMIT sigLayoutChanged();
}

void KisGamepadManager::updateWantedButtons()
{
    const QStringList keys = layout().keys();
    QMutexLocker locker(&d->wantedMutex);
    d->wanted = QSet<QString>(keys.begin(), keys.end());
    d->wantsAll = d->paused;
}

bool KisGamepadManager::wantsButton(const QString &button) const
{
    QMutexLocker locker(&d->wantedMutex);
    return d->wantsAll || d->wanted.contains(button);
}

void KisGamepadManager::setPaused(bool paused)
{
    releaseAll();
    d->paused = paused;
    updateWantedButtons();
}

void KisGamepadManager::buttonEvent(const QString &button, bool pressed, const QString &device)
{
    if (!device.isEmpty() && device != d->deviceName) {
        d->deviceName = device;
        Q_EMIT sigDeviceChanged();
    }
    if (pressed == d->pressed.contains(button)) {
        return;
    }
    if (pressed) {
        d->pressed.insert(button);
    } else {
        d->pressed.remove(button);
    }

    Q_EMIT sigButton(button, pressed);

    if (pressed && !d->paused) {
        press(button);
    } else if (!pressed) {
        release(button);
    }
}

void KisGamepadManager::press(const QString &button)
{
    // A second button settles what the first one is: it is being held.
    slotHoldTimeout();

    Binding b = binding(button);
    if (b.hold.isEmpty() && KisActionCatalog::isHoldAction(b.tap)) {
        std::swap(b.tap, b.hold);
    }

    if (b.hold.isEmpty()) {
        runAction(b.tap);
        if (KisActionCatalog::isRepeatable(b.tap)) {
            d->repeating = button;
            d->repeatTimer.start(repeatDelay);
        }
    } else if (b.tap.isEmpty()) {
        startHold(button, b.hold);
    } else {
        d->pending = button;
        d->holdTimer.start();
        // Starting to draw while the button is down means holding, too.
        qApp->installEventFilter(this);
    }
}

void KisGamepadManager::release(const QString &button)
{
    if (d->repeating == button) {
        d->repeating.clear();
        d->repeatTimer.stop();
    }
    if (d->pending == button) {
        d->pending.clear();
        d->holdTimer.stop();
        qApp->removeEventFilter(this);
        runAction(binding(button).tap);
    }
    stopHold(button);
}

void KisGamepadManager::releaseAll()
{
    d->pending.clear();
    d->holdTimer.stop();
    qApp->removeEventFilter(this);
    d->repeating.clear();
    d->repeatTimer.stop();
    Q_FOREACH (const QString &button, d->running.keys()) {
        stopHold(button);
    }
    const QSet<QString> pressed = d->pressed;
    d->pressed.clear();
    Q_FOREACH (const QString &button, pressed) {
        Q_EMIT sigButton(button, false);
    }
}

bool KisGamepadManager::eventFilter(QObject *watched, QEvent *event)
{
    if (!d->pending.isEmpty()
        && (event->type() == QEvent::TabletPress || event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::TouchBegin)) {
        slotHoldTimeout();
    }
    return QObject::eventFilter(watched, event);
}

void KisGamepadManager::slotHoldTimeout()
{
    if (d->pending.isEmpty()) {
        return;
    }
    const QString button = d->pending;
    d->pending.clear();
    d->holdTimer.stop();
    qApp->removeEventFilter(this);
    startHold(button, binding(button).hold);
}

void KisGamepadManager::slotRepeat()
{
    d->repeatTimer.setInterval(repeatInterval);
    runAction(binding(d->repeating).tap);
}

void KisGamepadManager::runAction(const QString &id)
{
    // A dialog is asking something: don't change the picture behind it.
    if (id.isEmpty() || qApp->activeModalWidget() || qApp->activePopupWidget()) {
        return;
    }
    KisActionCatalog::run(KisPart::instance()->currentMainwindow(), id);
}

void KisGamepadManager::startHold(const QString &button, const QString &id)
{
    if (id.isEmpty() || qApp->activeModalWidget()) {
        return;
    }
    if (!KisActionCatalog::isHoldAction(id)) {
        runAction(id);
        return;
    }

    d->running[button] = id;

    if (id == QLatin1String("hold:radial")) {
        if (KisCanvas2 *canvas = activeCanvas()) {
            KisPopupPalette *palette = canvas->popupPalette();
            QWidget *widget = canvas->canvasWidget();
            if (palette && widget && !palette->onScreen()) {
                QPoint pos = widget->mapFromGlobal(QCursor::pos());
                if (!widget->rect().contains(pos)) {
                    pos = widget->rect().center();
                }
                canvas->viewManager()->inputManager()->registerPopupWidget(palette);
                palette->popup(pos);
            }
        }
    } else if (id == QLatin1String("hold:eraser")) {
        if (QAction *eraser = KisActionCatalog::action(KisPart::instance()->currentMainwindow(), "erase_action")) {
            d->eraserWasOn = eraser->isChecked();
            if (!d->eraserWasOn) {
                eraser->trigger();
            }
        }
    } else {
        updateVirtualKeys();
    }
}

void KisGamepadManager::stopHold(const QString &button)
{
    if (!d->running.contains(button)) {
        return;
    }
    const QString id = d->running.take(button);

    if (id == QLatin1String("hold:radial")) {
        if (KisCanvas2 *canvas = activeCanvas()) {
            KisPopupPalette *palette = canvas->popupPalette();
            if (palette && palette->onScreen()) {
                palette->acceptHovered();
            }
        }
    } else if (id == QLatin1String("hold:eraser")) {
        QAction *eraser = KisActionCatalog::action(KisPart::instance()->currentMainwindow(), "erase_action");
        if (eraser && eraser->isChecked() && !d->eraserWasOn) {
            eraser->trigger();
        }
    } else {
        updateVirtualKeys();
    }
}

void KisGamepadManager::updateVirtualKeys()
{
    QVector<Qt::Key> keys;
    Q_FOREACH (const QString &id, d->running) {
        Q_FOREACH (Qt::Key key, keysForHold(id)) {
            if (!keys.contains(key)) {
                keys << key;
            }
        }
    }
    KisMainWindow *window = KisPart::instance()->currentMainwindow();
    if (window && window->viewManager() && window->viewManager()->inputManager()) {
        window->viewManager()->inputManager()->setVirtualKeys(keys);
    }
}

#ifdef Q_OS_ANDROID
// Both are called from Android's own thread.

extern "C" JNIEXPORT void JNICALL Java_org_krita_android_JNIWrappers_gamepadButton(JNIEnv *env,
                                                                                  jobject /*obj*/,
                                                                                  jstring button,
                                                                                  jstring device,
                                                                                  jboolean pressed)
{
    auto toQString = [env](jstring string) {
        if (!string) {
            return QString();
        }
        const jchar *chars = env->GetStringChars(string, nullptr);
        const QString result(reinterpret_cast<const QChar *>(chars), env->GetStringLength(string));
        env->ReleaseStringChars(string, chars);
        return result;
    };
    const QString buttonName = toQString(button);
    const QString deviceName = toQString(device);
    const bool isPressed = pressed;
    QMetaObject::invokeMethod(
        qApp,
        [=]() {
            if (buttonName.isEmpty()) {
                KisGamepadManager::instance()->releaseAll();
            } else {
                KisGamepadManager::instance()->buttonEvent(buttonName, isPressed, deviceName);
            }
        },
        Qt::QueuedConnection);
}

extern "C" JNIEXPORT jboolean JNICALL Java_org_krita_android_JNIWrappers_gamepadWantsButton(JNIEnv *env,
                                                                                           jobject /*obj*/,
                                                                                           jstring button)
{
    if (!s_instance.exists()) {
        return false;
    }
    const jchar *chars = env->GetStringChars(button, nullptr);
    const QString name(reinterpret_cast<const QChar *>(chars), env->GetStringLength(button));
    env->ReleaseStringChars(button, chars);
    return KisGamepadManager::instance()->wantsButton(name);
}
#endif
