/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisActionFinder.h"

#include <algorithm>

#include <QAbstractListModel>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisKineticScroller.h>

#include "KisMainWindow.h"
#include "KisTouchWidgets.h"

class KisActionFinder::Model : public QAbstractListModel
{
public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : shown.size();
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= shown.size()) {
            return QVariant();
        }
        const KisActionCatalog::Entry &entry = all[shown[index.row()]];
        if (role == Qt::DisplayRole) {
            return entry.text;
        } else if (role == Qt::ToolTipRole) {
            return entry.hint;
        }
        return QVariant();
    }

    const KisActionCatalog::Entry &at(int row) const { return all[shown[row]]; }

    void filter(const QString &search, const QString &category)
    {
        beginResetModel();
        shown.clear();
        QVector<QPair<int, int>> scored;
        for (int i = 0; i < all.size(); i++) {
            // Pens would drown everything else as long as nothing was typed.
            if (search.trimmed().isEmpty() && category.isEmpty() && all[i].id.startsWith("pen:")) {
                continue;
            }
            if (!category.isEmpty() && all[i].category != category) {
                continue;
            }
            const int score = KisActionCatalog::matchScore(all[i], search);
            if (score > 0) {
                scored << qMakePair(-score, i);
            }
        }
        std::stable_sort(scored.begin(), scored.end(), [](const QPair<int, int> &a, const QPair<int, int> &b) {
            return a.first < b.first;
        });
        for (const auto &item : scored) {
            shown << item.second;
        }
        endResetModel();
    }

    QVector<KisActionCatalog::Entry> all;
    QVector<int> shown;
};

class KisActionFinder::Delegate : public QStyledItemDelegate
{
public:
    Delegate(Model *model, QObject *parent)
        : QStyledItemDelegate(parent)
        , m_model(model)
    {
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        return QSize(200, qMax(KisTouch::targetSize, option.fontMetrics.height() * 2 + 12));
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const KisActionCatalog::Entry &entry = m_model->at(index.row());
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);

        const bool selected = option.state & QStyle::State_Selected;
        const QColor window = option.palette.color(QPalette::Window);
        QColor text = option.palette.color(QPalette::WindowText);
        QColor dim = KisTouch::mix(window, text, 0.65);
        if (selected || (option.state & QStyle::State_MouseOver)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(selected ? option.palette.color(QPalette::Highlight) : KisTouch::mix(window, text, 0.08));
            painter->drawRoundedRect(option.rect.adjusted(0, 1, 0, -1), 10, 10);
            if (selected) {
                text = dim = option.palette.color(QPalette::HighlightedText);
            }
        }

        QRect rect = option.rect.adjusted(10, 0, -12, 0);
        const QRect iconRect(rect.left(), rect.center().y() - 11, 22, 22);
        entry.icon.paint(painter, iconRect);
        rect.setLeft(iconRect.right() + 12);

        const QString right = entry.shortcut.isEmpty() ? entry.category : entry.shortcut.toString(QKeySequence::NativeText);
        painter->setPen(dim);
        painter->drawText(rect, Qt::AlignRight | Qt::AlignVCenter, right);
        rect.setRight(rect.right() - painter->fontMetrics().horizontalAdvance(right) - 12);

        const QString title = painter->fontMetrics().elidedText(entry.text, Qt::ElideRight, rect.width());
        if (entry.hint.isEmpty()) {
            painter->setPen(text);
            painter->drawText(rect, Qt::AlignLeft | Qt::AlignVCenter, title);
        } else {
            const int line = painter->fontMetrics().height();
            const int top = rect.center().y() - line;
            painter->setPen(text);
            painter->drawText(QRect(rect.left(), top, rect.width(), line), Qt::AlignLeft | Qt::AlignVCenter, title);
            painter->setPen(dim);
            painter->drawText(QRect(rect.left(), top + line, rect.width(), line), Qt::AlignLeft | Qt::AlignVCenter,
                              painter->fontMetrics().elidedText(entry.hint, Qt::ElideRight, rect.width()));
        }
        painter->restore();
    }

private:
    Model *m_model;
};

KisActionFinder::KisActionFinder(KisMainWindow *window, bool choosing, bool withHoldActions, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
    , m_choosing(choosing)
    , m_withHoldActions(withHoldActions)
    , m_model(new Model(this))
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(i18n("Find an action, tool, pen or workspace"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);

    // One row of categories that scrolls sideways
    QScrollArea *categoryArea = new QScrollArea(this);
    categoryArea->setFrameShape(QFrame::NoFrame);
    categoryArea->setWidgetResizable(true);
    categoryArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    categoryArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    categoryArea->setFixedHeight(46);
    categoryArea->setFocusPolicy(Qt::NoFocus);
    m_categories = new QWidget(categoryArea);
    m_categoryLayout = new QHBoxLayout(m_categories);
    m_categoryLayout->setContentsMargins(0, 0, 0, 0);
    m_categoryLayout->setSpacing(6);
    categoryArea->setWidget(m_categories);
    KisKineticScroller::createPreconfiguredScroller(categoryArea);
    m_categoryArea = categoryArea;
    layout->addWidget(categoryArea);

    m_list = new QListView(this);
    m_list->setModel(m_model);
    m_list->setItemDelegate(new Delegate(m_model, m_list));
    m_list->setUniformItemSizes(true);
    m_list->setMouseTracking(true);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setFocusPolicy(Qt::NoFocus);
    KisKineticScroller::createPreconfiguredScroller(m_list);
    layout->addWidget(m_list, 1);

    m_empty = KisTouch::note(i18n("Nothing goes by that name. Try another word for it."), this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->hide();
    layout->addWidget(m_empty, 1);

    connect(m_search, &QLineEdit::textChanged, this, &KisActionFinder::refilter);
    connect(m_search, &QLineEdit::returnPressed, this, &KisActionFinder::chooseFirst);
    connect(m_list, &QListView::clicked, this, [this](const QModelIndex &index) {
        const QString id = m_model->at(index.row()).id;
        Q_EMIT entryChosen(id);
    });

    reload();
}

KisActionFinder::~KisActionFinder()
{
}

void KisActionFinder::reload()
{
    m_model->all = KisActionCatalog::entries(m_window, m_withHoldActions, true);

    KisTouch::clearLayout(m_categoryLayout);
    QButtonGroup *group = new QButtonGroup(m_categories);
    auto addCategory = [&](const QString &text, const QString &category) {
        QToolButton *button = KisTouch::textButton(text, m_categories);
        button->setCheckable(true);
        button->setChecked(category == m_category);
        group->addButton(button);
        m_categoryLayout->addWidget(button);
        connect(button, &QToolButton::clicked, this, [this, category]() {
            m_category = category;
            refilter();
        });
    };
    const QStringList categories = KisActionCatalog::categories(m_model->all);
    if (!categories.contains(m_category)) {
        m_category.clear();
    }
    addCategory(i18nc("All categories of actions", "All"), QString());
    Q_FOREACH (const QString &category, categories) {
        addCategory(category, category);
    }
    m_categoryLayout->addStretch();
    refilter();
}

void KisActionFinder::refilter()
{
    m_model->filter(m_search->text(), m_category);
    m_list->scrollToTop();
    m_list->setVisible(m_model->rowCount() > 0);
    m_empty->setVisible(m_model->rowCount() == 0);
}

void KisActionFinder::setCurrentId(const QString &id)
{
    m_list->clearSelection();
    for (int row = 0; row < m_model->rowCount(); row++) {
        if (m_model->at(row).id == id) {
            const QModelIndex index = m_model->index(row, 0);
            m_list->setCurrentIndex(index);
            m_list->scrollTo(index, QAbstractItemView::PositionAtCenter);
            return;
        }
    }
    m_list->setCurrentIndex(QModelIndex());
}

void KisActionFinder::setWithHoldActions(bool withHoldActions)
{
    if (m_withHoldActions != withHoldActions) {
        m_withHoldActions = withHoldActions;
        reload();
    }
}

void KisActionFinder::focusSearch()
{
    m_search->setFocus();
}

void KisActionFinder::setSearchOnly()
{
    m_search->hide();
    m_categoryArea->hide();
}

void KisActionFinder::setSearch(const QString &text)
{
    m_search->setText(text);
}

void KisActionFinder::chooseFirst()
{
    if (m_model->rowCount() > 0) {
        Q_EMIT entryChosen(m_model->at(0).id);
    }
}

void KisActionFinder::open(KisMainWindow *window)
{
    choose(window, i18n("Find anything"), false, [window](const QString &id) {
        // Let the overlay go first, the action may open a dialog of its own.
        QTimer::singleShot(0, window, [window, id]() {
            KisActionCatalog::run(window, id);
        });
    });
}

void KisActionFinder::choose(KisMainWindow *window,
                             const QString &title,
                             bool withHoldActions,
                             std::function<void(const QString &)> chosen)
{
    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(20, 12, 12, 12);
    overlay->addHeader(layout, title);
    KisActionFinder *finder = new KisActionFinder(window, false, withHoldActions, overlay->panel());
    layout->addWidget(finder, 1);
    connect(finder, &KisActionFinder::entryChosen, overlay, [=](const QString &id) {
        overlay->closeOverlay();
        chosen(id);
    });
    overlay->openCentered(QSize(720, 640));
    finder->focusSearch();
}
