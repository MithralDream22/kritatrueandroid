/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPenLibrary.h"

#include <cmath>

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisKineticScroller.h>
#include <KisResourceModel.h>
#include <KisTagFilterResourceProxyModel.h>
#include <KisTagModel.h>
#include <KoResource.h>
#include <kis_icon_utils.h>

#include "KisMainWindow.h"
#include "KisPenStore.h"
#include "KisPenTray.h"
#include "KisTouchWidgets.h"

class KisPenLibrary::Delegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    static QString nameOf(const QModelIndex &index)
    {
        return index.data(Qt::UserRole + KisAbstractResourceModel::Name).toString();
    }

    static QRect starRect(const QRect &cell)
    {
        return QRect(cell.right() - 44, cell.top(), 44, 44);
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(124, 128);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QColor window = option.palette.color(QPalette::Window);
        const QColor text = option.palette.color(QPalette::WindowText);
        const QRectF cell = QRectF(option.rect).adjusted(3, 3, -3, -3);
        painter->setPen(Qt::NoPen);
        painter->setBrush(KisTouch::mix(window, text, option.state & QStyle::State_MouseOver ? 0.16 : 0.08));
        painter->drawRoundedRect(cell, 12, 12);

        const QImage image = index.data(Qt::UserRole + KisAbstractResourceModel::Thumbnail).value<QImage>();
        const QRectF imageRect(cell.center().x() - 37, cell.top() + 8, 74, 74);
        QPainterPath clip;
        clip.addRoundedRect(imageRect, 8, 8);
        painter->save();
        painter->setClipPath(clip);
        painter->fillRect(imageRect, Qt::white);
        painter->drawImage(imageRect, image);
        painter->restore();

        const QString name = nameOf(index);
        QFont small = option.font;
        small.setPointSizeF(option.font.pointSizeF() * 0.85);
        painter->setFont(small);
        painter->setPen(text);
        const QRectF nameRect(cell.left() + 6, imageRect.bottom() + 2, cell.width() - 12, cell.bottom() - imageRect.bottom() - 4);
        painter->drawText(nameRect, Qt::AlignCenter | Qt::TextWordWrap, KisPenStore::displayName(name));

        // The star, on a disc so it can be seen on every picture
        const bool mine = KisPenStore::instance()->pens().contains(name);
        const QPointF center(cell.right() - 15, cell.top() + 15);
        painter->setPen(Qt::NoPen);
        painter->setBrush(mine ? option.palette.color(QPalette::Highlight) : KisTouch::mix(window, text, 0.25));
        painter->drawEllipse(center, 12, 12);
        QPolygonF star;
        for (int i = 0; i < 10; i++) {
            const qreal radius = i % 2 ? 3.2 : 7.5;
            const qreal angle = M_PI * i / 5.0 - M_PI / 2.0;
            star << center + QPointF(radius * std::cos(angle), radius * std::sin(angle));
        }
        painter->setBrush(mine ? option.palette.color(QPalette::HighlightedText) : window);
        painter->drawPolygon(star);
        painter->restore();
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *, const QStyleOptionViewItem &option, const QModelIndex &index) override
    {
        if (event->type() == QEvent::MouseButtonRelease) {
            m_starHit = starRect(option.rect).contains(static_cast<QMouseEvent *>(event)->pos());
            if (m_starHit) {
                KisPenStore *store = KisPenStore::instance();
                const QString name = nameOf(index);
                store->pens().contains(name) ? store->removePen(name) : store->addPen(name);
            }
        }
        return false;
    }

    bool starWasHit() const { return m_starHit; }

private:
    bool m_starHit {false};
};

KisPenLibrary::KisPenLibrary(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_model(new KisTagFilterResourceProxyModel(ResourceType::PaintOpPresets, this))
{
    Q_UNUSED(window);
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 8, 0);
    layout->setSpacing(8);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(i18n("Find a pen"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, m_model, &KisTagFilterResourceProxyModel::setSearchText);
    layout->addWidget(m_search);

    QScrollArea *tagArea = new QScrollArea(this);
    tagArea->setFrameShape(QFrame::NoFrame);
    tagArea->setWidgetResizable(true);
    tagArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tagArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tagArea->setFixedHeight(46);
    QWidget *tags = new QWidget(tagArea);
    QHBoxLayout *tagLayout = new QHBoxLayout(tags);
    tagLayout->setContentsMargins(0, 0, 0, 0);
    tagLayout->setSpacing(6);
    QButtonGroup *group = new QButtonGroup(tags);
    KisTagModel *tagModel = new KisTagModel(ResourceType::PaintOpPresets, this);
    for (int row = 0; row < tagModel->rowCount(); row++) {
        const QModelIndex index = tagModel->index(row, 0);
        const KisTagSP tag = tagModel->tagForIndex(index);
        const int id = tagModel->data(index, Qt::UserRole + KisAllTagsModel::Id).toInt();
        if (!tag) {
            continue;
        }
        QToolButton *button = KisTouch::textButton(tag->name(), tags);
        button->setCheckable(true);
        button->setChecked(id == KisAllTagsModel::All);
        group->addButton(button);
        tagLayout->addWidget(button);
        connect(button, &QToolButton::clicked, m_model, [this, tag]() { m_model->setTagFilter(tag); });
    }
    tagLayout->addStretch();
    tagArea->setWidget(tags);
    KisKineticScroller::createPreconfiguredScroller(tagArea);
    layout->addWidget(tagArea);

    m_list = new QListView(this);
    Delegate *delegate = new Delegate(m_list);
    m_list->setModel(m_model);
    m_list->setItemDelegate(delegate);
    m_list->setViewMode(QListView::IconMode);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setUniformItemSizes(true);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setMouseTracking(true);
    KisKineticScroller::createPreconfiguredScroller(m_list);
    connect(m_list, &QListView::clicked, this, [this, delegate](const QModelIndex &index) {
        if (!delegate->starWasHit()) {
            Q_EMIT penChosen(Delegate::nameOf(index));
        }
    });
    connect(KisPenStore::instance(), &KisPenStore::sigChanged, m_list->viewport(), QOverload<>::of(&QWidget::update));
    layout->addWidget(m_list, 1);
    layout->addWidget(KisTouch::note(i18n("Touch a pen to draw with it. The star puts it among your own pens."), this));
}

void KisPenLibrary::open(KisMainWindow *window)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(20, 12, 12, 12);
    overlay->addHeader(layout, i18n("All pens"));
    KisPenLibrary *library = new KisPenLibrary(window, overlay->panel());
    layout->addWidget(library, 1);
    connect(library, &KisPenLibrary::penChosen, overlay, [=](const QString &name) {
        overlay->closeOverlay();
        KisPenTray::selectPen(window, name);
    });
    overlay->openCentered(QSize(900, 720));
}
