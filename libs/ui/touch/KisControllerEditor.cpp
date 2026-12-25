/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisControllerEditor.h"

#include <QAbstractButton>
#include <QBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>

#include <klocalizedstring.h>

#include "KisActionCatalog.h"
#include "KisActionFinder.h"
#include "KisGamepadManager.h"
#include "KisMainWindow.h"
#include "KisTouchWidgets.h"

class KisControllerEditor::ButtonCard : public QAbstractButton
{
public:
    ButtonCard(const QString &button, QWidget *parent)
        : QAbstractButton(parent)
        , m_button(button)
    {
        setCheckable(true);
        setFocusPolicy(Qt::TabFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumSize(76, 52);
        setMaximumHeight(96);
    }

    void setTexts(const QString &tap, const QString &hold)
    {
        m_tap = tap;
        m_hold = hold;
        setToolTip(hold.isEmpty() ? tap : i18n("Tap: %1\nHold: %2", tap, hold));
        setAccessibleName(KisGamepadManager::buttonLabel(m_button) + ": " + tap + " " + hold);
        update();
    }

    void setLit(bool lit)
    {
        m_lit = lit;
        update();
    }

    QSize sizeHint() const override { return QSize(118, 84); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor window = palette().color(QPalette::Window);
        QColor text = palette().color(QPalette::WindowText);
        QColor fill = KisTouch::mix(window, text, 0.12);
        if (m_lit) {
            fill = KisTouch::changedColor();
            text = Qt::black;
        } else if (isChecked()) {
            fill = palette().color(QPalette::Highlight);
            text = palette().color(QPalette::HighlightedText);
        }
        painter.setPen(hasFocus() ? QPen(palette().color(QPalette::Highlight).lighter(130), 2) : QPen(Qt::NoPen));
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 12, 12);

        static const QMap<QString, QString> arrows {
            {"up", QString(QChar(0x25B2))}, {"down", QString(QChar(0x25BC))},
            {"left", QString(QChar(0x25C0))}, {"right", QString(QChar(0x25B6))}};

        const QRect inner = rect().adjusted(8, 5, -8, -5);
        QFont bold = font();
        bold.setBold(true);
        painter.setFont(bold);
        painter.setPen(text);
        const int line = painter.fontMetrics().height();
        painter.drawText(QRect(inner.left(), inner.top(), inner.width(), line), Qt::AlignCenter,
                         painter.fontMetrics().elidedText(
                             arrows.value(m_button, KisGamepadManager::buttonLabel(m_button)), Qt::ElideRight, inner.width()));

        QFont small = font();
        small.setPointSizeF(font().pointSizeF() * 0.85);
        painter.setFont(small);
        QStringList lines;
        if (!m_tap.isEmpty()) {
            lines << m_tap;
        }
        if (!m_hold.isEmpty()) {
            lines << i18nc("What holding a controller button does, short", "hold: %1", m_hold);
        }
        if (lines.isEmpty()) {
            lines << QStringLiteral("–");
        }
        const int smallLine = painter.fontMetrics().height();
        const int top = inner.top() + line + 1;
        const QRect area(4, top, width() - 8, height() - top - 2);
        int free = qMax(1, area.height() / smallLine);
        int y = area.top();
        for (int i = 0; i < lines.size() && free > 0; i++) {
            const int most = qMax(1, free - (lines.size() - 1 - i));
            const QRect needed = painter.fontMetrics().boundingRect(QRect(0, 0, area.width(), 1000),
                                                                    Qt::AlignHCenter | Qt::TextWordWrap, lines[i]);
            const int count = qBound(1, qRound(qreal(needed.height()) / smallLine), most);
            const QRect place(area.left(), y, area.width(), count * smallLine);
            if (count == 1) {
                painter.drawText(place, Qt::AlignCenter,
                                 painter.fontMetrics().elidedText(lines[i], Qt::ElideRight, area.width()));
            } else {
                painter.drawText(place, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, lines[i]);
            }
            y += count * smallLine;
            free -= count;
        }
    }

private:
    QString m_button;
    QString m_tap;
    QString m_hold;
    bool m_lit {false};
};

/// The outline of a controller behind the button cards.
class KisControllerEditor::Picture : public QWidget
{
public:
    explicit Picture(QWidget *parent)
        : QWidget(parent)
        , grid(new QGridLayout(this))
    {
        grid->setContentsMargins(18, 0, 18, 24);
        grid->setHorizontalSpacing(8);
        grid->setVerticalSpacing(8);
        grid->setColumnMinimumWidth(3, 12);
        for (int column : {0, 1, 2, 4, 5, 6}) {
            grid->setColumnStretch(column, 1);
        }
    }

    void setBodyTop(QWidget *cardAbove) { m_above = cardAbove; }

    QGridLayout *grid;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor window = palette().color(QPalette::Window);
        const QColor text = palette().color(QPalette::WindowText);
        QRectF body(rect().adjusted(1, m_above ? m_above->geometry().center().y() : 0, -1, -1));
        painter.setPen(QPen(KisTouch::mix(window, text, 0.25), 2));
        painter.setBrush(KisTouch::mix(window, Qt::black, 0.25));
        painter.drawRoundedRect(body, 44, 44);
    }

private:
    QWidget *m_above {nullptr};
};

KisControllerEditor::KisControllerEditor(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
{
    KisGamepadManager *manager = KisGamepadManager::instance();

    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 8, 8);
    outer->setSpacing(12);

    QHBoxLayout *top = new QHBoxLayout;
    top->setSpacing(8);
    m_deviceLabel = KisTouch::note(QString(), this);
    m_deviceLabel->setWordWrap(false);
    m_deviceLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    top->addWidget(m_deviceLabel, 1);
    m_testButton = KisTouch::textButton(i18n("Test"), this);
    m_testButton->setCheckable(true);
    m_testButton->setToolTip(i18n("Press buttons to see whether they arrive, without changing anything"));
    connect(m_testButton, &QToolButton::toggled, this, &KisControllerEditor::setTesting);
    top->addWidget(m_testButton);
    m_layoutButton = KisTouch::textButton(QString(), this);
    connect(m_layoutButton, &QToolButton::clicked, this, &KisControllerEditor::openLayoutMenu);
    top->addWidget(m_layoutButton);
    outer->addLayout(top);

    m_body = new QBoxLayout(QBoxLayout::LeftToRight);
    m_body->setSpacing(20);
    outer->addLayout(m_body, 1);

    QWidget *pictureSide = new QWidget(this);
    QVBoxLayout *pictureLayout = new QVBoxLayout(pictureSide);
    pictureLayout->setContentsMargins(0, 0, 0, 0);
    m_picture = new Picture(pictureSide);
    pictureLayout->addWidget(m_picture);

    struct Place { const char *button; int row; int column; };
    const Place places[] = {
        {"l2", 0, 0}, {"r2", 0, 6},
        {"l1", 1, 0}, {"r1", 1, 6}, {"select", 1, 2}, {"start", 1, 4},
        {"up", 2, 1}, {"x", 2, 5},
        {"left", 3, 0}, {"right", 3, 2}, {"y", 3, 4}, {"a", 3, 6},
        {"down", 4, 1}, {"b", 4, 5},
        {"l3", 5, 0}, {"r3", 5, 6}, {"home", 5, 2},
    };
    for (const Place &place : places) {
        ButtonCard *button = new ButtonCard(place.button, m_picture);
        m_picture->grid->addWidget(button, place.row, place.column);
        m_cards[place.button] = button;
        const QString name = place.button;
        connect(button, &QAbstractButton::clicked, this, [this, name]() { select(name); });
    }
    m_picture->setBodyTop(m_cards["l2"]);

    m_extraLayout = new QGridLayout;
    m_extraLayout->setSpacing(8);
    pictureLayout->addLayout(m_extraLayout);
    pictureLayout->addWidget(KisTouch::note(
        i18n("Press a button on the controller to select it here. Buttons this picture doesn't have are added below it."), pictureSide));
    pictureLayout->addStretch();
    m_body->addWidget(pictureSide, 6);

    m_editSide = new QWidget(this);
    QVBoxLayout *edit = new QVBoxLayout(m_editSide);
    edit->setContentsMargins(0, 0, 0, 0);
    edit->setSpacing(10);
    m_selectedLabel = KisTouch::heading(QString(), m_editSide);
    edit->addWidget(m_selectedLabel);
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
    m_body->addWidget(m_editSide, 5);

    m_testNote = KisTouch::note(i18n("Press any button. The one that arrives lights up in the picture. If nothing "
                                     "lights up, check that the controller is connected in the tablet's Bluetooth "
                                     "settings, or switch it to another mode (X-input and Android mode both work)."),
                                this);
    m_testNote->setAlignment(Qt::AlignCenter);
    m_testNote->hide();
    m_body->addWidget(m_testNote, 5);

    connect(manager, &KisGamepadManager::sigButton, this, [this](const QString &button, bool pressed) {
        card(button)->setLit(pressed);
        if (pressed && !m_testing) {
            select(button);
        }
    });
    connect(manager, &KisGamepadManager::sigLayoutChanged, this, &KisControllerEditor::updateTexts);
    connect(manager, &KisGamepadManager::sigDeviceChanged, this, &KisControllerEditor::updateTexts);
    manager->setPaused(true);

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
    layout->setContentsMargins(20, 12, 12, 12);
    overlay->addHeader(layout, i18n("Controller buttons"));
    layout->addWidget(new KisControllerEditor(window, overlay->panel()), 1);
    overlay->openCentered(QSize(1240, 760));
}

void KisControllerEditor::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_body->setDirection(width() > height() * 1.1 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
}

KisControllerEditor::ButtonCard *KisControllerEditor::card(const QString &button)
{
    if (!m_cards.contains(button)) {
        ButtonCard *extra = new ButtonCard(button, this);
        const int count = m_extraLayout->count();
        m_extraLayout->addWidget(extra, count / 4, count % 4);
        m_cards[button] = extra;
        connect(extra, &QAbstractButton::clicked, this, [this, button]() { select(button); });
        updateTexts();
    }
    return m_cards[button];
}

void KisControllerEditor::select(const QString &button)
{
    card(button);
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

    Q_FOREACH (const QString &button, layout.keys()) {
        if (!m_cards.contains(button)) {
            card(button); // comes back here once it exists
        }
    }
    auto text = [this](const QString &id) {
        return id.isEmpty() ? QString() : KisActionCatalog::entry(m_window, id).text;
    };
    for (auto it = m_cards.begin(); it != m_cards.end(); ++it) {
        const KisGamepadManager::Binding binding = layout.value(it.key());
        it.value()->setTexts(text(binding.tap), text(binding.hold));
        it.value()->setChecked(!m_testing && it.key() == m_selected);
    }

    m_deviceLabel->setText(manager->deviceName().isEmpty()
                               ? i18n("No controller yet. Connect it and press a button.")
                               : i18n("Connected: %1", manager->deviceName()));
    m_layoutButton->setText(i18n("Layout: %1", manager->currentLayoutName()));

    if (m_selected.isEmpty()) {
        return;
    }
    const KisGamepadManager::Binding binding = layout.value(m_selected);
    const QString nothing = i18nc("A controller button without an action", "nothing");
    m_selectedLabel->setText(i18n("What should %1 do?", KisGamepadManager::buttonLabel(m_selected)));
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
