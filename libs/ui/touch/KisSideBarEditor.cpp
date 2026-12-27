/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisSideBarEditor.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPropertyAnimation>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <klocalizedstring.h>

#include <kis_icon_utils.h>

#include "KisMainWindow.h"
#include "KisTouchInterface.h"
#include "KisTouchSideBars.h"
#include "KisTouchWidgets.h"

namespace
{
const int cardHeight = 46;
const int cardGap = 8;
const int handleWidth = 48;
const int headerHeight = 38;
}

/// One panel: its icon, its name and a handle.
class KisSideBarEditor::Card : public QWidget
{
public:
    Card(const QString &id, const KisTouchSideBars::Panel &panel, QWidget *parent)
        : QWidget(parent)
        , id(id)
        , name(panel.name)
        , m_icon(KisIconUtils::loadIcon(panel.icon.isEmpty() ? QStringLiteral("touch-panel") : panel.icon))
        , m_animation(new QPropertyAnimation(this, "pos", this))
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAccessibleName(name);
        m_animation->setDuration(110);
    }

    void place(const QRect &geometry, bool animated)
    {
        resize(geometry.size());
        if (animated && isVisible() && pos() != geometry.topLeft()) {
            m_animation->stop();
            m_animation->setStartValue(pos());
            m_animation->setEndValue(geometry.topLeft());
            m_animation->start();
        } else {
            m_animation->stop();
            move(geometry.topLeft());
        }
        show();
    }

    void setLifted(bool lifted)
    {
        m_animation->stop();
        m_lifted = lifted;
        update();
    }

    const QString id;
    const QString name;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor window = palette().color(QPalette::Window);
        const QColor text = palette().color(m_lifted ? QPalette::HighlightedText : QPalette::WindowText);
        painter.setPen(m_lifted ? palette().color(QPalette::Highlight).lighter(130) : KisTouch::mix(window, text, 0.38));
        painter.setBrush(m_lifted ? palette().color(QPalette::Highlight) : KisTouch::mix(window, text, 0.17));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);

        m_icon.paint(&painter, QRect(12, height() / 2 - 11, 22, 22));
        painter.setPen(text);
        const QRect nameRect = rect().adjusted(44, 0, -handleWidth, 0);
        painter.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(name, Qt::ElideRight, nameRect.width()));
        painter.setPen(Qt::NoPen);
        painter.setBrush(text);
        for (int row = -1; row <= 1; row++) {
            for (int side : {-1, 1}) {
                painter.drawEllipse(QPointF(width() - handleWidth / 2.0 + side * 4, height() / 2.0 + row * 7), 2, 2);
            }
        }
    }

private:
    QIcon m_icon;
    QPropertyAnimation *m_animation;
    bool m_lifted {false};
};

/// The framed area of one list, so that it is clear where a panel can be dropped.
class KisSideBarEditor::Column : public QWidget
{
public:
    Column(const QString &title, bool isBar, QWidget *parent)
        : QWidget(parent)
        , area(new QScrollArea(this))
        , content(new QWidget(area))
        , m_title(title)
        , m_isBar(isBar)
    {
        area->setFrameShape(QFrame::NoFrame);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        area->setFocusPolicy(Qt::NoFocus);
        area->setWidget(content);
        area->viewport()->setAutoFillBackground(false);
        content->setAutoFillBackground(false);
    }

    void setDetail(const QString &detail)
    {
        m_detail = detail;
        update();
    }

    void setTargeted(bool targeted)
    {
        if (m_targeted != targeted) {
            m_targeted = targeted;
            update();
        }
    }

    QScrollArea *area;
    QWidget *content;
    /// Where the dragged panel would go, in the content's coordinates.
    QRect gap;

    /// Also needed before the first show, when no resize event has come yet.
    void placeArea()
    {
        area->setGeometry(rect().adjusted(10, headerHeight + 10, -6, -4));
    }

protected:
    void resizeEvent(QResizeEvent *) override { placeArea(); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor window = palette().color(QPalette::Window);
        const QColor text = palette().color(QPalette::WindowText);
        const QColor accent = palette().color(QPalette::Highlight);
        QColor fill = m_isBar ? KisTouch::mix(window, Qt::black, 0.45) : KisTouch::mix(window, text, 0.03);
        if (m_targeted) {
            fill = KisTouch::mix(fill, accent, 0.16);
        }
        QPen frame(m_targeted ? accent : KisTouch::mix(window, text, m_isBar ? 0.5 : 0.4), 2);
        if (!m_isBar) {
            frame.setStyle(Qt::DashLine);
        }
        const QRectF outline = QRectF(rect()).adjusted(1, 1, -1, -1);
        painter.setPen(frame);
        painter.setBrush(fill);
        painter.drawRoundedRect(outline, 14, 14);

        const QRect header(2, 2, width() - 4, headerHeight);
        painter.save();
        painter.setClipRect(header);
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_isBar ? accent : KisTouch::mix(window, text, 0.13));
        painter.drawRoundedRect(QRectF(header).adjusted(0, 0, 0, 20), 12, 12);
        painter.restore();
        const QRect inner = header.adjusted(12, 0, -12, 0);
        painter.setPen(m_isBar ? palette().color(QPalette::HighlightedText) : text);
        painter.drawText(inner, Qt::AlignRight | Qt::AlignVCenter, m_detail);
        const int titleWidth = inner.width() - painter.fontMetrics().horizontalAdvance(m_detail) - 10;
        QFont bold = font();
        bold.setBold(true);
        painter.setFont(bold);
        painter.drawText(inner, Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(m_title, Qt::ElideRight, titleWidth));

        if (!gap.isNull()) {
            const QRect shown = gap.translated(content->mapTo(this, QPoint()));
            painter.setClipRect(area->geometry());
            QColor inside = accent;
            inside.setAlpha(50);
            painter.setPen(QPen(accent, 2, Qt::DashLine));
            painter.setBrush(inside);
            painter.drawRoundedRect(QRectF(shown).adjusted(1, 1, -1, -1), 10, 10);
        }
    }

private:
    QString m_title;
    QString m_detail;
    bool m_isBar;
    bool m_targeted {false};
};

KisSideBarEditor::KisSideBarEditor(KisTouchSideBars *bars, bool leftHanded, QWidget *parent)
    : QWidget(parent)
    , m_bars(bars)
    , m_leftHanded(leftHanded)
    , m_holdTimer(new QTimer(this))
    , m_scrollTimer(new QTimer(this))
{
    m_items[0] = bars->items(KisTouchSideBars::First);
    m_items[1] = bars->items(KisTouchSideBars::Second);
    const QString left = i18n("Left bar");
    const QString right = i18n("Right bar");
    m_columns[0] = new Column(leftHanded ? right : left, true, this);
    m_columns[1] = new Column(leftHanded ? left : right, true, this);
    m_columns[2] = new Column(i18n("Not in a bar"), false, this);
    for (Column *column : m_columns) {
        // All pressing and moving is done here, a panel changes its parent in the middle of it
        column->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    Q_FOREACH (const KisTouchSideBars::Panel &panel, bars->allPanels()) {
        m_cards[panel.id] = new Card(panel.id, panel, m_columns[2]->content);
    }

    // Holding a panel down picks it up, too
    m_holdTimer->setSingleShot(true);
    m_holdTimer->setInterval(350);
    connect(m_holdTimer, &QTimer::timeout, this, &KisSideBarEditor::startDrag);
    // A list scrolls while a panel is held near its end
    m_scrollTimer->setInterval(16);
    connect(m_scrollTimer, &QTimer::timeout, this, [this]() {
        if (!m_dragged || m_target.column < 0) {
            return;
        }
        QScrollArea *area = m_columns[m_target.column]->area;
        const int y = area->mapFrom(this, m_lastPos).y();
        const int edge = 44;
        const int step = y < edge ? -(edge - y) / 5 - 1 : y > area->height() - edge ? (y - area->height() + edge) / 5 + 1 : 0;
        const int before = area->verticalScrollBar()->value();
        area->verticalScrollBar()->setValue(before + qBound(-12, step, 12));
        if (area->verticalScrollBar()->value() != before) {
            moveDrag(m_lastPos);
            m_columns[m_target.column < 0 ? 2 : m_target.column]->update();
        }
    });
}

void KisSideBarEditor::setHintLabel(QLabel *label)
{
    m_hint = label;
    updateHint();
}

void KisSideBarEditor::updateHint()
{
    if (!m_hint) {
        return;
    }
    if (!m_dragged) {
        m_hint->setText(i18n("Drag a panel to another bar, or up and down to change the order."));
    } else if (m_dragged->id == QLatin1String("menu") && m_target.column == -1) {
        m_hint->setText(i18n("The menu has to stay in one of the bars."));
    } else {
        m_hint->setText(m_target.column < 0 ? i18n("Let go to leave %1 where it was.", m_dragged->name)
                            : m_target.column == 2 ? i18n("Let go to take %1 out of the bars.", m_dragged->name)
                                                   : i18n("Let go to put %1 here.", m_dragged->name));
    }
}

void KisSideBarEditor::useDefaults()
{
    m_items[0] = m_bars->defaultItems(KisTouchSideBars::First);
    m_items[1] = m_bars->defaultItems(KisTouchSideBars::Second);
    m_bars->setItems(m_items[0], m_items[1]);
    arrange();
}

QStringList KisSideBarEditor::itemsOf(int column) const
{
    if (column < 2) {
        QStringList known;
        Q_FOREACH (const QString &id, m_items[column]) {
            if (m_cards.contains(id)) {
                known << id;
            }
        }
        return known;
    }
    QStringList others;
    Q_FOREACH (const KisTouchSideBars::Panel &panel, m_bars->allPanels()) {
        if (!m_items[0].contains(panel.id) && !m_items[1].contains(panel.id) && m_cards.contains(panel.id)) {
            others << panel.id;
        }
    }
    return others;
}

bool KisSideBarEditor::isUpright() const
{
    return width() < 760;
}

void KisSideBarEditor::arrange()
{
    const int first = m_leftHanded ? 1 : 0;
    const int spacing = 12;
    if (isUpright()) {
        // The bars side by side, the panels that aren't in a bar below them
        const int half = (width() - spacing) / 2;
        const int most = qMax(itemsOf(0).size(), itemsOf(1).size()) + 1;
        const int wanted = headerHeight + 20 + most * (cardHeight + cardGap);
        const int upper = qBound(height() / 3, wanted, height() * 3 / 5);
        m_columns[first]->setGeometry(0, 0, half, upper);
        m_columns[1 - first]->setGeometry(width() - half, 0, half, upper);
        m_columns[2]->setGeometry(0, upper + spacing, width(), height() - upper - spacing);
    } else {
        const int third = (width() - 2 * spacing) / 3;
        m_columns[first]->setGeometry(0, 0, third, height());
        m_columns[2]->setGeometry(third + spacing, 0, width() - 2 * (third + spacing), height());
        m_columns[1 - first]->setGeometry(width() - third, 0, third, height());
    }
    for (int column = 0; column < 3; column++) {
        m_columns[column]->placeArea();
        arrangeCards(column, false);
    }
}

void KisSideBarEditor::arrangeCards(int column, bool animated)
{
    Column *list = m_columns[column];
    QStringList items = itemsOf(column);
    m_columns[column]->setDetail(column == 2 ? i18n("Drag into a bar") : i18np("%1 panel", "%1 panels", items.size()));
    list->gap = QRect();
    if (m_dragged) {
        items.removeAll(m_dragged->id);
        if (m_target.column == column) {
            items.insert(qMin(m_target.index, items.size()), QString());
        }
    }
    const int perRow = column == 2 && isUpright() ? 2 : 1;
    const int space = list->area->width() - 10;
    const int cardWidth = (space - (perRow - 1) * cardGap) / perRow;
    for (int i = 0; i < items.size(); i++) {
        const QRect place((i % perRow) * (cardWidth + cardGap), (i / perRow) * (cardHeight + cardGap), cardWidth, cardHeight);
        if (items[i].isEmpty()) {
            list->gap = place;
            continue;
        }
        Card *card = m_cards[items[i]];
        const bool stays = card->parentWidget() == list->content;
        if (!stays) {
            card->setParent(list->content);
        }
        card->place(place, animated && stays);
    }
    const int rows = (items.size() + perRow - 1) / perRow;
    // Fills the area at least, so that touching below the last panel scrolls, too
    list->content->resize(list->area->width(), qMax(rows * (cardHeight + cardGap), list->area->height()));
    list->setTargeted(m_dragged && m_target.column == column);
    list->update();
}

KisSideBarEditor::Target KisSideBarEditor::targetAt(const QPoint &pos) const
{
    Target target;
    for (int column = 0; column < 3; column++) {
        if (!m_columns[column]->geometry().contains(pos)) {
            continue;
        }
        if (column == 2 && m_dragged && m_dragged->id == QLatin1String("menu")) {
            return target; // nothing else opens the menu
        }
        target.column = column;
        QStringList items = itemsOf(column);
        if (m_dragged) {
            items.removeAll(m_dragged->id);
        }
        if (column == 2) {
            // This list has an order of its own
            const auto panels = m_bars->allPanels();
            for (const KisTouchSideBars::Panel &panel : panels) {
                if (m_dragged && panel.id == m_dragged->id) {
                    break;
                }
                target.index += items.contains(panel.id);
            }
            return target;
        }
        const int y = m_columns[column]->content->mapFrom(this, pos).y();
        target.index = qBound(0, y / (cardHeight + cardGap), items.size());
        return target;
    }
    return target;
}

KisSideBarEditor::Card *KisSideBarEditor::cardAt(const QPoint &pos) const
{
    for (int column = 0; column < 3; column++) {
        if (!m_columns[column]->geometry().contains(pos)
            || !m_columns[column]->area->geometry().contains(m_columns[column]->mapFrom(this, pos))) {
            continue;
        }
        const QPoint inside = m_columns[column]->content->mapFrom(this, pos);
        Q_FOREACH (const QString &id, itemsOf(column)) {
            if (m_cards[id]->geometry().contains(inside)) {
                return m_cards[id];
            }
        }
    }
    return nullptr;
}

void KisSideBarEditor::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    if (event->button() != Qt::LeftButton || m_dragged) {
        return;
    }
    m_pressPos = m_lastPos = event->pos();
    m_scrolling = false;
    m_pressedColumn = -1;
    for (int column = 0; column < 3; column++) {
        if (m_columns[column]->geometry().contains(m_pressPos)) {
            m_pressedColumn = column;
        }
    }
    m_pressed = cardAt(m_pressPos);
    if (!m_pressed) {
        return;
    }
    if (m_pressed->mapFrom(this, m_pressPos).x() > m_pressed->width() - handleWidth) {
        startDrag();
    } else {
        m_holdTimer->start();
    }
}

void KisSideBarEditor::mouseMoveEvent(QMouseEvent *event)
{
    event->accept();
    if (!(event->buttons() & Qt::LeftButton)) {
        return;
    }
    if (m_dragged) {
        moveDrag(event->pos());
        return;
    }
    const QPoint way = event->pos() - m_pressPos;
    if (!m_scrolling && way.manhattanLength() > 12) {
        m_holdTimer->stop();
        if (m_pressed && qAbs(way.x()) > qAbs(way.y())) {
            startDrag();
            moveDrag(event->pos());
            return;
        }
        m_scrolling = true;
    }
    if (m_scrolling && m_pressedColumn >= 0) {
        QScrollBar *bar = m_columns[m_pressedColumn]->area->verticalScrollBar();
        bar->setValue(bar->value() - (event->pos().y() - m_lastPos.y()));
    }
    m_lastPos = event->pos();
}

void KisSideBarEditor::wheelEvent(QWheelEvent *event)
{
    event->accept();
    for (Column *column : m_columns) {
        if (column->geometry().contains(event->position().toPoint())) {
            QScrollBar *bar = column->area->verticalScrollBar();
            bar->setValue(bar->value() - event->angleDelta().y());
        }
    }
}

void KisSideBarEditor::mouseReleaseEvent(QMouseEvent *event)
{
    event->accept();
    m_holdTimer->stop();
    m_pressed = nullptr;
    if (m_dragged) {
        endDrag(true);
    }
}

void KisSideBarEditor::hideEvent(QHideEvent *event)
{
    m_holdTimer->stop();
    if (m_dragged) {
        endDrag(false);
    }
    QWidget::hideEvent(event);
}

void KisSideBarEditor::startDrag()
{
    if (!m_pressed || m_dragged) {
        return;
    }
    Card *card = m_pressed;
    m_grabOffset = card->mapFrom(this, m_pressPos);
    m_dragged = card;
    m_target.index = -1; // whatever comes is new
    card->setLifted(true);
    card->setParent(this);
    card->show();
    card->raise();
    moveDrag(m_lastPos);
    m_scrollTimer->start();
}

void KisSideBarEditor::moveDrag(const QPoint &pos)
{
    m_lastPos = pos;
    QPoint corner = pos - m_grabOffset - QPoint(0, 6); // a bit up, a finger hides much
    corner.setX(qBound(0, corner.x(), width() - m_dragged->width()));
    corner.setY(qBound(0, corner.y(), height() - m_dragged->height()));
    m_dragged->move(corner);
    const Target target = targetAt(pos);
    if (target != m_target) {
        m_target = target;
        for (int column = 0; column < 3; column++) {
            arrangeCards(column, true);
        }
        updateHint();
    }
}

void KisSideBarEditor::endDrag(bool drop)
{
    m_scrollTimer->stop();
    const QString id = m_dragged->id;
    m_dragged->setLifted(false);
    m_dragged = nullptr;
    if (drop && m_target.column >= 0) {
        const QStringList before[2] = {m_items[0], m_items[1]};
        for (QStringList &items : m_items) {
            items.removeAll(id);
        }
        if (m_target.column < 2) {
            QStringList &items = m_items[m_target.column];
            items.insert(qMin(m_target.index, items.size()), id);
        }
        if (before[0] != m_items[0] || before[1] != m_items[1]) {
            m_bars->setItems(m_items[0], m_items[1]);
        }
    }
    m_target = Target();
    for (int column = 0; column < 3; column++) {
        arrangeCards(column, true);
    }
    updateHint();
}

void KisSideBarEditor::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_dragged && event->oldSize().width() != event->size().width()) {
        endDrag(false); // the tablet was turned
    }
    arrange();
}

void KisSideBarEditor::open(KisMainWindow *window, KisTouchSideBars *bars)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(14, 8, 14, 14);
    layout->setSpacing(8);
    KisSideBarEditor *editor = new KisSideBarEditor(bars, window->touchInterface()->leftHanded(), overlay->panel());

    QHBoxLayout *header = new QHBoxLayout;
    header->setSpacing(8);
    QVBoxLayout *titles = new QVBoxLayout;
    titles->setSpacing(0);
    titles->addWidget(KisTouch::heading(i18n("Panels in the side bars"), overlay->panel()));
    QLabel *hint = KisTouch::note(QString(), overlay->panel());
    hint->setToolTip(i18n("A saved workspace remembers this."));
    titles->addWidget(hint);
    hint->ensurePolished();
    hint->setFixedHeight(2 * hint->fontMetrics().lineSpacing() + 2); // the lists must not move while dragging
    editor->setHintLabel(hint);
    header->addLayout(titles, 1);
    QToolButton *reset = KisTouch::textButton(i18n("Usual panels"), overlay->panel());
    reset->setToolTip(i18n("Back to the usual panels"));
    connect(reset, &QToolButton::clicked, editor, &KisSideBarEditor::useDefaults);
    header->addWidget(reset);
    QToolButton *done = KisTouch::textButton(i18n("Done"), overlay->panel(), true);
    connect(done, &QToolButton::clicked, overlay, &KisTouchOverlay::closeOverlay);
    header->addWidget(done);
    layout->addLayout(header);
    layout->addWidget(editor, 1);
    overlay->openCentered();
}
