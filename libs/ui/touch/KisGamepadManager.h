/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_GAMEPAD_MANAGER_H
#define KIS_GAMEPAD_MANAGER_H

#include <QMap>
#include <QObject>
#include <QScopedPointer>
#include <QStringList>

#include <kritaui_export.h>

/**
 * Turns the buttons of a game controller (8BitDo and other remotes) into
 * Krita actions.
 *
 * Buttons are plain names, "a", "l1", "up", "button7" and so on; the platform
 * code only reports which one went down or up. Every button can have one
 * action for a tap and another for holding it. Actions are ids from
 * KisActionCatalog.
 *
 * There can be several named layouts, so that a workspace can bring its own.
 */
class KRITAUI_EXPORT KisGamepadManager : public QObject
{
    Q_OBJECT
public:
    struct Binding {
        QString tap;
        QString hold;

        bool isEmpty() const { return tap.isEmpty() && hold.isEmpty(); }
        bool operator==(const Binding &rhs) const { return tap == rhs.tap && hold == rhs.hold; }
    };
    using Layout = QMap<QString, Binding>;

    KisGamepadManager();
    ~KisGamepadManager() override;

    static KisGamepadManager *instance();

    /// The buttons of a common controller, in the order they are listed.
    static QStringList standardButtons();
    static QString buttonLabel(const QString &button);

    /// Name of the controller that was used last, empty if there was none yet.
    QString deviceName() const;

    QString currentLayoutName() const;
    QStringList layoutNames() const;
    Layout layout() const;
    Binding binding(const QString &button) const;

    /// A starting point with the usual drawing actions.
    static Layout suggestedLayout();

    void setBinding(const QString &button, const Binding &binding);
    void setLayout(const Layout &layout);

    /// Switches to the layout @p name; an unknown name starts as a copy of the current one.
    void setCurrentLayoutName(const QString &name);
    void removeLayoutByName(const QString &name);

    static QString serialize(const Layout &layout);
    static Layout deserialize(const QString &data);

    /**
     * While paused, buttons are only reported through sigButton(). Used by the
     * button map, where pressing a button selects it.
     */
    void setPaused(bool paused);

    /**
     * Whether @p button has an action. Safe to call from any thread: remotes
     * in keyboard mode keep typing the keys nobody mapped.
     */
    bool wantsButton(const QString &button) const;

    bool eventFilter(QObject *watched, QEvent *event) override;

public Q_SLOTS:
    void buttonEvent(const QString &button, bool pressed, const QString &device);
    void releaseAll();

Q_SIGNALS:
    void sigButton(const QString &button, bool pressed);
    void sigLayoutChanged();
    void sigDeviceChanged();

private Q_SLOTS:
    void slotHoldTimeout();
    void slotRepeat();

private:
    void press(const QString &button);
    void release(const QString &button);
    void runAction(const QString &id);
    void startHold(const QString &button, const QString &id);
    void stopHold(const QString &button);
    void updateVirtualKeys();
    void load();
    void save();
    void updateWantedButtons();

private:
    struct Private;
    const QScopedPointer<Private> d;
};

#endif
