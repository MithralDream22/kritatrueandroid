/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisControllerEditor.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include <QBoxLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QMap>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QToolButton>
#include <QToolTip>

#include <klocalizedstring.h>

#include "KisActionCatalog.h"
#include "KisActionFinder.h"
#include "KisGamepadManager.h"
#include "KisMainWindow.h"
#include "KisTouchWidgets.h"
#include "kis_config.h"

namespace
{
/// Which side of the controller a button's label is on.
enum Side { LeftSide, RightSide, TopSide, BottomSide };
enum Shape { Edge, Pad, Face, Small };

/// The buttons as they are on the 8BitDo Micro held level, on a body of 420 x 240.
struct Place {
    const char *button;
    qreal x;
    qreal y;
    Shape shape;
    Side side;       ///< of the label while the controller is level, in the order of this list
    Side turnedSide; ///< the same after a quarter turn
    const char *printed; ///< what the 8BitDo has on the button if it isn't the name used here
};

const Place places[] = {
    {"l2", 53, 6, Edge, TopSide, LeftSide, "L2"},       {"l1", 122, 6, Edge, TopSide, LeftSide, "L"},
    {"r1", 298, 6, Edge, TopSide, LeftSide, "R"},       {"r2", 367, 6, Edge, TopSide, LeftSide, "R2"},
    {"up", 95, 92, Pad, LeftSide, LeftSide, nullptr},   {"left", 62, 125, Pad, LeftSide, RightSide, nullptr},
    {"down", 95, 158, Pad, LeftSide, RightSide, nullptr}, {"right", 128, 125, Pad, LeftSide, RightSide, nullptr},
    {"x", 325, 85, Face, RightSide, LeftSide, nullptr}, {"a", 365, 125, Face, RightSide, RightSide, nullptr},
    {"b", 325, 165, Face, RightSide, RightSide, nullptr}, {"y", 285, 125, Face, RightSide, RightSide, nullptr},
    {"select", 182, 92, Small, BottomSide, LeftSide, "−"}, {"star", 182, 166, Small, BottomSide, RightSide, nullptr},
    {"home", 238, 166, Small, BottomSide, RightSide, nullptr}, {"start", 238, 92, Small, BottomSide, LeftSide, "+"},
};

const Place *placeOf(const QString &button)
{
    for (const Place &place : places) {
        if (button == QLatin1String(place.button)) {
            return &place;
        }
    }
    return nullptr;
}

QColor faceColor(const QString &button)
{
    static const QMap<QString, QColor> colors {
        {"a", QColor(0x6f, 0xd0, 0x6f)}, {"b", QColor(0xff, 0x7a, 0x70)},
        {"x", QColor(0x5a, 0xa9, 0xff)}, {"y", QColor(0xff, 0xd2, 0x4a)}};
    return colors.value(button);
}

/// What a button has on it, drawn in one style for all of them. Letters stay upright when the controller is turned.
void paintSymbol(QPainter &painter, const QString &button, const QRectF &rect, const QColor &color, bool turned)
{
    static const QMap<QString, int> arrows {{"up", 0}, {"right", 90}, {"down", 180}, {"left", 270}};
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    if (arrows.contains(button)) {
        painter.translate(rect.center());
        painter.rotate(arrows.value(button) - (turned ? 90 : 0));
        const qreal size = rect.height() * 0.3;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(QPolygonF() << QPointF(0, -size) << QPointF(size, size * 0.7) << QPointF(-size, size * 0.7));
    } else if (button == QLatin1String("select") || button == QLatin1String("start") || button == QLatin1String("home")
               || button == QLatin1String("star")) {
        const qreal side = rect.height() * 0.62;
        painter.translate(rect.center() - QPointF(side / 2, side / 2));
        painter.scale(side / 16, side / 16);
        painter.setPen(QPen(color, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        if (button == QLatin1String("select")) {
            painter.drawRect(QRectF(1.5, 1.5, 8.5, 8.5));
            painter.drawPolyline(QPolygonF() << QPointF(6, 12.8) << QPointF(6, 14.5) << QPointF(14.5, 14.5)
                                             << QPointF(14.5, 6) << QPointF(12.8, 6));
        } else if (button == QLatin1String("start")) {
            for (qreal y : {3.0, 8.0, 13.0}) {
                painter.drawLine(QPointF(1.5, y), QPointF(14.5, y));
            }
        } else if (button == QLatin1String("home")) {
            painter.drawPolyline(QPolygonF() << QPointF(1.2, 8) << QPointF(8, 1.8) << QPointF(14.8, 8));
            painter.drawPolyline(QPolygonF() << QPointF(3.4, 7) << QPointF(3.4, 14) << QPointF(12.6, 14) << QPointF(12.6, 7));
        } else {
            QPolygonF star;
            for (int i = 0; i < 10; i++) {
                const qreal angle = M_PI * i / 5;
                const qreal radius = i % 2 ? 3.4 : 7.6;
                star << QPointF(8 + radius * std::sin(angle), 8.4 - radius * std::cos(angle));
            }
            painter.drawPolygon(star);
        }
    } else {
        QFont font = painter.font();
        font.setBold(true);
        const QString label = KisGamepadManager::buttonLabel(button);
        font.setPixelSize(qMax(8, int(rect.height() * (label.size() > 1 ? 0.5 : 0.62))));
        painter.setFont(font);
        painter.setPen(color);
        painter.drawText(rect, Qt::AlignCenter | Qt::TextDontClip, label);
    }
    painter.restore();
}
}

/**
 * The controller in its real proportions. Every button has a label beside it
 * that says what it does, joined by a line.
 */
class KisControllerEditor::Picture : public QWidget
{
public:
    Picture(std::function<void(const QString &)> selected, QWidget *parent)
        : QWidget(parent)
        , m_selected(selected)
    {
        setMinimumSize(400, 360);
        setMouseTracking(true);
    }

    struct Texts {
        QString tap;
        QString hold;
    };

    void setTexts(const QMap<QString, Texts> &texts)
    {
        m_texts = texts;
        Q_FOREACH (const QString &button, texts.keys()) {
            addButton(button);
        }
        update();
    }

    /// Buttons this controller doesn't have get a label below it.
    void addButton(const QString &button)
    {
        if (!placeOf(button) && !m_extras.contains(button)) {
            m_extras << button;
            arrange();
        }
    }

    void setCurrent(const QString &button)
    {
        m_current = button;
        update();
    }

    void setLit(const QString &button, bool lit)
    {
        if (lit) {
            m_lit.insert(button);
        } else {
            m_lit.remove(button);
        }
        update();
    }

    void setTurned(bool turned)
    {
        m_turned = turned;
        arrange();
    }

protected:
    void resizeEvent(QResizeEvent *) override { arrange(); }

    void mousePressEvent(QMouseEvent *event) override
    {
        const QString button = buttonAt(event->pos());
        if (!button.isEmpty()) {
            m_selected(button);
        }
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip) {
            const QString button = buttonAt(static_cast<QHelpEvent *>(event)->pos());
            const Texts texts = m_texts.value(button);
            QStringList lines {KisGamepadManager::buttonLabel(button)};
            if (!texts.tap.isEmpty()) {
                lines << i18n("Tap: %1", texts.tap);
            }
            if (!texts.hold.isEmpty()) {
                lines << i18n("Hold: %1", texts.hold);
            }
            QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(),
                               button.isEmpty() ? QString() : lines.join(QLatin1Char('\n')), this);
            return true;
        }
        return QWidget::event(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor window = palette().color(QPalette::Window);
        const QColor text = palette().color(QPalette::WindowText);

        painter.setPen(Qt::NoPen);
        painter.setBrush(KisTouch::mix(window, Qt::black, 0.3));
        painter.drawRoundedRect(rect(), 14, 14);

        // The body, dark in every theme like the letters' colors want it
        const QColor body(0x3b, 0x40, 0x48);
        const QColor edge(0x7b, 0x83, 0x8f);
        const QColor dark(0x15, 0x17, 0x1b);
        painter.save();
        painter.translate(m_origin);
        painter.scale(m_scale, m_scale);
        if (m_turned) {
            painter.translate(0, 420);
            painter.rotate(-90);
        }
        for (const Place &place : places) {
            if (place.shape == Edge) {
                painter.setPen(QPen(edge, 1.5));
                painter.setBrush(isOn(place.button) ? onColor(place.button) : QColor(0x55, 0x5b, 0x65));
                painter.drawRoundedRect(QRectF(place.x - 29, -10, 58, 45), 9, 9);
            }
        }
        painter.setPen(QPen(edge, 2));
        painter.setBrush(body);
        painter.drawRoundedRect(QRectF(12, 22, 396, 204), 40, 40);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0x2f, 0x33, 0x3a));
        painter.drawEllipse(QPointF(325, 125), 66, 66);
        QPainterPath cross;
        cross.addRoundedRect(QRectF(47, 110, 96, 30), 4, 4);
        QPainterPath other;
        other.addRoundedRect(QRectF(80, 77, 30, 96), 4, 4);
        painter.setPen(QPen(QColor(0x6b, 0x72, 0x7d), 1.5));
        painter.setBrush(dark);
        painter.drawPath(cross.united(other));
        painter.restore();

        // Lines first, so that they end behind the buttons
        const QColor lineColor(0xa8, 0xa8, 0xa8);
        for (bool on : {false, true}) {
            for (const Place &place : places) {
                if (isOn(place.button) == on) {
                    painter.setPen(QPen(on ? onColor(place.button) : lineColor, on ? 2.5 : 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawPolyline(lineOf(place));
                }
            }
        }

        for (const Place &place : places) {
            const QString button = place.button;
            const QRectF rect = buttonRect(place);
            const bool on = isOn(button);
            const QColor letters = on ? onTextColor(button) : place.shape == Face ? faceColor(button) : QColor(0xf0, 0xf0, 0xf0);
            if (place.shape != Edge && (on || place.shape != Pad)) {
                painter.setPen(place.shape == Pad ? QPen(Qt::NoPen)
                                                  : QPen(on ? onColor(button) : place.shape == Face ? letters : edge,
                                                         place.shape == Face ? 2 : 1.4));
                painter.setBrush(on ? onColor(button) : dark);
                const qreal radius = place.shape == Pad ? 4 : rect.height() / 2;
                painter.drawRoundedRect(rect, radius, radius);
            }
            QRectF symbol = rect;
            if (place.shape == Edge) {
                symbol = QRectF(0, 0, 30 * m_scale, 30 * m_scale);
                symbol.moveCenter(rect.center());
            }
            paintSymbol(painter, button, symbol, letters, m_turned);
        }

        for (auto it = m_labels.constBegin(); it != m_labels.constEnd(); ++it) {
            const QString button = it.key();
            const QRectF rect = it.value();
            const bool on = isOn(button);
            const QColor letters = on ? onTextColor(button) : text;
            painter.setPen(QPen(on ? onColor(button) : KisTouch::mix(window, text, 0.32), 1));
            painter.setBrush(on ? onColor(button) : KisTouch::mix(window, text, 0.1));
            painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
            QRectF inner = rect.adjusted(6, 2, -5, -2);

            const Place *place = placeOf(button);
            if (place) {
                const bool wide = place->shape == Edge;
                const QRectF key(inner.left(), inner.center().y() - 12, wide ? 27 : 24, 24);
                const QColor ring = on ? letters : place->shape == Face ? faceColor(button) : KisTouch::mix(window, text, 0.6);
                const QColor symbol = on ? letters : place->shape == Face && window.lightness() < 128 ? faceColor(button) : letters;
                painter.setPen(QPen(ring, 1.5));
                painter.setBrush(Qt::NoBrush);
                const qreal radius = place->shape == Face || place->shape == Small ? 12 : 6;
                painter.drawRoundedRect(key, radius, radius);
                paintSymbol(painter, button, key, symbol, m_turned);
                inner.setLeft(key.right() + 6);
            }
            paintLabel(painter, inner, button, letters);
        }
    }

private:
    bool isOn(const QString &button) const { return m_lit.contains(button) || button == m_current; }
    QColor onColor(const QString &button) const
    {
        return m_lit.contains(button) ? KisTouch::changedColor() : palette().color(QPalette::Highlight);
    }
    QColor onTextColor(const QString &button) const
    {
        return m_lit.contains(button) ? QColor(Qt::black) : palette().color(QPalette::HighlightedText);
    }

    /// Up to four short lines: what a tap does, then what holding does.
    void paintLabel(QPainter &painter, const QRectF &area, const QString &button, const QColor &color) const
    {
        const Texts texts = m_texts.value(button);
        QFont normal = font();
        normal.setPixelSize(12);
        QFont bold = normal;
        bold.setBold(true);
        QVector<QPair<QFont, QString>> parts;
        if (!placeOf(button)) {
            parts << qMakePair(bold, KisGamepadManager::buttonLabel(button));
        }
        if (!texts.tap.isEmpty()) {
            parts << qMakePair(placeOf(button) ? bold : normal, texts.tap);
        }
        if (!texts.hold.isEmpty()) {
            parts << qMakePair(normal, i18nc("What holding a controller button does, short", "Hold: %1", texts.hold));
        }
        if (texts.tap.isEmpty() && texts.hold.isEmpty()) {
            parts << qMakePair(normal, i18nc("A controller button without an action", "Nothing yet"));
        }
        const int line = QFontMetrics(bold).height() - 1;
        const int most = qMax(parts.size(), int(area.height()) / line);
        QVector<int> counts;
        int total = 0;
        for (const auto &part : parts) {
            const QRect needed = QFontMetrics(part.first).boundingRect(QRect(0, 0, int(area.width()), 1000), Qt::TextWordWrap, part.second);
            counts << qBound(1, qRound(qreal(needed.height()) / QFontMetrics(part.first).height()), 2);
            total += counts.last();
        }
        for (int i = counts.size() - 1; i >= 0 && total > most; i--) {
            total -= counts[i] - 1;
            counts[i] = 1;
        }
        qreal y = area.center().y() - total * line / 2.0;
        painter.setPen(color);
        for (int i = 0; i < parts.size(); i++) {
            painter.setFont(parts[i].first);
            const QFontMetrics metrics(parts[i].first);
            // The first line as the words fall, the rest shortened if it has to be
            QString rest = parts[i].second;
            for (int j = 0; j < counts[i]; j++) {
                QString shown = rest;
                if (j < counts[i] - 1) {
                    QStringList words = rest.split(QLatin1Char(' '));
                    shown = words.takeFirst();
                    while (!words.isEmpty() && metrics.horizontalAdvance(shown + QLatin1Char(' ') + words.first()) <= area.width()) {
                        shown += QLatin1Char(' ') + words.takeFirst();
                    }
                    rest = words.join(QLatin1Char(' '));
                }
                painter.drawText(QRectF(area.left(), y, area.width(), line), Qt::AlignLeft | Qt::AlignVCenter,
                                 metrics.elidedText(shown, Qt::ElideRight, int(area.width())));
                y += line;
            }
        }
    }

    QPointF onPicture(qreal x, qreal y) const
    {
        return m_origin + (m_turned ? QPointF(y, 420 - x) : QPointF(x, y)) * m_scale;
    }

    QRectF buttonRect(const Place &place) const
    {
        QSizeF size;
        switch (place.shape) {
        case Edge:
            size = m_turned ? QSizeF(32, 58) : QSizeF(58, 32);
            break;
        case Pad:
            size = QSizeF(31, 31);
            break;
        case Face:
            size = QSizeF(38, 38);
            break;
        case Small:
            size = QSizeF(27, 27);
            break;
        }
        QRectF rect(QPointF(), size * m_scale);
        rect.moveCenter(onPicture(place.x, place.y));
        return rect;
    }

    QPolygonF lineOf(const Place &place) const
    {
        const QPointF start = onPicture(place.x, place.y);
        const QRectF label = m_labels.value(place.button);
        const qreal middle = label.center().y();
        if (m_turned) {
            const bool left = place.turnedSide == LeftSide;
            const QPointF bend(m_origin.x() + (left ? -13 : 238) * m_scale, start.y());
            return QPolygonF() << (place.shape == Edge ? bend : start) << bend << QPointF(left ? label.right() + 3 : label.left() - 3, middle);
        }
        switch (place.side) {
        case TopSide:
            return QPolygonF() << onPicture(place.x, -11) << onPicture(place.x, -20) << QPointF(label.center().x(), label.bottom() + 2);
        case BottomSide: {
            // Side by side out of the lower edge, the upper two around the lower two
            static const QMap<QString, qreal> lanes {{"select", 154}, {"star", 182}, {"home", 238}, {"start", 266}};
            const qreal lane = lanes.value(place.button);
            QPolygonF line;
            line << start;
            if (!qFuzzyCompare(lane, place.x)) {
                line << onPicture(lane, place.y + 14);
            }
            return line << onPicture(lane, 234) << QPointF(label.center().x(), label.top() - 2);
        }
        case LeftSide:
        case RightSide:
            break;
        }
        const bool left = place.side == LeftSide;
        const qreal end = left ? label.right() + 2 : label.left() - 2;
        const qreal bendX = left ? 8 : 412;
        const QString button = place.button;
        if (button == QLatin1String("right") || button == QLatin1String("y")) {
            // On the far side of the others: below them
            return QPolygonF() << start << onPicture(place.x, 190) << onPicture(place.x + (left ? -10 : 10), 200)
                               << onPicture(bendX, 200) << QPointF(end, middle);
        }
        return QPolygonF() << start << onPicture(bendX, place.y) << QPointF(end, middle);
    }

    void arrange()
    {
        m_labels.clear();
        const int margin = 8;
        const int extraRows = (m_extras.size() + 3) / 4;
        const int extraHeight = 46;
        const QRectF area = QRectF(rect()).adjusted(margin, margin, -margin, -margin - extraRows * (extraHeight + 6));
        for (int i = 0; i < m_extras.size(); i++) {
            const qreal width = (area.width() - 3 * 6) / 4;
            m_labels[m_extras[i]] = QRectF(area.left() + (i % 4) * (width + 6), area.bottom() + 6 + (i / 4) * (extraHeight + 6),
                                           width, extraHeight);
        }

        if (m_turned) {
            const qreal labelWidth = qBound(110.0, area.width() * 0.245, 190.0);
            const qreal gap = 5;
            const qreal labelHeight = qMin(60.0, (area.height() - 7 * gap) / 8);
            m_scale = qMin(1.4, qMin((area.height() - 8) / 420, (area.width() - 2 * labelWidth - 46) / 262));
            m_origin = QPointF(area.center().x() - 120 * m_scale + 7 * m_scale, area.center().y() - 210 * m_scale);
            for (Side side : {LeftSide, RightSide}) {
                QVector<const Place *> column;
                for (const Place &place : places) {
                    if (place.turnedSide == side) {
                        column << &place;
                    }
                }
                std::sort(column.begin(), column.end(), [](const Place *a, const Place *b) { return a->x > b->x; });
                // As close to its button as the others let it be
                QVector<qreal> tops;
                qreal free = area.top();
                for (const Place *place : column) {
                    tops << qMax(free, onPicture(place->x, place->y).y() - labelHeight / 2);
                    free = tops.last() + labelHeight + gap;
                }
                qreal limit = area.bottom() - labelHeight;
                for (int i = column.size() - 1; i >= 0; i--) {
                    tops[i] = qMin(tops[i], limit);
                    limit = tops[i] - labelHeight - gap;
                    m_labels[column[i]->button] = QRectF(side == LeftSide ? area.left() : area.right() - labelWidth, tops[i],
                                                         labelWidth, labelHeight);
                }
            }
        } else {
            const qreal labelHeight = qMin(60.0, area.height() / 7);
            const qreal labelWidth = qBound(104.0, area.width() * 0.22, 190.0);
            m_scale = qMin(1.5, qMin((area.width() - 2 * labelWidth - 32) / 400, (area.height() - 2 * labelHeight - 90) / 240));
            m_origin = QPointF(area.center().x() - 210 * m_scale, area.center().y() - 122 * m_scale);
            QMap<Side, int> count;
            const qreal wide = (area.width() - 3 * 7) / 4;
            for (const Place &place : places) {
                const int index = count[place.side]++;
                QRectF label(0, 0, place.side == TopSide || place.side == BottomSide ? wide : labelWidth, labelHeight);
                if (place.side == TopSide || place.side == BottomSide) {
                    label.moveTopLeft(QPointF(area.left() + index * (wide + 7),
                                              place.side == TopSide ? area.top() : area.bottom() - labelHeight));
                } else {
                    label.moveTopLeft(QPointF(place.side == LeftSide ? area.left() : area.right() - labelWidth,
                                              area.center().y() + (index - 2) * (labelHeight + 7) + 3));
                }
                m_labels[place.button] = label;
            }
        }
        update();
    }

    QString buttonAt(const QPointF &pos) const
    {
        for (auto it = m_labels.constBegin(); it != m_labels.constEnd(); ++it) {
            if (it.value().contains(pos)) {
                return it.key();
            }
        }
        // The nearest one, fingers are wider than these buttons
        QString nearest;
        qreal shortest = 30;
        for (const Place &place : places) {
            const qreal distance = QLineF(pos, onPicture(place.x, place.y)).length();
            if (distance < shortest || buttonRect(place).contains(pos)) {
                nearest = place.button;
                shortest = qMin(shortest, distance);
            }
        }
        return nearest;
    }

private:
    std::function<void(const QString &)> m_selected;
    QMap<QString, Texts> m_texts;
    QMap<QString, QRectF> m_labels;
    QStringList m_extras;
    QSet<QString> m_lit;
    QString m_current;
    QPointF m_origin;
    qreal m_scale {1.0};
    bool m_turned {false};
};

KisControllerEditor::KisControllerEditor(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
{
    KisGamepadManager *manager = KisGamepadManager::instance();

    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(8);

    m_toolBar = new QWidget(this);
    QHBoxLayout *top = new QHBoxLayout(m_toolBar);
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(8);
    m_deviceLabel = KisTouch::note(QString(), m_toolBar);
    m_deviceLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    top->addWidget(m_deviceLabel, 1);
    top->addStretch(0); // in case the label goes below
    auto turnButton = [&](const char *icon, const QString &toolTip, bool turned) {
        QToolButton *button = KisTouch::iconButton(QLatin1String(icon), toolTip, m_toolBar);
        button->setIconSize(QSize(28, 28));
        button->setCheckable(true);
        connect(button, &QToolButton::clicked, this, [this, turned]() { setTurned(turned); });
        top->addWidget(button);
        return button;
    };
    m_levelButton = turnButton("touch-pad-level", i18n("Held level"), false);
    m_turnedButton = turnButton("touch-pad-turned", i18n("Held like a remote, a quarter turn to the left"), true);
    m_testButton = KisTouch::textButton(i18n("Test"), m_toolBar);
    m_testButton->setCheckable(true);
    m_testButton->setToolTip(i18n("Press buttons to see whether they arrive, without changing anything"));
    connect(m_testButton, &QToolButton::toggled, this, &KisControllerEditor::setTesting);
    top->addWidget(m_testButton);
    m_layoutButton = KisTouch::textButton(QString(), m_toolBar);
    connect(m_layoutButton, &QToolButton::clicked, this, &KisControllerEditor::openLayoutMenu);
    top->addWidget(m_layoutButton);
    outer->addWidget(m_toolBar);

    m_body = new QBoxLayout(QBoxLayout::LeftToRight);
    m_body->setSpacing(12);
    outer->addLayout(m_body, 1);

    m_picture = new Picture([this](const QString &button) { select(button); }, this);
    m_body->addWidget(m_picture, 6);

    m_editSide = new QWidget(this);
    QVBoxLayout *edit = new QVBoxLayout(m_editSide);
    edit->setContentsMargins(0, 0, 0, 0);
    edit->setSpacing(8);
    m_selectedLabel = KisTouch::heading(QString(), m_editSide);
    m_printedLabel = KisTouch::note(QString(), m_editSide);
    QVBoxLayout *question = new QVBoxLayout;
    question->setSpacing(0);
    question->addWidget(m_selectedLabel);
    question->addWidget(m_printedLabel);
    edit->addLayout(question);
    QHBoxLayout *sides = new QHBoxLayout;
    sides->setSpacing(6);
    auto sideButton = [&](bool hold) {
        QToolButton *button = KisTouch::textButton(QString(), m_editSide);
        button->setCheckable(true);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect(button, &QToolButton::clicked, this, [this, hold]() { setHoldSide(hold); });
        sides->addWidget(button, 1);
        return button;
    };
    m_tapButton = sideButton(false);
    m_holdButton = sideButton(true);
    m_clearButton = KisTouch::iconButton("edit-delete", i18n("Remove this action from the button"), m_editSide);
    connect(m_clearButton, &QToolButton::clicked, this, [this]() { assign(QString()); });
    sides->addWidget(m_clearButton);
    edit->addLayout(sides);
    m_finder = new KisActionFinder(window, true, false, m_editSide);
    connect(m_finder, &KisActionFinder::entryChosen, this, &KisControllerEditor::assign);
    edit->addWidget(m_finder, 1);
    m_body->addWidget(m_editSide, 4);

    m_testNote = KisTouch::note(i18n("Press any button. The one that arrives lights up in the picture. If nothing "
                                     "lights up, check that the controller is connected in the tablet's Bluetooth "
                                     "settings, or switch it to another mode (X-input and Android mode both work)."),
                                this);
    m_testNote->setAlignment(Qt::AlignCenter);
    m_testNote->hide();
    m_body->addWidget(m_testNote, 4);

    connect(manager, &KisGamepadManager::sigButton, this, [this](const QString &button, bool pressed) {
        m_picture->addButton(button);
        m_picture->setLit(button, pressed);
        if (pressed && !m_testing) {
            select(button);
        }
    });
    connect(manager, &KisGamepadManager::sigLayoutChanged, this, &KisControllerEditor::updateTexts);
    connect(manager, &KisGamepadManager::sigDeviceChanged, this, &KisControllerEditor::updateTexts);
    manager->setPaused(true);

    setTurned(KisConfig(true).readEntry("TouchControllerTurned", false));
    updateTexts();
    select("a");
}

KisControllerEditor::~KisControllerEditor()
{
    KisGamepadManager::instance()->setPaused(false);
}

void KisControllerEditor::open(KisMainWindow *window)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(12, 6, 12, 12);
    layout->setSpacing(6);
    QBoxLayout *header = overlay->addHeader(layout, i18n("Controller"));
    KisControllerEditor *editor = new KisControllerEditor(window, overlay->panel());
    header->insertWidget(1, editor->toolBar(), 1);
    layout->addWidget(editor, 1);
    overlay->openCentered(QSize(1240, 1240));
}

void KisControllerEditor::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_body->setDirection(width() > height() * 1.1 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);

    // In a narrow window, the header has no room for a sentence
    QBoxLayout *own = static_cast<QBoxLayout *>(layout());
    QBoxLayout *header = static_cast<QBoxLayout *>(m_toolBar->layout());
    const bool below = width() < 700;
    if (below != (own->indexOf(m_deviceLabel) >= 0)) {
        if (below) {
            header->removeWidget(m_deviceLabel);
            own->insertWidget(own->indexOf(m_body), m_deviceLabel);
        } else {
            own->removeWidget(m_deviceLabel);
            header->insertWidget(0, m_deviceLabel, 1);
        }
    }
}

void KisControllerEditor::setTurned(bool turned)
{
    KisConfig(false).writeEntry("TouchControllerTurned", turned);
    m_levelButton->setChecked(!turned);
    m_turnedButton->setChecked(turned);
    m_picture->setTurned(turned);
    updateTexts();
}

void KisControllerEditor::select(const QString &button)
{
    m_picture->addButton(button);
    m_selected = button;
    const KisGamepadManager::Binding binding = KisGamepadManager::instance()->binding(button);
    m_holdSide = binding.tap.isEmpty() && !binding.hold.isEmpty();
    m_finder->setWithHoldActions(m_holdSide);
    updateTexts();
}

void KisControllerEditor::setHoldSide(bool hold)
{
    m_holdSide = hold;
    m_finder->setWithHoldActions(hold);
    updateTexts();
}

void KisControllerEditor::updateTexts()
{
    KisGamepadManager *manager = KisGamepadManager::instance();
    const KisGamepadManager::Layout layout = manager->layout();

    auto text = [this](const QString &id) {
        return id.isEmpty() ? QString() : KisActionCatalog::entry(m_window, id).text;
    };
    QMap<QString, Picture::Texts> texts;
    for (auto it = layout.begin(); it != layout.end(); ++it) {
        texts[it.key()] = {text(it.value().tap), text(it.value().hold)};
    }
    m_picture->setTexts(texts);
    m_picture->setCurrent(m_testing ? QString() : m_selected);

    m_deviceLabel->setText(manager->deviceName().isEmpty()
                               ? i18n("No controller yet. Connect it and press a button.")
                               : i18n("%1 connected", manager->deviceName()));
    m_layoutButton->setText(i18n("Layout: %1", manager->currentLayoutName()));

    if (m_selected.isEmpty()) {
        return;
    }
    const KisGamepadManager::Binding binding = layout.value(m_selected);
    const QString nothing = i18nc("A controller button without an action", "nothing");
    // The arrows are named by where they point the way the controller is held
    static const QHash<QString, QString> quarterTurn {{"right", "up"}, {"up", "left"}, {"left", "down"}, {"down", "right"}};
    const QString seenAs = m_turnedButton->isChecked() ? quarterTurn.value(m_selected, m_selected) : m_selected;
    m_selectedLabel->setText(i18n("What should %1 do?", KisGamepadManager::buttonLabel(seenAs)));
    const Place *place = placeOf(m_selected);
    m_printedLabel->setText(place && place->printed ? i18n("The 8BitDo has %1 on this button.", QString::fromUtf8(place->printed)) : QString());
    m_printedLabel->setVisible(!m_printedLabel->text().isEmpty());
    m_tapButton->setText(i18n("Tap: %1", binding.tap.isEmpty() ? nothing : text(binding.tap)));
    m_holdButton->setText(i18n("Hold: %1", binding.hold.isEmpty() ? nothing : text(binding.hold)));
    m_tapButton->setToolTip(m_tapButton->text());
    m_holdButton->setToolTip(m_holdButton->text());
    m_tapButton->setChecked(!m_holdSide);
    m_holdButton->setChecked(m_holdSide);
    const QString current = m_holdSide ? binding.hold : binding.tap;
    m_clearButton->setEnabled(!current.isEmpty());
    m_finder->setCurrentId(current);
}

void KisControllerEditor::assign(const QString &id)
{
    KisGamepadManager::Binding binding = KisGamepadManager::instance()->binding(m_selected);
    (m_holdSide ? binding.hold : binding.tap) = id;
    KisGamepadManager::instance()->setBinding(m_selected, binding);
}

void KisControllerEditor::openLayoutMenu()
{
    KisGamepadManager *manager = KisGamepadManager::instance();
    const QString current = manager->currentLayoutName();

    QMenu menu(this);
    menu.setStyleSheet(KisTouch::menuStyleSheet(palette()));
    Q_FOREACH (const QString &name, manager->layoutNames()) {
        QAction *action = menu.addAction(name);
        action->setCheckable(true);
        action->setChecked(name == current);
        connect(action, &QAction::triggered, this, [=]() { manager->setCurrentLayoutName(name); });
    }
    menu.addSeparator();
    connect(menu.addAction(i18n("New layout from this one...")), &QAction::triggered, this, [=]() {
        kisTouchAskForText(m_window, i18n("New layout"), QString(), i18n("Create"), [=](const QString &name) {
            manager->setCurrentLayoutName(name);
        });
    });
    connect(menu.addAction(i18n("Use the suggested buttons")), &QAction::triggered, this, [=]() {
        kisTouchConfirm(m_window, i18n("Use the suggested buttons?"),
                        i18n("This replaces everything in the layout \"%1\".", current), i18n("Replace"), [=]() {
                            manager->setLayout(KisGamepadManager::suggestedLayout());
                        });
    });
    QAction *remove = menu.addAction(i18n("Delete \"%1\"", current));
    remove->setEnabled(manager->layoutNames().size() > 1);
    connect(remove, &QAction::triggered, this, [=]() {
        kisTouchConfirm(m_window, i18n("Delete this layout?"),
                        i18n("The buttons set in \"%1\" are lost.", current), i18n("Delete"), [=]() {
                            manager->removeLayoutByName(current);
                        });
    });
    menu.exec(m_layoutButton->mapToGlobal(QPoint(0, m_layoutButton->height())));
}

void KisControllerEditor::setTesting(bool testing)
{
    m_testing = testing;
    m_editSide->setVisible(!testing);
    m_testNote->setVisible(testing);
    updateTexts();
}
