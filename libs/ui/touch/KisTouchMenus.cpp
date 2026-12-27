/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisTouchMenus.h"

#include <functional>
#include <memory>

#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <klocalizedstring.h>

#include <kis_icon_utils.h>

#include "KisMainWindow.h"
#include "KisTouchWidgets.h"
#include "kis_categorized_list_model.h"
#include "kis_color_label_selector_widget.h"

namespace
{
const char switchProperty[] = "touchSwitch";
int s_activeWindows = 0;

QString plainText(const QString &text)
{
    QString result = text.section(QLatin1Char('\t'), 0, 0);
    result.replace(QLatin1String("&&"), QString(QChar(1)));
    result.remove(QLatin1Char('&'));
    return result.replace(QChar(1), QLatin1Char('&')).trimmed();
}

struct ListEntry {
    int row;
    QString text;
    QIcon icon;
    bool header;
    bool enabled;
    QVariant favorite; ///< if this list lets its entries be marked
};

/// Frequent actions stand side by side at the top of a menu.
struct QuickAction {
    const char *id;
    KLocalizedString text;
    const char *icon;
};

const QVector<QuickAction> &quickActions()
{
    static const QVector<QuickAction> actions {
        {"duplicatelayer", ki18nc("Short, on a button", "Duplicate"), "touch-duplicate"},
        {"cut_layer_clipboard", ki18nc("Short, on a button", "Cut"), "touch-cut"},
        {"copy_layer_clipboard", ki18nc("Short, on a button", "Copy"), "touch-copy"},
        {"paste_layer_from_clipboard", ki18nc("Short, on a button", "Paste"), "touch-paste"},
        {"merge_layer", ki18nc("Short, on a button", "Merge"), "touch-merge"},
        {"remove_layer", ki18nc("Short, on a button", "Delete"), "touch-trash"},
        {"edit_cut", ki18nc("Short, on a button", "Cut"), "touch-cut"},
        {"edit_copy", ki18nc("Short, on a button", "Copy"), "touch-copy"},
        {"edit_paste", ki18nc("Short, on a button", "Paste"), "touch-paste"},
    };
    return actions;
}

/// Darkens the main window behind a menu.
class Dim : public QWidget
{
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter(this).fillRect(rect(), QColor(0, 0, 0, 110));
    }
};

/**
 * Covers a menu with rows for its actions. The menu itself stays in charge of
 * being open, so whoever waits for it notices nothing.
 */
class MenuSheet : public QFrame
{
public:
    MenuSheet(QMenu *menu, const QRect &area)
        : QFrame(menu)
        , m_menu(menu)
        , m_area(area)
        , m_origin(menu->pos())
        , m_upright(area.width() < area.height())
    {
        setObjectName("touchPanel");
        setAttribute(Qt::WA_StyledBackground);
        setStyleSheet(KisTouch::styleSheet(qApp->palette()));
        menu->installEventFilter(this);
        QVBoxLayout *layout = new QVBoxLayout(this);
        layout->setContentsMargins(10, 10, 10, 10);
        layout->setSpacing(8);
        m_header = new QWidget(this);
        QHBoxLayout *header = new QHBoxLayout(m_header);
        header->setContentsMargins(0, 0, 0, 0);
        header->setSpacing(4);
        m_back = KisTouch::iconButton("touch-left", i18n("Back"), m_header);
        connect(m_back, &QToolButton::clicked, this, [this]() {
            m_path.removeLast();
            rebuild();
        });
        header->addWidget(m_back);
        header->addSpacing(4);
        m_title = KisTouch::heading(QString(), m_header);
        m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        header->addWidget(m_title, 1);
        QToolButton *close = KisTouch::iconButton("touch-close", i18n("Close"), m_header);
        connect(close, &QToolButton::clicked, menu, &QMenu::close);
        header->addWidget(close);
        layout->addWidget(m_header);
        layout->addWidget(KisTouch::scrollArea(this, &m_rows), 1);
        m_rows->setSpacing(8);
        m_path << menu;
        rebuild();
    }

    ~MenuSheet() override { giveBack(); }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_menu) {
            if (event->type() == QEvent::Paint) {
                return true; // only the rows are seen
            }
            if (event->type() == QEvent::Hide) {
                giveBack();
                deleteLater();
            }
            if (event->type() == QEvent::Resize) {
                resize(m_menu->size());
            }
        }
        return QFrame::eventFilter(watched, event);
    }

protected:
    // What isn't meant for a row must not reach the menu below
    void mousePressEvent(QMouseEvent *event) override { event->accept(); }
    void mouseMoveEvent(QMouseEvent *event) override { event->accept(); }
    void mouseReleaseEvent(QMouseEvent *event) override { event->accept(); }

private:
    void rebuild()
    {
        giveBack();
        KisTouch::clearLayout(m_rows);
        QMenu *current = m_path.last();
        if (!current) {
            m_menu->close();
            return;
        }
        const bool atTop = current == m_menu;
        if (!atTop) {
            Q_EMIT current->aboutToShow(); // some fill themselves only now
        }

        QString title = atTop ? m_menu->property("touchTitle").toString() : QString();
        if (title.isEmpty()) {
            title = plainText(current->menuAction()->text());
        }
        QList<QAction *> actions = current->actions();
        if (title.isEmpty() && !actions.isEmpty() && actions.first()->isSeparator()) {
            title = plainText(actions.first()->text());
            actions.removeFirst();
        }
        m_title->setText(title);
        m_header->setVisible(!title.isEmpty() || !atTop);
        m_back->setVisible(!atTop);

        QWidget *page = m_rows->parentWidget();
        if (atTop) {
            addQuickActions(&actions, page);
        }
        KisTouchGroup *group = nullptr;
        int widest = title.isEmpty() ? 0 : m_title->fontMetrics().horizontalAdvance(title) + 130;
        Q_FOREACH (QAction *action, actions) {
            if (!action || !action->isVisible()) {
                continue;
            }
            if (action->isSeparator()) {
                group = nullptr;
                const QString section = plainText(action->text());
                if (!section.isEmpty()) {
                    m_rows->addWidget(KisTouch::heading(section, page));
                }
                continue;
            }
            if (!group) {
                group = new KisTouchGroup(page);
                m_rows->addWidget(group);
            }
            if (QWidgetAction *widgetAction = qobject_cast<QWidgetAction *>(action)) {
                if (QWidget *widget = widgetAction->defaultWidget()) {
                    borrow(widget, group);
                    widest = qMax(widest, widget->sizeHint().width() + 48);
                    continue;
                }
            }
            const QString text = plainText(action->text());
            KisTouchRow *row = new KisTouchRow(text, group);
            row->setEnabled(action->isEnabled());
            row->setIcon(action->icon());
            row->setToolTip(action->toolTip());
            const bool oneOfMany = action->actionGroup() && action->actionGroup()->isExclusive();
            if (action->menu()) {
                row->setEnding(KisTouchRow::Arrow);
            } else if (action->isCheckable()) {
                row->setCheckable(true);
                row->setChecked(action->isChecked());
                row->setEnding(oneOfMany || action->property("touchChoice").toBool() ? KisTouchRow::NoEnding : KisTouchRow::Switch);
            }
            widest = qMax(widest, row->fontMetrics().horizontalAdvance(text) + 130);
            QPointer<QAction> target(action);
            connect(row, &QAbstractButton::clicked, this, [this, target]() {
                if (target) {
                    activate(target);
                }
            });
            group->addWidget(row);
        }
        m_rows->addStretch();
        // A menu keeps the size it had when one of its submenus is shown
        m_width = qMax(m_width, widest);
        place();
        if (QScrollArea *area = findChild<QScrollArea *>()) {
            area->verticalScrollBar()->setValue(0);
        }
    }

    void addQuickActions(QList<QAction *> *actions, QWidget *page)
    {
        QList<QWidget *> tiles;
        for (const QuickAction &quick : quickActions()) {
            Q_FOREACH (QAction *action, *actions) {
                if (!action || !action->isVisible() || action->objectName() != QLatin1String(quick.id)) {
                    continue;
                }
                actions->removeOne(action);
                KisTouchTile *tile = new KisTouchTile(KisIconUtils::loadIcon(QLatin1String(quick.icon)), quick.text.toString(), page);
                tile->setToolTip(plainText(action->text()));
                tile->setEnabled(action->isEnabled());
                tile->setFixedHeight(62);
                QPointer<QAction> target(action);
                connect(tile, &QAbstractButton::clicked, this, [this, target]() {
                    if (target) {
                        activate(target);
                    }
                });
                tiles << tile;
                break;
            }
        }
        if (tiles.isEmpty()) {
            return;
        }
        QHBoxLayout *line = new QHBoxLayout;
        line->setSpacing(5);
        Q_FOREACH (QWidget *tile, tiles) {
            line->addWidget(tile, 1);
        }
        m_rows->addLayout(line);
        m_width = qMax(m_width, tiles.size() * 66 + 24);
    }

    void activate(QAction *action)
    {
        if (action->menu()) {
            m_path << action->menu();
            rebuild();
            return;
        }
        // The menu does the rest as if a key had been pressed: it closes, runs the
        // action and tells whoever opened it. For that it has to have the action itself.
        m_menu->setUpdatesEnabled(false);
        QPointer<QMenu> menu(m_menu);
        QPointer<QAction> target(action);
        const bool added = !m_menu->actions().contains(action);
        if (added) {
            m_menu->addAction(action);
        }
        m_menu->setActiveAction(action);
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(m_menu, &press);
        if (menu) {
            if (added && target) {
                menu->removeAction(target);
            }
            menu->setUpdatesEnabled(true);
        }
    }

    /// Controls inside of a menu move to the sheet for as long as it is there.
    void borrow(QWidget *widget, KisTouchGroup *group)
    {
        Borrowed borrowed;
        borrowed.widget = widget;
        borrowed.parent = widget->parentWidget();
        borrowed.minimumHeight = widget->minimumHeight();
        QWidget *frame = new QWidget(group);
        QHBoxLayout *layout = new QHBoxLayout(frame);
        layout->setContentsMargins(10, 6, 10, 6);
        layout->addWidget(widget);
        widget->show();
        KisTouch::setFingerSized(frame, true, true, 40);
        Q_FOREACH (KisColorLabelSelectorWidget *labels, frame->findChildren<KisColorLabelSelectorWidget *>()) {
            borrowed.labels = labels;
            borrowed.labelSize = labels->buttonSize();
            labels->setButtonSize(qBound(borrowed.labelSize, 34, 40));
        }
        m_borrowed << borrowed;
        group->addWidget(frame);
    }

    void giveBack()
    {
        Q_FOREACH (const Borrowed &borrowed, m_borrowed) {
            if (!borrowed.widget) {
                continue;
            }
            if (borrowed.labels) {
                borrowed.labels->setButtonSize(borrowed.labelSize);
            }
            KisTouch::setFingerSized(borrowed.widget, false, true);
            borrowed.widget->setMinimumHeight(borrowed.minimumHeight);
            borrowed.widget->setParent(borrowed.parent ? borrowed.parent.data() : m_menu.data());
        }
        m_borrowed.clear();
    }

    void place()
    {
        const int margin = 12;
        m_rows->activate();
        const int content = m_rows->sizeHint().height() + (m_header->isHidden() ? 0 : 56) + 22;
        QRect geometry;
        if (m_upright) {
            const int height = qMin(qMax(content, m_height), m_area.height() * 4 / 5);
            geometry = QRect(m_area.left(), m_area.bottom() - height + 1, m_area.width(), height);
        } else {
            const int width = qBound(250, m_width, qMin(440, m_area.width() - 2 * margin));
            const int height = qMin(content, m_area.height() - 2 * margin);
            geometry = QRect(m_origin, QSize(width, height));
            geometry.moveLeft(qBound(m_area.left() + margin, geometry.left(), m_area.right() - margin - width + 1));
            geometry.moveTop(qBound(m_area.top() + margin, geometry.top(), m_area.bottom() - margin - height + 1));
        }
        m_height = geometry.height();
        m_menu->setMinimumSize(0, 0);
        m_menu->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        m_menu->setGeometry(geometry);
        resize(geometry.size());
    }

private:
    struct Borrowed {
        QPointer<QWidget> widget;
        QPointer<QWidget> parent;
        QPointer<KisColorLabelSelectorWidget> labels;
        int labelSize {0};
        int minimumHeight {0};
    };

    QPointer<QMenu> m_menu;
    QRect m_area;
    QPoint m_origin;
    bool m_upright;
    int m_width {0};
    int m_height {0};
    QList<QPointer<QMenu>> m_path;
    QList<Borrowed> m_borrowed;
    QWidget *m_header;
    QToolButton *m_back;
    QLabel *m_title;
    QVBoxLayout *m_rows;
};

const char sheetName[] = "touchPanel";

MenuSheet *sheetOf(QMenu *menu)
{
    return static_cast<MenuSheet *>(menu->findChild<QFrame *>(QLatin1String(sheetName), Qt::FindDirectChildrenOnly));
}

bool isHeader(const QModelIndex &index)
{
    return index.data(__CategorizedListModelBase::IsHeaderRole).toBool() && !(index.flags() & Qt::ItemIsSelectable);
}

QString rowText(QComboBox *box, int row)
{
    // Boxes that shorten their entries keep the whole text in the tool tip
    const QString text = box->itemText(row);
    const QString whole = box->itemData(row, Qt::ToolTipRole).toString();
    return text.contains(QChar(0x2026)) || text.contains(QLatin1String("...")) ? (whole.isEmpty() ? text : whole) : text;
}

/// What the list is about: the label in front of the box says it best.
QString titleOf(QComboBox *box)
{
    if (!box->accessibleName().isEmpty()) {
        return box->accessibleName();
    }
    QLabel *nearest = nullptr;
    if (QWidget *parent = box->parentWidget()) {
        Q_FOREACH (QLabel *label, parent->findChildren<QLabel *>(QString(), Qt::FindDirectChildrenOnly)) {
            if (label->buddy() == box) {
                nearest = label;
                break;
            }
            const QRect line = label->geometry();
            const bool before = box->layoutDirection() == Qt::RightToLeft ? line.left() >= box->geometry().right() : line.right() <= box->geometry().left();
            const int middle = box->geometry().center().y();
            if (label->isVisible() && !label->text().isEmpty() && before && line.top() <= middle && line.bottom() >= middle
                && (!nearest || qAbs(line.center().x() - box->x()) < qAbs(nearest->geometry().center().x() - box->x()))) {
                nearest = label;
            }
        }
    }
    QString title = nearest && !nearest->text().contains(QLatin1Char('<')) ? plainText(nearest->text()) : QString();
    if (title.endsWith(QLatin1Char(':'))) {
        title.chop(1);
    }
    if (title.isEmpty() && !box->toolTip().contains(QLatin1Char('<')) && box->toolTip().size() <= 40) {
        title = plainText(box->toolTip());
    }
    return title;
}

QVector<ListEntry> listEntries(QComboBox *box)
{
    QVector<ListEntry> entries;
    for (int row = 0; row < box->count(); row++) {
        const QModelIndex index = box->model()->index(row, box->modelColumn(), box->rootModelIndex());
        const Qt::ItemFlags flags = index.flags();
        const QVariant favorite = flags & Qt::ItemIsUserCheckable ? index.data(Qt::CheckStateRole) : QVariant();
        entries << ListEntry {row, rowText(box, row), box->itemIcon(row), isHeader(index), bool(flags & Qt::ItemIsEnabled), favorite};
    }
    return entries;
}

void chooseRow(QComboBox *box, int row)
{
    QPointer<QComboBox> guard(box);
    box->setCurrentIndex(row);
    if (guard) {
        Q_EMIT box->activated(row);
    }
    if (guard) {
        Q_EMIT box->textActivated(box->itemText(row));
    }
    if (guard) {
        // Older code still listens to this one
        QMetaObject::invokeMethod(box, "activated", Qt::DirectConnection, Q_ARG(QString, box->itemText(row)));
    }
}
}

KisTouchMenus::KisTouchMenus(KisMainWindow *window)
    : QObject(window)
    , m_window(window)
{
}

KisTouchMenus::~KisTouchMenus()
{
    setActive(false);
}

void KisTouchMenus::setActive(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    s_activeWindows += active ? 1 : -1;
    if (active) {
        qApp->installEventFilter(this);
    } else {
        qApp->removeEventFilter(this);
    }
}

bool KisTouchMenus::isActive()
{
    return s_activeWindows > 0;
}

void KisTouchMenus::makeSwitch(QCheckBox *box)
{
    box->setProperty(switchProperty, true);
    box->setMinimumHeight(KisTouch::targetSize);
    box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

bool KisTouchMenus::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Polish:
        if (QMenu *menu = qobject_cast<QMenu *>(watched)) {
            // Has to be known before the menu's window exists, for the round corners
            menu->setAttribute(Qt::WA_TranslucentBackground);
        }
        break;
    case QEvent::Show:
        if (QMenu *menu = qobject_cast<QMenu *>(watched)) {
            if (menu->isWindow() && !menu->actions().isEmpty() && !event->spontaneous()) {
                showMenu(menu);
            }
        } else if (QDialog *dialog = qobject_cast<QDialog *>(watched)) {
            if (dialog->isWindow() && !event->spontaneous()) {
                adaptDialog(dialog);
            }
        }
        break;
    case QEvent::Hide:
        if (qobject_cast<QMenu *>(watched)) {
            setDimmed(false);
        }
        break;
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
        if (watched->isWidgetType() && watched->property(switchProperty).toBool()) {
            return true; // decided on release, wherever it is on the line
        }
        if (QComboBox *box = qobject_cast<QComboBox *>(watched)) {
            QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton && box->isEnabled() && canOpen(box)) {
                m_pressedBox = box;
                m_pressPos = mouse->globalPos();
                return true;
            }
        }
        break;
    case QEvent::MouseButtonRelease:
        if (watched->isWidgetType() && watched->property(switchProperty).toBool()) {
            QCheckBox *box = static_cast<QCheckBox *>(watched);
            if (box->isEnabled() && box->rect().contains(static_cast<QMouseEvent *>(event)->pos())) {
                box->click();
            }
            return true;
        }
        if (m_pressedBox && watched == m_pressedBox) {
            QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
            QPointer<QComboBox> box = m_pressedBox;
            m_pressedBox.clear();
            // Not when a list was scrolled over the box
            if ((mouse->globalPos() - m_pressPos).manhattanLength() < 14) {
                QTimer::singleShot(0, this, [this, box]() {
                    if (box) {
                        openList(box);
                    }
                });
            }
            return true;
        }
        break;
    case QEvent::Paint:
        if (watched->isWidgetType() && watched->property(switchProperty).toBool()) {
            QCheckBox *box = static_cast<QCheckBox *>(watched);
            QPainter painter(box);
            const QRect inner = box->rect().adjusted(12, 0, -12, 0);
            kisTouchPaintSwitch(painter, QRectF(inner.right() - 46, inner.center().y() - 13, 46, 27), box->palette(),
                                box->checkState(), box->isEnabled());
            painter.setPen(box->palette().color(box->isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
            const QRect text = inner.adjusted(0, 0, -56, 0);
            painter.drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
                             painter.fontMetrics().elidedText(plainText(box->text()), Qt::ElideRight, text.width()));
            return true;
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void KisTouchMenus::showMenu(QMenu *menu)
{
    if (MenuSheet *old = sheetOf(menu)) {
        delete old;
    }
    const QRect area(m_window->mapToGlobal(QPoint()), m_window->size());
    MenuSheet *sheet = new MenuSheet(menu, area);
    sheet->show();
    sheet->raise();
    setDimmed(true);
}

void KisTouchMenus::setDimmed(bool dimmed)
{
    if (!dimmed) {
        delete m_dim;
        return;
    }
    if (!m_dim) {
        m_dim = new Dim(m_window);
        m_dim->setProperty("_kis_excludeFromLayoutThumbnail", true);
        m_dim->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    m_dim->setGeometry(m_window->rect());
    m_dim->show();
    m_dim->raise();
}

bool KisTouchMenus::canOpen(QComboBox *box) const
{
    if (box->count() == 0 || box->count() > 400) {
        return false;
    }
    // Lists of pictures without names draw themselves in ways only they know
    for (int row = 0; row < box->count(); row++) {
        if (box->itemText(row).isEmpty() && !isHeader(box->model()->index(row, box->modelColumn(), box->rootModelIndex()))) {
            return false;
        }
    }
    return true;
}

void KisTouchMenus::openList(QComboBox *box)
{
    const QVector<ListEntry> entries = listEntries(box);

    // A small dialog has no room for the list, a menu can stand over it
    QWidget *window = box->window();
    const bool hasRoom = window == m_window || (qobject_cast<QDialog *>(window) && window->width() >= 480 && window->height() >= 360);
    if (!hasRoom) {
        QMenu menu(box);
        menu.setProperty("touchTitle", titleOf(box));
        for (const ListEntry &entry : entries) {
            if (entry.header) {
                menu.addSection(entry.text);
                continue;
            }
            QString text = entry.text;
            QAction *action = menu.addAction(entry.icon, text.replace(QLatin1Char('&'), QLatin1String("&&")));
            action->setEnabled(entry.enabled);
            action->setCheckable(true);
            action->setProperty("touchChoice", true);
            action->setChecked(entry.row == box->currentIndex());
            action->setData(entry.row);
        }
        QPointer<QComboBox> guard(box);
        QAction *chosen = menu.exec(box->mapToGlobal(QPoint(0, 0)));
        if (chosen && guard) {
            chooseRow(box, chosen->data().toInt());
        }
        return;
    }

    KisTouchOverlay *overlay = new KisTouchOverlay(window);
    QVBoxLayout *layout = new QVBoxLayout(overlay->panel());
    layout->setContentsMargins(12, 8, 12, 12);
    layout->setSpacing(8);
    const QString title = titleOf(box);
    overlay->addHeader(layout, title.isEmpty() ? i18n("Choose") : title);

    const bool isLong = entries.size() > 14;
    QLineEdit *search = nullptr;
    if (isLong) {
        search = new QLineEdit(overlay->panel());
        search->setPlaceholderText(i18n("Find in this list"));
        search->setClearButtonEnabled(true);
        layout->addWidget(search);
    }
    QVBoxLayout *rows;
    QScrollArea *area = KisTouch::scrollArea(overlay->panel(), &rows);
    rows->setSpacing(6);
    layout->addWidget(area, 1);
    const bool upright = window->width() < window->height();
    const int columns = !isLong ? 1 : upright ? 2 : 3;

    QPointer<QComboBox> target(box);
    auto refill = std::make_shared<std::function<void()>>();
    auto fill = [=](const QString &filter) {
        KisTouch::clearLayout(rows);
        if (!target) {
            return;
        }
        QWidget *page = rows->parentWidget();
        QWidget *current = nullptr;
        QLabel *pendingHeading = nullptr;
        QGridLayout *grid = nullptr;
        int count = 0;
        const QVector<ListEntry> entries = listEntries(target); // marking one moves the others
        for (const ListEntry &entry : entries) {
            if (entry.header) {
                delete pendingHeading;
                pendingHeading = KisTouch::heading(entry.text, page);
                grid = nullptr;
                continue;
            }
            if (!filter.isEmpty() && !entry.text.contains(filter, Qt::CaseInsensitive)) {
                continue;
            }
            if (pendingHeading) {
                rows->addWidget(pendingHeading);
                pendingHeading->show();
                pendingHeading = nullptr;
            }
            if (!grid) {
                grid = new QGridLayout;
                grid->setSpacing(6);
                for (int i = 0; i < columns; i++) {
                    grid->setColumnStretch(i, 1);
                }
                rows->addLayout(grid);
                count = 0;
            }
            KisTouchRow *row = new KisTouchRow(entry.text, page);
            row->setCard(entry.row != target->currentIndex());
            row->setIcon(entry.icon);
            row->setCheckable(true);
            row->setChecked(entry.row == target->currentIndex());
            row->setEnabled(entry.enabled);
            row->setToolTip(entry.text);
            const int number = entry.row;
            connect(row, &QAbstractButton::clicked, overlay, [target, overlay, number]() {
                overlay->closeOverlay();
                if (target) {
                    chooseRow(target, number);
                }
            });
            if (entry.favorite.isValid()) {
                const bool marked = entry.favorite.toInt() == Qt::Checked;
                QToolButton *star = KisTouch::iconButton("touch-star", marked ? i18n("Take out of the favorites") : i18n("Add to the favorites"), row);
                star->setFixedSize(40, 40);
                star->setIconSize(QSize(20, 20));
                star->setCheckable(true);
                star->setChecked(marked);
                std::weak_ptr<std::function<void()>> again = refill;
                connect(star, &QToolButton::clicked, overlay, [target, number, marked, again, overlay]() {
                    if (target) {
                        const QModelIndex index = target->model()->index(number, target->modelColumn(), target->rootModelIndex());
                        target->model()->setData(index, marked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
                    }
                    QTimer::singleShot(0, overlay, [again]() {
                        if (auto function = again.lock()) {
                            (*function)();
                        }
                    });
                });
                row->setButton(star);
            }
            grid->addWidget(row, count / columns, count % columns);
            count++;
            row->show();
            if (row->isChecked()) {
                current = row;
            }
        }
        delete pendingHeading;
        rows->addStretch();
        rows->activate();
        if (current && filter.isEmpty()) {
            QTimer::singleShot(0, current, [area, current]() { area->ensureWidgetVisible(current, 0, 100); });
        }
    };
    *refill = [=]() {
        const int before = area->verticalScrollBar()->value();
        fill(search ? search->text() : QString());
        QTimer::singleShot(0, area, [area, before]() { area->verticalScrollBar()->setValue(before); });
    };
    // Lives as long as the panel
    connect(overlay, &QObject::destroyed, [refill]() { *refill = nullptr; });
    fill(QString());
    if (search) {
        connect(search, &QLineEdit::textChanged, overlay, fill);
    }
    // The area itself doesn't know how much is in it
    const int header = 48 + 28 + (search ? 54 : 0);
    const int wanted = rows->sizeHint().height();
    area->setMinimumHeight(qMin(wanted + 2, (upright ? window->height() * 4 / 5 : window->height() - 24) - header));
    overlay->openSheet(QSize(isLong ? 720 : 420, window->height()));
}

void KisTouchMenus::adaptDialog(QDialog *dialog)
{
    const char done[] = "touchAdapted";
    if (dialog->property(done).toBool()) {
        return;
    }
    dialog->setProperty(done, true);
    const QSize area = m_window->size();
    // Large controls are of no use when they push the buttons off the screen
    for (int height : {44, 36}) {
        KisTouch::setFingerSized(dialog, true, false, height);
        if (dialog->layout()) {
            dialog->layout()->activate();
        }
        const QSize needed = dialog->minimumSizeHint();
        if (needed.height() <= area.height() - 30 && needed.width() <= area.width()) {
            break;
        }
        KisTouch::setFingerSized(dialog, false, false, height);
    }
    if (dialog->layout()) {
        dialog->layout()->activate();
    }
    const QSize needed = dialog->minimumSizeHint();
    if (dialog->layout() && (needed.height() > area.height() || needed.width() > area.width())) {
        // Rather a bit tight than with its buttons outside of the screen
        dialog->layout()->setSizeConstraint(QLayout::SetNoConstraint);
        dialog->setMinimumSize(0, 0);
    }
    const QSize size = dialog->size().expandedTo(dialog->minimumSizeHint()).boundedTo(area);
    if (size != dialog->size()) {
        dialog->resize(size);
    }
}
