/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_TOUCH_WIDGETS_H
#define KIS_TOUCH_WIDGETS_H

#include <functional>

#include <QAbstractButton>
#include <QFrame>
#include <QIcon>
#include <QPointer>
#include <QToolButton>
#include <QWidget>

#include <kritaui_export.h>

class QBoxLayout;
class QLabel;
class QLineEdit;
class QPainter;
class QScrollArea;
class QTimer;
class QVBoxLayout;

/**
 * Building blocks of the touch interface. All colors come from the palette,
 * so every Krita theme works.
 */
namespace KisTouch
{
/// Smallest comfortable size of something to touch, in device independent pixels.
const int targetSize = 48;

/// The style sheet shared by all panels of the touch interface.
KRITAUI_EXPORT QString styleSheet(const QPalette &palette);

/// Menu lines a finger can hit.
KRITAUI_EXPORT QString menuStyleSheet(const QPalette &palette);

/// A color between two others, @p amount 0 gives @p a.
KRITAUI_EXPORT QColor mix(const QColor &a, const QColor &b, qreal amount);

/// The accent for things that differ from what is saved.
KRITAUI_EXPORT QColor changedColor();

/// An icon-only button.
KRITAUI_EXPORT QToolButton *iconButton(const QString &iconName, const QString &toolTip, QWidget *parent);

/// A button with a text; @p primary ones carry the accent color.
KRITAUI_EXPORT QToolButton *textButton(const QString &text, QWidget *parent, bool primary = false);

KRITAUI_EXPORT QLabel *heading(const QString &text, QWidget *parent);
KRITAUI_EXPORT QLabel *note(const QString &text, QWidget *parent);

/// A vertical scroll area that can be dragged with a finger, and its content layout.
KRITAUI_EXPORT QScrollArea *scrollArea(QWidget *parent, QVBoxLayout **content, bool horizontal = false);

/// Makes Krita's own controls in @p root high enough for a finger, or as they were.
KRITAUI_EXPORT void setFingerSized(QWidget *root, bool fingerSized, bool withToolButtons, int height = 36);

/// Removes and deletes everything in the layout.
KRITAUI_EXPORT void clearLayout(QLayout *layout);
}

/**
 * Calls back when a button is pressed for a moment without moving. The click
 * that would follow is swallowed.
 */
class KRITAUI_EXPORT KisTouchLongPress : public QObject
{
    Q_OBJECT
public:
    KisTouchLongPress(QAbstractButton *button, std::function<void()> callback);
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QTimer *m_timer;
    QPoint m_start;
    std::function<void()> m_callback;
};

/**
 * One line of a list: a picture, a name, a note under it and something short
 * at the end of the line.
 */
class KRITAUI_EXPORT KisTouchRow : public QAbstractButton
{
    Q_OBJECT
public:
    KisTouchRow(const QString &text, QWidget *parent);

    void setDetail(const QString &detail);
    void setNote(const QString &note);
    /// A picture on white paper, as brush presets have.
    void setPicture(const QImage &picture, const QSize &size);
    /// The dot that marks changes that aren't saved.
    void setChanged(bool changed);
    void setIndent(int indent);

    /// What the end of the line says about touching it.
    enum Ending {
        NoEnding,
        Arrow, ///< leads to more
        Switch ///< goes on and off, shown by a switch instead of a color
    };
    void setEnding(Ending ending);
    /// Draws the row as a card of its own, with a frame in the accent color when it is checked.
    void setCard(bool card);
    /// Puts a button at the end of the row.
    void setButton(QToolButton *button);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Ending m_ending {NoEnding};
    bool m_card {false};
    QToolButton *m_button {nullptr};
    QString m_detail;
    QString m_note;
    QImage m_picture;
    QSize m_pictureSize;
    int m_indent {0};
    bool m_changed {false};
};

/// Lines that belong together, on one background with thin lines between them.
class KRITAUI_EXPORT KisTouchGroup : public QWidget
{
    Q_OBJECT
public:
    explicit KisTouchGroup(QWidget *parent);
    void addWidget(QWidget *widget);
    bool isEmpty() const;

protected:
    void paintEvent(QPaintEvent *event) override;
};

/// A picture with its name in up to two lines below, for grids.
class KRITAUI_EXPORT KisTouchTile : public QAbstractButton
{
    Q_OBJECT
public:
    KisTouchTile(const QIcon &icon, const QString &text, QWidget *parent);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
};

/**
 * A wide slider that shows its name and value inside. Dragging anywhere on it
 * changes the value relative to where it was, so touching it never jumps;
 * a tap on one spot sets it there.
 */
class KRITAUI_EXPORT KisTouchSlider : public QWidget
{
    Q_OBJECT
public:
    KisTouchSlider(const QString &label, Qt::Orientation orientation, QWidget *parent);

    /// @p exponent above 1 gives small values more room, as brush sizes need.
    void setRange(qreal minimum, qreal maximum, int decimals, qreal exponent = 1.0);
    void setSuffix(const QString &suffix);
    void setValue(qreal value);
    qreal value() const { return m_value; }
    void setChanged(bool changed);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void valueChanged(qreal value);
    void editingFinished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    qreal positionOf(qreal value) const;
    qreal valueAt(qreal position) const;
    qreal positionOf(const QPoint &pos) const;
    void setFromUser(qreal value);
    QString valueText() const;

private:
    QString m_label;
    QString m_suffix;
    Qt::Orientation m_orientation;
    qreal m_minimum {0.0};
    qreal m_maximum {1.0};
    qreal m_exponent {1.0};
    int m_decimals {0};
    qreal m_value {0.0};
    bool m_changed {false};
    bool m_dragging {false};
    QPoint m_pressPos;
    qreal m_pressPosition {0.0};
};

/**
 * A panel on top of the main window. It is a child widget and not a window of
 * its own: that keeps the on-screen keyboard and full screen mode of Android
 * working. Touching outside of the panel closes it.
 */
class KRITAUI_EXPORT KisTouchOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit KisTouchOverlay(QWidget *window);

    /// The panel's frame. Fill it with a layout before showing.
    QFrame *panel() const { return m_panel; }

    /// Adds a title row with a close button. @return its layout, for more buttons.
    QBoxLayout *addHeader(QVBoxLayout *layout, const QString &title);

    /// Opens centered and darkens the window. An empty size leaves a margin around the panel.
    void openCentered(const QSize &size = QSize());

    /// Slides up from the lower edge over the whole width if the window is upright, else opens
    /// centered with @p size. The height is not more than the content needs.
    void openSheet(const QSize &size);

    /// Opens next to @p anchor, on the side of it that has more room.
    void openNextTo(QWidget *anchor, const QSize &size);

public Q_SLOTS:
    void closeOverlay();

Q_SIGNALS:
    void closed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void open();
    void placePanel();

private:
    QFrame *m_panel;
    QPointer<QWidget> m_anchor;
    QSize m_size;
    bool m_dim {false};
    bool m_sheet {false};
    bool m_pressedOutside {false};
};

/// Paints an on/off switch.
KRITAUI_EXPORT void kisTouchPaintSwitch(QPainter &painter, const QRectF &rect, const QPalette &palette, Qt::CheckState state, bool enabled);

/// Says at the lower edge what was done and takes it back when asked to. Goes away on its own.
KRITAUI_EXPORT void kisTouchOfferUndo(QWidget *window, const QString &text, std::function<void()> undo);

/// Asks for a name, in an overlay.
KRITAUI_EXPORT void kisTouchAskForText(QWidget *window,
                                       const QString &title,
                                       const QString &text,
                                       const QString &acceptText,
                                       std::function<void(const QString &)> accepted);

/// Asks before something is lost, in an overlay.
KRITAUI_EXPORT void kisTouchConfirm(QWidget *window,
                                    const QString &title,
                                    const QString &text,
                                    const QString &acceptText,
                                    std::function<void()> accepted);

#endif
