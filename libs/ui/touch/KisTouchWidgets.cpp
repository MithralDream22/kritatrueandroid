/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisTouchWidgets.h"

#include <cmath>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <klocalizedstring.h>

#include <KisKineticScroller.h>
#include <kis_icon_utils.h>

namespace KisTouch
{

QString menuStyleSheet(const QPalette &palette)
{
    return QStringLiteral(
        "QMenu::item { padding: 7px 34px 7px 34px; }"
        "QMenu::item:selected { background: %1; color: %2; }"
        "QMenu::item:disabled { color: %3; }"
        "QMenu::icon, QMenu::indicator { left: 9px; }")
        .arg(palette.color(QPalette::Highlight).name(), palette.color(QPalette::HighlightedText).name(),
             mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.45).name());
}

QColor mix(const QColor &a, const QColor &b, qreal amount)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * amount,
                            a.greenF() + (b.greenF() - a.greenF()) * amount,
                            a.blueF() + (b.blueF() - a.blueF()) * amount);
}

QColor changedColor()
{
    return QColor(0xf2, 0xb4, 0x5c);
}

QString styleSheet(const QPalette &palette)
{
    const QColor window = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::WindowText);
    const QColor highlight = palette.color(QPalette::Highlight);

    QString sheet = QStringLiteral(
        "QFrame#touchPanel { background: %window; border: 1px solid %line; border-radius: 16px; }"
        "QWidget#touchBar { background: %window; }"
        "QLabel { background: transparent; }"
        "QLabel[touchHeading=\"true\"] { font-weight: 600; font-size: %heading; }"
        "QLabel[touchNote=\"true\"] { color: %dim; }"
        "QToolButton { border: none; border-radius: 10px; background: transparent; color: %text; }"
        "QToolButton:hover { background: %hover; }"
        "QToolButton:pressed, QToolButton:checked { background: %accent; color: %accentText; }"
        "QToolButton:disabled { color: %faint; }"
        "QToolButton::menu-indicator { image: none; }"
        "QToolButton[touchText=\"true\"] { background: %button; padding: 0 14px; min-height: 44px; }"
        "QToolButton[touchText=\"true\"]:hover { background: %buttonHover; }"
        "QToolButton[touchText=\"true\"]:pressed, QToolButton[touchText=\"true\"]:checked,"
        "QToolButton[touchPrimary=\"true\"] { background: %accent; color: %accentText; }"
        "QToolButton[touchText=\"true\"]:disabled { background: %button; color: %faint; }"
        "QLineEdit { background: %field; color: %text; border: 1px solid %line; border-radius: 10px;"
        " padding: 0 12px; min-height: 42px; }"
        "QLineEdit:focus { border: 1px solid %accent; }"
        "QListView { background: transparent; border: none; outline: none; }"
        "QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }"
        "QScrollBar::handle:vertical { background: %faint; border-radius: 2px; min-height: 40px; margin: 0 2px; }"
        "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
        "QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }"
        "QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }");

    const int headingSize = qRound(QFontInfo(qApp->font()).pixelSize() * 1.25);
    // Longer names first, %accent is also the start of %accentText.
    const QVector<QPair<QString, QString>> values {
        {"%accentText", palette.color(QPalette::HighlightedText).name()},
        {"%accent", highlight.name()},
        {"%buttonHover", mix(window, text, 0.18).name()},
        {"%button", mix(window, text, 0.10).name()},
        {"%hover", mix(window, text, 0.08).name()},
        {"%window", window.name()},
        {"%line", mix(window, text, 0.18).name()},
        {"%field", palette.color(QPalette::Base).name()},
        {"%faint", mix(window, text, 0.4).name()},
        {"%dim", mix(window, text, 0.72).name()},
        {"%text", text.name()},
        {"%heading", QString::number(headingSize) + "px"},
    };
    for (const auto &value : values) {
        sheet.replace(value.first, value.second);
    }
    return sheet;
}

QToolButton *iconButton(const QString &iconName, const QString &toolTip, QWidget *parent)
{
    QToolButton *button = new QToolButton(parent);
    if (!iconName.isEmpty()) {
        button->setIcon(KisIconUtils::loadIcon(iconName));
    }
    button->setIconSize(QSize(24, 24));
    button->setFixedSize(targetSize, targetSize);
    button->setToolTip(toolTip);
    button->setAccessibleName(toolTip);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QToolButton *textButton(const QString &text, QWidget *parent, bool primary)
{
    QToolButton *button = new QToolButton(parent);
    button->setText(text);
    button->setProperty("touchText", true);
    button->setProperty("touchPrimary", primary);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QLabel *heading(const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(text, parent);
    label->setProperty("touchHeading", true);
    return label;
}

QLabel *note(const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(text, parent);
    label->setProperty("touchNote", true);
    label->setWordWrap(true);
    return label;
}

QScrollArea *scrollArea(QWidget *parent, QVBoxLayout **content, bool horizontal)
{
    QScrollArea *area = new QScrollArea(parent);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(horizontal ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    area->setFocusPolicy(Qt::NoFocus);
    QWidget *widget = new QWidget(area);
    QVBoxLayout *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    area->setWidget(widget);
    area->viewport()->setAutoFillBackground(false);
    widget->setAutoFillBackground(false);
    KisKineticScroller::createPreconfiguredScroller(area);
    *content = layout;
    return area;
}

void setFingerSized(QWidget *root, bool fingerSized, bool withToolButtons, int height)
{
    const char before[] = "touchHeightBefore";
    Q_FOREACH (QWidget *widget, root->findChildren<QWidget *>()) {
        const bool isBox = qobject_cast<QComboBox *>(widget) || qobject_cast<QAbstractSpinBox *>(widget)
            || qobject_cast<QPushButton *>(widget) || qobject_cast<QCheckBox *>(widget)
            || qobject_cast<QRadioButton *>(widget);
        const bool isButton = withToolButtons && qobject_cast<QToolButton *>(widget)
            && !qobject_cast<QAbstractSpinBox *>(widget->parentWidget());
        const QVariant saved = widget->property(before);
        if (fingerSized && !saved.isValid() && (isBox || isButton) && widget->maximumHeight() > height) {
            widget->setProperty(before, widget->minimumHeight());
            widget->setMinimumHeight(height);
        } else if (!fingerSized && saved.isValid()) {
            widget->setMinimumHeight(saved.toInt());
            widget->setProperty(before, QVariant());
        }
    }
}

void clearLayout(QLayout *layout)
{
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        } else if (QLayout *child = item->layout()) {
            clearLayout(child);
        }
        delete item;
    }
}
}

// ---- KisTouchLongPress

KisTouchLongPress::KisTouchLongPress(QAbstractButton *button, std::function<void()> callback)
    : QObject(button)
    , m_timer(new QTimer(this))
    , m_callback(callback)
{
    m_timer->setSingleShot(true);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, [this, button]() {
        button->setDown(false); // no click on release
        m_callback();
    });
    button->installEventFilter(this);
}

bool KisTouchLongPress::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::RightButton) {
            m_callback();
            return true;
        }
        m_start = mouse->globalPos();
        m_timer->start();
    } else if (event->type() == QEvent::MouseMove) {
        QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
        if ((mouse->globalPos() - m_start).manhattanLength() > 16) {
            m_timer->stop();
        }
    } else if (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::Hide) {
        m_timer->stop();
    }
    return QObject::eventFilter(watched, event);
}

// ---- KisTouchRow

KisTouchRow::KisTouchRow(const QString &text, QWidget *parent)
    : QAbstractButton(parent)
{
    setText(text);
    setAccessibleName(text);
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void KisTouchRow::setDetail(const QString &detail)
{
    m_detail = detail;
    update();
}

void KisTouchRow::setNote(const QString &note)
{
    m_note = note;
    updateGeometry();
    update();
}

void KisTouchRow::setPicture(const QImage &picture, const QSize &size)
{
    m_picture = picture;
    m_pictureSize = size;
    updateGeometry();
    update();
}

void KisTouchRow::setChanged(bool changed)
{
    if (m_changed != changed) {
        m_changed = changed;
        update();
    }
}

void KisTouchRow::setIndent(int indent)
{
    m_indent = indent;
    update();
}

void KisTouchRow::setEnding(Ending ending)
{
    m_ending = ending;
    update();
}

void KisTouchRow::setCard(bool card)
{
    m_card = card;
    update();
}

void KisTouchRow::setButton(QToolButton *button)
{
    m_button = button;
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 2, 0);
    layout->addStretch();
    layout->addWidget(button);
}

QSize KisTouchRow::sizeHint() const
{
    const int lines = fontMetrics().height() * (m_note.isEmpty() ? 1 : 2) + 12;
    return QSize(220, qMax(qMax(lines, KisTouch::targetSize), m_pictureSize.height() + 8));
}

QSize KisTouchRow::minimumSizeHint() const
{
    return QSize(120, sizeHint().height());
}

void KisTouchRow::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QColor window = palette().color(QPalette::Window);
    const bool active = (isChecked() && m_ending != Switch && !m_card) || isDown();
    QColor text = palette().color(active ? QPalette::HighlightedText : QPalette::WindowText);
    if (!isEnabled()) {
        text = KisTouch::mix(window, text, 0.4);
    }
    const QColor dim = active ? text : KisTouch::mix(window, text, 0.65);
    const QRect area = rect().adjusted(m_indent, 1, 0, -1);
    if (m_card && !active) {
        const QColor accent = palette().color(QPalette::Highlight);
        const QColor fill = KisTouch::mix(window, text, 0.07);
        painter.setPen(QPen(isChecked() ? accent : KisTouch::mix(window, text, 0.22), isChecked() ? 2 : 1));
        painter.setBrush(isChecked() ? KisTouch::mix(fill, accent, 0.16) : fill);
        painter.drawRoundedRect(QRectF(area).adjusted(1, 1, -1, -1), 10, 10);
    } else if (active || (isEnabled() && underMouse())) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(active ? palette().color(QPalette::Highlight) : KisTouch::mix(window, text, 0.08));
        painter.drawRoundedRect(area, 10, 10);
    }

    QRect inner = area.adjusted(12, 0, -12, 0);
    if (m_button) {
        inner.setRight(width() - m_button->width() - 6);
    }
    if (m_ending == Switch) {
        kisTouchPaintSwitch(painter, QRectF(inner.right() - 46, inner.center().y() - 13, 46, 27), palette(),
                            isChecked() ? Qt::Checked : Qt::Unchecked, isEnabled());
        inner.setRight(inner.right() - 58);
    } else if (m_ending == Arrow) {
        painter.setPen(QPen(dim, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF tip(inner.right() - 2, inner.center().y() + 0.5);
        painter.drawPolyline(QPolygonF() << tip + QPointF(-5, -5) << tip << tip + QPointF(-5, 5));
        inner.setRight(inner.right() - 18);
    }
    if (!m_picture.isNull()) {
        const QRect pictureRect(QPoint(area.left() + 6, area.center().y() - m_pictureSize.height() / 2), m_pictureSize);
        QPainterPath clip;
        clip.addRoundedRect(pictureRect, 8, 8);
        painter.save();
        painter.setClipPath(clip);
        painter.fillRect(pictureRect, Qt::white);
        painter.drawImage(pictureRect, m_picture);
        painter.restore();
        if (m_changed) {
            painter.setPen(QPen(window, 1.5));
            painter.setBrush(KisTouch::changedColor());
            painter.drawEllipse(QPointF(pictureRect.right() - 1, pictureRect.top() + 3), 5.5, 5.5);
        }
        inner.setLeft(pictureRect.right() + 12);
    } else if (!icon().isNull()) {
        const QRect iconRect(inner.left(), inner.center().y() - 10, 22, 22);
        icon().paint(&painter, iconRect, Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);
        inner.setLeft(iconRect.right() + 12);
    }

    painter.setPen(dim);
    painter.drawText(inner, Qt::AlignRight | Qt::AlignVCenter, m_detail);
    if (!m_detail.isEmpty()) {
        inner.setRight(inner.right() - painter.fontMetrics().horizontalAdvance(m_detail) - 10);
    }
    painter.setPen(text);
    const QString shown = painter.fontMetrics().elidedText(this->text(), Qt::ElideRight, inner.width());
    if (m_note.isEmpty()) {
        painter.drawText(inner, Qt::AlignLeft | Qt::AlignVCenter, shown);
        return;
    }
    const int line = painter.fontMetrics().height();
    const int top = inner.center().y() - line;
    painter.drawText(QRect(inner.left(), top, inner.width(), line), Qt::AlignLeft | Qt::AlignVCenter, shown);
    painter.setPen(dim);
    painter.drawText(QRect(inner.left(), top + line, inner.width(), line), Qt::AlignLeft | Qt::AlignVCenter,
                     painter.fontMetrics().elidedText(m_note, Qt::ElideRight, inner.width()));
}

// ---- KisTouchGroup

KisTouchGroup::KisTouchGroup(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(1);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void KisTouchGroup::addWidget(QWidget *widget)
{
    layout()->addWidget(widget);
}

bool KisTouchGroup::isEmpty() const
{
    return layout()->count() == 0;
}

void KisTouchGroup::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor window = palette().color(QPalette::Window);
    const QColor text = palette().color(QPalette::WindowText);
    const QColor line = KisTouch::mix(window, text, 0.18);
    painter.setPen(line);
    painter.setBrush(KisTouch::mix(window, text, 0.07));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (int i = 1; i < layout()->count(); i++) {
        const int y = layout()->itemAt(i)->geometry().top() - 1;
        painter.drawLine(1, y, width() - 2, y);
    }
}

// ---- KisTouchTile

KisTouchTile::KisTouchTile(const QIcon &icon, const QString &text, QWidget *parent)
    : QAbstractButton(parent)
{
    setIcon(icon);
    setText(text);
    setToolTip(text);
    setAccessibleName(text);
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

QSize KisTouchTile::sizeHint() const
{
    return QSize(90, 44 + 2 * QFontMetrics(font()).height());
}

QSize KisTouchTile::minimumSizeHint() const
{
    return QSize(60, sizeHint().height());
}

void KisTouchTile::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor window = palette().color(QPalette::Window);
    const bool active = isChecked() || isDown();
    const QColor text = palette().color(active ? QPalette::HighlightedText : QPalette::WindowText);
    painter.setPen(Qt::NoPen);
    painter.setBrush(active ? palette().color(QPalette::Highlight) : KisTouch::mix(window, text, underMouse() ? 0.14 : 0.07));
    painter.drawRoundedRect(rect(), 10, 10);
    icon().paint(&painter, QRect(width() / 2 - 13, 9, 26, 26));

    QFont small = font();
    small.setPointSizeF(font().pointSizeF() * 0.88);
    painter.setFont(small);
    painter.setPen(text);
    const QRect area(3, 38, width() - 6, height() - 40);
    const int flags = Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextWordWrap;
    QString shown = this->text();
    // Long names lose their end, not their first line
    while (shown.size() > 4 && !area.contains(painter.boundingRect(area, flags, shown))) {
        shown = shown.left(shown.size() - 2).trimmed() + QChar(0x2026);
    }
    painter.drawText(area, flags, shown);
}

// ---- KisTouchSlider

KisTouchSlider::KisTouchSlider(const QString &label, Qt::Orientation orientation, QWidget *parent)
    : QWidget(parent)
    , m_label(label)
    , m_orientation(orientation)
{
    setAccessibleName(label);
    setFocusPolicy(Qt::TabFocus);
    if (orientation == Qt::Horizontal) {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    } else {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }
}

void KisTouchSlider::setRange(qreal minimum, qreal maximum, int decimals, qreal exponent)
{
    m_minimum = minimum;
    m_maximum = qMax(maximum, minimum + 1e-6);
    m_decimals = decimals;
    m_exponent = exponent;
    setValue(m_value);
}

void KisTouchSlider::setSuffix(const QString &suffix)
{
    m_suffix = suffix;
    update();
}

void KisTouchSlider::setValue(qreal value)
{
    m_value = qBound(m_minimum, value, m_maximum);
    update();
}

void KisTouchSlider::setChanged(bool changed)
{
    m_changed = changed;
    update();
}

QSize KisTouchSlider::sizeHint() const
{
    return m_orientation == Qt::Horizontal ? QSize(260, 46) : QSize(52, 180);
}

QSize KisTouchSlider::minimumSizeHint() const
{
    return m_orientation == Qt::Horizontal ? QSize(120, 46) : QSize(52, 90);
}

qreal KisTouchSlider::positionOf(qreal value) const
{
    const qreal linear = (value - m_minimum) / (m_maximum - m_minimum);
    return std::pow(qBound(0.0, linear, 1.0), 1.0 / m_exponent);
}

qreal KisTouchSlider::valueAt(qreal position) const
{
    const qreal value =
        m_minimum + std::pow(qBound(0.0, position, 1.0), m_exponent) * (m_maximum - m_minimum);
    // Finer steps for small values, nobody can see the difference between 500 and 500.01.
    const int decimals = qAbs(value) < 10 ? m_decimals : 0;
    const qreal step = std::pow(10.0, decimals);
    return qBound(m_minimum, std::round(value * step) / step, m_maximum);
}

qreal KisTouchSlider::positionOf(const QPoint &pos) const
{
    return m_orientation == Qt::Horizontal ? qreal(pos.x()) / qMax(1, width())
                                           : 1.0 - qreal(pos.y()) / qMax(1, height());
}

void KisTouchSlider::setFromUser(qreal value)
{
    value = qBound(m_minimum, value, m_maximum);
    if (qFuzzyCompare(value + 1.0, m_value + 1.0)) {
        return;
    }
    m_value = value;
    update();
    Q_EMIT valueChanged(value);
}

QString KisTouchSlider::valueText() const
{
    const bool whole = m_decimals == 0 || qAbs(m_value) >= 100 || qFuzzyCompare(m_value + 1.0, std::round(m_value) + 1.0);
    return locale().toString(m_value, 'f', whole ? 0 : qMin(m_decimals, qAbs(m_value) < 10 ? 2 : 1)) + m_suffix;
}

void KisTouchSlider::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QColor base = palette().color(QPalette::Base);
    const QColor text = palette().color(QPalette::WindowText);
    const QColor accent = palette().color(QPalette::Highlight);

    QPainterPath outline;
    outline.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 11, 11);
    painter.fillPath(outline, base);
    painter.setClipPath(outline);

    const qreal position = positionOf(m_value);
    QRectF filled(rect());
    if (m_orientation == Qt::Horizontal) {
        filled.setWidth(width() * position);
    } else {
        filled.setTop(height() * (1.0 - position));
    }
    painter.fillRect(filled, isEnabled() ? accent : KisTouch::mix(base, text, 0.2));
    painter.setClipping(false);

    painter.setPen(isEnabled() ? text : KisTouch::mix(base, text, 0.4));
    QFont bold = font();
    bold.setBold(true);
    if (m_orientation == Qt::Horizontal) {
        const QRect inner = rect().adjusted(14, 0, -14, 0);
        painter.setFont(bold);
        const QString value = valueText();
        painter.drawText(inner, Qt::AlignRight | Qt::AlignVCenter, value);
        const int valueWidth = painter.fontMetrics().horizontalAdvance(value) + 10;
        painter.setFont(font());
        QString label = m_label;
        if (m_changed) {
            painter.save();
            painter.setPen(Qt::NoPen);
            painter.setBrush(KisTouch::changedColor());
            painter.drawEllipse(QPointF(inner.left() + 3, height() / 2.0), 3.5, 3.5);
            painter.restore();
        }
        const QRect labelRect = inner.adjusted(m_changed ? 14 : 0, 0, -valueWidth, 0);
        painter.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(label, Qt::ElideRight, labelRect.width()));
    } else {
        QFont small = font();
        small.setPointSizeF(font().pointSizeF() * 0.85);
        small.setBold(true);
        painter.setFont(small);
        painter.drawText(rect().adjusted(2, 10, -2, 0), Qt::AlignHCenter | Qt::AlignTop, valueText());
    }

    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(accent.lighter(130), 2));
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 11, 11);
    }
}

void KisTouchSlider::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    if (event->button() != Qt::LeftButton) {
        return;
    }
    m_pressPos = event->pos();
    m_pressPosition = positionOf(m_value);
    m_dragging = false;
}

void KisTouchSlider::mouseMoveEvent(QMouseEvent *event)
{
    event->accept();
    if (!(event->buttons() & Qt::LeftButton)) {
        return;
    }
    if (!m_dragging && (event->pos() - m_pressPos).manhattanLength() < 6) {
        return;
    }
    m_dragging = true;
    setFromUser(valueAt(m_pressPosition + positionOf(event->pos()) - positionOf(m_pressPos)));
}

void KisTouchSlider::mouseReleaseEvent(QMouseEvent *event)
{
    event->accept();
    if (event->button() != Qt::LeftButton) {
        return;
    }
    if (!m_dragging) {
        setFromUser(valueAt(positionOf(event->pos())));
    }
    m_dragging = false;
    Q_EMIT editingFinished();
}

void KisTouchSlider::wheelEvent(QWheelEvent *event)
{
    // Sliders sit in lists that scroll; only take the wheel when it was meant for them.
    if (!hasFocus() && !(event->modifiers() & Qt::ControlModifier) && m_orientation == Qt::Horizontal) {
        event->ignore();
        return;
    }
    event->accept();
    setFromUser(valueAt(positionOf(m_value) + event->angleDelta().y() / 120.0 * 0.02));
    Q_EMIT editingFinished();
}

void KisTouchSlider::keyPressEvent(QKeyEvent *event)
{
    qreal step = 0.0;
    if (event->key() == Qt::Key_Right || event->key() == Qt::Key_Up) {
        step = 0.01;
    } else if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Down) {
        step = -0.01;
    } else {
        QWidget::keyPressEvent(event);
        return;
    }
    setFromUser(valueAt(positionOf(m_value) + step));
    Q_EMIT editingFinished();
}

// ---- KisTouchOverlay

KisTouchOverlay::KisTouchOverlay(QWidget *window)
    : QWidget(window->window())
    , m_panel(new QFrame(this))
{
    setProperty("_kis_excludeFromLayoutThumbnail", true);
    hide();
    setAttribute(Qt::WA_DeleteOnClose);
    setFocusPolicy(Qt::StrongFocus);
    m_panel->setObjectName("touchPanel");
    m_panel->setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(KisTouch::styleSheet(window->palette()));
    parentWidget()->installEventFilter(this);
}

QBoxLayout *KisTouchOverlay::addHeader(QVBoxLayout *layout, const QString &title)
{
    QHBoxLayout *header = new QHBoxLayout;
    header->setSpacing(8);
    header->addWidget(KisTouch::heading(title, m_panel));
    header->addStretch();
    QToolButton *close = KisTouch::iconButton("close-tab", i18n("Close"), m_panel);
    connect(close, &QToolButton::clicked, this, &KisTouchOverlay::closeOverlay);
    header->addWidget(close);
    layout->addLayout(header);
    return header;
}

void KisTouchOverlay::openCentered(const QSize &size)
{
    m_size = size;
    m_dim = true;
    open();
}

void KisTouchOverlay::openSheet(const QSize &size)
{
    m_size = size;
    m_dim = true;
    m_sheet = true;
    open();
}

void KisTouchOverlay::openNextTo(QWidget *anchor, const QSize &size)
{
    m_anchor = anchor;
    m_size = size;
    open();
}

void KisTouchOverlay::open()
{
    placePanel();
    show();
    raise();
    if (!focusWidget()) {
        setFocus();
    }
}

void KisTouchOverlay::placePanel()
{
    setGeometry(parentWidget()->rect());

    if (m_sheet) {
        const int content = m_panel->sizeHint().height();
        if (width() < height()) {
            const int wanted = qMin(content, height() * 4 / 5);
            m_panel->setGeometry(0, height() - wanted, width(), wanted);
            return;
        }
        const QSize size = m_size.boundedTo(QSize(m_size.width(), content)).boundedTo(this->size() - QSize(24, 24));
        m_panel->setGeometry(QRect(QPoint((width() - size.width()) / 2, (height() - size.height()) / 2), size));
        return;
    }

    const int margin = 12;
    const QRect area = rect().adjusted(margin, margin, -margin, -margin);
    QSize size = m_size;
    if (size.width() <= 0) {
        size.setWidth(area.width());
    }
    if (size.height() <= 0) {
        size.setHeight(m_anchor || m_size.width() > 0 ? m_panel->sizeHint().height() : area.height());
    }
    size = size.expandedTo(m_panel->minimumSizeHint()).boundedTo(area.size());

    QRect geometry(QPoint(), size);
    if (m_anchor) {
        const QRect anchor(m_anchor->mapTo(parentWidget(), QPoint()), m_anchor->size());
        const int above = anchor.top() - area.top();
        const int below = area.bottom() - anchor.bottom();
        const int before = anchor.left() - area.left();
        const int after = area.right() - anchor.right();
        geometry.moveCenter(anchor.center());
        if (qMax(above, below) >= size.height() + 8) {
            if (below >= above) {
                geometry.moveTop(anchor.bottom() + 8);
            } else {
                geometry.moveBottom(anchor.top() - 8);
            }
        } else if (after >= before) {
            geometry.moveLeft(anchor.right() + 8);
        } else {
            geometry.moveRight(anchor.left() - 8);
        }
    } else {
        geometry.moveCenter(area.center());
    }
    geometry.moveLeft(qBound(area.left(), geometry.left(), area.right() - geometry.width() + 1));
    geometry.moveTop(qBound(area.top(), geometry.top(), area.bottom() - geometry.height() + 1));
    m_panel->setGeometry(geometry);
}

void KisTouchOverlay::closeOverlay()
{
    if (isHidden()) {
        return;
    }
    hide();
    Q_EMIT closed();
    deleteLater();
}

bool KisTouchOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && event->type() == QEvent::Resize && isVisible()) {
        placePanel();
    }
    return QWidget::eventFilter(watched, event);
}

void KisTouchOverlay::paintEvent(QPaintEvent *)
{
    if (m_dim) {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(0, 0, 0, 110));
    }
}

void KisTouchOverlay::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    m_pressedOutside = !m_panel->geometry().contains(event->pos());
}

void KisTouchOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    event->accept();
    if (m_pressedOutside && !m_panel->geometry().contains(event->pos())) {
        closeOverlay();
    }
}

void KisTouchOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape || event->key() == Qt::Key_Back) {
        event->accept();
        closeOverlay();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ---- small things

void kisTouchPaintSwitch(QPainter &painter, const QRectF &rect, const QPalette &palette, Qt::CheckState state, bool enabled)
{
    const QColor window = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::WindowText);
    const bool on = state == Qt::Checked;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    if (!enabled) {
        painter.setOpacity(0.45);
    }
    const QColor frame = on ? palette.color(QPalette::Highlight) : KisTouch::mix(window, text, 0.55);
    painter.setPen(QPen(frame, 2));
    painter.setBrush(on ? frame : palette.color(QPalette::Base));
    const QRectF outline = rect.adjusted(1, 1, -1, -1);
    painter.drawRoundedRect(outline, outline.height() / 2, outline.height() / 2);
    const qreal radius = outline.height() / 2 - 3.5;
    const qreal x = state == Qt::PartiallyChecked ? outline.center().x()
        : on                                     ? outline.right() - outline.height() / 2
                                                 : outline.left() + outline.height() / 2;
    painter.setPen(Qt::NoPen);
    painter.setBrush(on ? palette.color(QPalette::HighlightedText) : KisTouch::mix(window, text, 0.75));
    painter.drawEllipse(QPointF(x, outline.center().y()), radius, radius);
    painter.restore();
}

namespace
{
/// Stays at the lower edge of the window.
class UndoBar : public QFrame
{
public:
    explicit UndoBar(QWidget *window)
        : QFrame(window)
    {
        window->installEventFilter(this);
    }

    void place()
    {
        const QSize area = parentWidget()->size();
        const QSize size(qMin(area.width() - 24, 460), sizeHint().height());
        setGeometry(QRect(QPoint((area.width() - size.width()) / 2, area.height() - size.height() - 16), size));
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == parentWidget() && event->type() == QEvent::Resize) {
            place();
        }
        return QFrame::eventFilter(watched, event);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override { event->accept(); }
};
}

void kisTouchOfferUndo(QWidget *window, const QString &text, std::function<void()> undo)
{
    window = window->window();
    static QPointer<UndoBar> previous;
    delete previous;
    UndoBar *bar = new UndoBar(window);
    previous = bar;
    bar->setObjectName("touchPanel");
    bar->setStyleSheet(KisTouch::styleSheet(window->palette()));
    QHBoxLayout *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(18, 6, 6, 6);
    QLabel *label = new QLabel(text, bar);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(label, 1);
    QToolButton *button = KisTouch::textButton(i18n("Undo"), bar, true);
    layout->addWidget(button);
    QObject::connect(button, &QToolButton::clicked, bar, [bar, undo]() {
        bar->hide();
        bar->deleteLater();
        undo();
    });
    QTimer::singleShot(10000, bar, &QObject::deleteLater);
    bar->place();
    bar->show();
    bar->raise();
}

// ---- questions

void kisTouchAskForText(QWidget *window,
                        const QString &title,
                        const QString &text,
                        const QString &acceptText,
                        std::function<void(const QString &)> accepted)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(20, 12, 12, 20);
    layout->setSpacing(12);
    overlay->addHeader(layout, title);
    QLineEdit *edit = new QLineEdit(text, overlay->panel());
    layout->addWidget(edit);
    QHBoxLayout *buttons = new QHBoxLayout;
    buttons->addStretch();
    QToolButton *cancel = KisTouch::textButton(i18n("Cancel"), overlay->panel());
    QToolButton *accept = KisTouch::textButton(acceptText, overlay->panel(), true);
    buttons->addWidget(cancel);
    buttons->addWidget(accept);
    layout->addLayout(buttons);

    auto finish = [=]() {
        const QString result = edit->text().trimmed();
        if (!result.isEmpty()) {
            overlay->closeOverlay();
            accepted(result);
        }
    };
    accept->setEnabled(!text.trimmed().isEmpty());
    QObject::connect(edit, &QLineEdit::textChanged, accept, [=](const QString &current) {
        accept->setEnabled(!current.trimmed().isEmpty());
    });
    QObject::connect(edit, &QLineEdit::returnPressed, overlay, finish);
    QObject::connect(accept, &QToolButton::clicked, overlay, finish);
    QObject::connect(cancel, &QToolButton::clicked, overlay, &KisTouchOverlay::closeOverlay);
    overlay->openCentered(QSize(420, 0));
    edit->setFocus();
    edit->selectAll();
}

void kisTouchConfirm(QWidget *window,
                     const QString &title,
                     const QString &text,
                     const QString &acceptText,
                     std::function<void()> accepted)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(20, 12, 12, 20);
    layout->setSpacing(12);
    overlay->addHeader(layout, title);
    layout->addWidget(KisTouch::note(text, overlay->panel()));
    QHBoxLayout *buttons = new QHBoxLayout;
    buttons->addStretch();
    QToolButton *cancel = KisTouch::textButton(i18n("Cancel"), overlay->panel());
    QToolButton *accept = KisTouch::textButton(acceptText, overlay->panel(), true);
    buttons->addWidget(cancel);
    buttons->addWidget(accept);
    layout->addLayout(buttons);
    QObject::connect(accept, &QToolButton::clicked, overlay, [=]() {
        overlay->closeOverlay();
        accepted();
    });
    QObject::connect(cancel, &QToolButton::clicked, overlay, &KisTouchOverlay::closeOverlay);
    overlay->openCentered(QSize(420, 0));
}
