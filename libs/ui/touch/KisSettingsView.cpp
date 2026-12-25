/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisSettingsView.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include <klocalizedstring.h>

#include <KisAngleSelector.h>
#include <kis_color_button.h>
#include <kis_icon_utils.h>

#include "KisActionCatalog.h"
#include "KisTouchWidgets.h"
#include "input/kis_abstract_input_action.h"
#include "input/kis_input_profile.h"
#include "input/kis_input_profile_manager.h"
#include "input/kis_shortcut_configuration.h"

namespace
{
QVariant controlValue(const QWidget *widget)
{
    if (auto *group = qobject_cast<const QGroupBox *>(widget)) {
        return group->isCheckable() ? QVariant(group->isChecked()) : QVariant();
    } else if (auto *color = qobject_cast<const KisColorButton *>(widget)) {
        return color->color().toXML();
    } else if (auto *button = qobject_cast<const QAbstractButton *>(widget)) {
        return button->isCheckable() ? QVariant(button->isChecked()) : QVariant();
    } else if (auto *combo = qobject_cast<const QComboBox *>(widget)) {
        return combo->currentText();
    } else if (auto *spin = qobject_cast<const QSpinBox *>(widget)) {
        return spin->value();
    } else if (auto *doubleSpin = qobject_cast<const QDoubleSpinBox *>(widget)) {
        return doubleSpin->value();
    } else if (auto *angle = qobject_cast<const KisAngleSelector *>(widget)) {
        return angle->angle();
    } else if (auto *edit = qobject_cast<const QLineEdit *>(widget)) {
        return edit->text();
    }
    return QVariant();
}

void setControlValue(QWidget *widget, const QVariant &value)
{
    if (auto *group = qobject_cast<QGroupBox *>(widget)) {
        group->setChecked(value.toBool());
    } else if (auto *color = qobject_cast<KisColorButton *>(widget)) {
        color->setColor(KoColor::fromXML(value.toString()));
    } else if (auto *button = qobject_cast<QAbstractButton *>(widget)) {
        button->setChecked(value.toBool());
    } else if (auto *combo = qobject_cast<QComboBox *>(widget)) {
        combo->setCurrentIndex(combo->findText(value.toString()));
    } else if (auto *spin = qobject_cast<QSpinBox *>(widget)) {
        spin->setValue(value.toInt());
    } else if (auto *doubleSpin = qobject_cast<QDoubleSpinBox *>(widget)) {
        doubleSpin->setValue(value.toDouble());
    } else if (auto *angle = qobject_cast<KisAngleSelector *>(widget)) {
        angle->setAngle(value.toDouble());
    } else if (auto *edit = qobject_cast<QLineEdit *>(widget)) {
        edit->setText(value.toString());
    }
}

bool sameValue(const QWidget *widget, const QVariant &a, const QVariant &b)
{
    if (qobject_cast<const KisColorButton *>(widget)) {
        // The same color can come out of the configuration in another color space
        const QColor first = KoColor::fromXML(a.toString()).toQColor();
        const QColor second = KoColor::fromXML(b.toString()).toQColor();
        return qAbs(first.red() - second.red()) + qAbs(first.green() - second.green())
            + qAbs(first.blue() - second.blue()) < 5;
    }
    return a == b;
}

/// Controls the user can see as one setting, without the parts Qt builds them from.
QList<QWidget *> controlsIn(QWidget *root)
{
    QList<QWidget *> result;
    Q_FOREACH (QWidget *widget, root->findChildren<QWidget *>() << root) {
        if (!widget->objectName().isEmpty() && !widget->objectName().startsWith(QLatin1String("qt_"))
            && controlValue(widget).isValid()) {
            result << widget;
        }
    }
    return result;
}

bool isSwitchedOff(const QWidget *widget)
{
    // Hidden on purpose, not just because its window isn't open yet.
    return widget->isHidden() && widget->testAttribute(Qt::WA_WState_ExplicitShowHide);
}

bool contains(QLayoutItem *item, const QWidget *widget)
{
    if (!item) {
        return false;
    }
    if (item->widget()) {
        return item->widget() == widget || item->widget()->isAncestorOf(widget);
    }
    if (QLayout *layout = item->layout()) {
        for (int i = 0; i < layout->count(); i++) {
            if (contains(layout->itemAt(i), widget)) {
                return true;
            }
        }
    }
    return false;
}

QString cleanText(QString text)
{
    text.remove(QLatin1Char('&'));
    text = text.trimmed();
    while (text.endsWith(QLatin1Char(':'))) {
        text.chop(1);
    }
    return text;
}

QString ownText(const QWidget *widget)
{
    if (auto *group = qobject_cast<const QGroupBox *>(widget)) {
        return cleanText(group->title());
    } else if (auto *button = qobject_cast<const QAbstractButton *>(widget)) {
        return cleanText(button->text());
    } else if (auto *label = qobject_cast<const QLabel *>(widget)) {
        return label->text().startsWith(QLatin1Char('<')) ? QString() : cleanText(label->text());
    }
    return QString();
}

void setOwnText(QWidget *widget, const QString &text)
{
    if (auto *group = qobject_cast<QGroupBox *>(widget)) {
        group->setTitle(text);
    } else if (auto *button = qobject_cast<QAbstractButton *>(widget)) {
        button->setText(text);
    }
}

const char settingLabel[] = "settingLabel";
}

KisSettingsView::KisSettingsView(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit(this))
    , m_sectionGroup(new QButtonGroup(this))
    , m_stack(new QStackedWidget(this))
    , m_title(new QLabel(this))
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(16);

    QWidget *side = new QWidget(this);
    side->setStyleSheet(KisTouch::styleSheet(palette()));
    side->setFixedWidth(250);
    QVBoxLayout *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->setSpacing(8);
    m_search->setParent(side);
    m_search->setPlaceholderText(i18n("Search settings"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, this, &KisSettingsView::updateSearch);
    sideLayout->addWidget(m_search);
    sideLayout->addWidget(KisTouch::scrollArea(side, &m_sectionButtons), 1);
    m_changedButton = KisTouch::textButton(i18n("What I changed"), side);
    m_changedButton->setCheckable(true);
    m_changedButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_changedButton, &QToolButton::clicked, this, &KisSettingsView::showChanged);
    sideLayout->addWidget(m_changedButton);
    layout->addWidget(side);

    QVBoxLayout *main = new QVBoxLayout;
    main->setSpacing(8);
    QWidget *header = new QWidget(this);
    header->setStyleSheet(KisTouch::styleSheet(palette()));
    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    m_title->setParent(header);
    QFont titleFont = font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.5);
    titleFont.setBold(true);
    m_title->setFont(titleFont);
    headerLayout->addWidget(m_title, 1);
    m_defaultsButton = KisTouch::textButton(i18n("Defaults for this page"), header);
    connect(m_defaultsButton, &QToolButton::clicked, this, &KisSettingsView::restoreSectionDefaults);
    headerLayout->addWidget(m_defaultsButton);
    main->addWidget(header);
    main->addWidget(m_stack, 1);
    layout->addLayout(main, 1);

    m_resultArea = KisTouch::scrollArea(this, &m_results);
    m_resultArea->widget()->setStyleSheet(KisTouch::styleSheet(palette()));
    m_stack->addWidget(m_resultArea);

    m_sectionGroup->setExclusive(true);
    connect(m_sectionGroup, &QButtonGroup::idClicked, this, [this](int index) { setCurrentSection(m_sections[index].title); });
}

void KisSettingsView::addSource(QWidget *page, const QString &name, std::function<QWidget *()> createDefaults)
{
    Source source;
    source.page = page;
    source.name = name;
    source.createDefaults = createDefaults;
    Q_FOREACH (QWidget *control, controlsIn(page)) {
        m_controlSource[control] = m_sources.size();
    }
    // Remember today's names and places for the search, before anything moves.
    Q_FOREACH (QWidget *widget, page->findChildren<QWidget *>()) {
        QString tabName;
        for (QWidget *w = widget; w && w != page; w = w->parentWidget()) {
            QTabWidget *tabs = w->parentWidget() ? qobject_cast<QTabWidget *>(w->parentWidget()->parentWidget()) : nullptr;
            if (tabs && tabs->indexOf(w) >= 0) {
                tabName = tabs->tabText(tabs->indexOf(w));
            }
        }
        m_oldNames[widget] = name + QLatin1Char(' ') + tabName + QLatin1Char(' ') + ownText(widget);
    }
    m_sources << source;
}

void KisSettingsView::beginSection(const QString &title, const QString &iconName)
{
    Section section;
    section.title = title;
    section.area = KisTouch::scrollArea(this, &section.layout);
    section.layout->setContentsMargins(0, 0, 12, 24);
    section.layout->setSpacing(10);
    m_stack->addWidget(section.area);

    QToolButton *button = new QToolButton(this);
    button->setText(QStringLiteral("  ") + title);
    button->setIcon(KisIconUtils::loadIcon(iconName));
    button->setIconSize(QSize(20, 20));
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setCheckable(true);
    button->setFixedHeight(44);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    button->setFocusPolicy(Qt::NoFocus);
    m_sectionButtons->addWidget(button);
    m_sectionGroup->addButton(button, m_sections.size());
    m_sections << section;
}

void KisSettingsView::beginGroup(const QString &title, bool rare)
{
    QVBoxLayout *sectionLayout = m_sections.last().layout;
    QWidget *page = sectionLayout->parentWidget();
    QWidget *body = new QWidget(page);
    m_groupTitle = title;
    m_groupTitles[body] = title;

    QFont headingFont = font();
    headingFont.setBold(true);
    if (rare) {
        QToolButton *fold = new QToolButton(page);
        fold->setText(title);
        fold->setFont(headingFont);
        fold->setAutoRaise(true);
        fold->setCheckable(true);
        fold->setArrowType(Qt::RightArrow);
        fold->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        fold->setMinimumHeight(44);
        connect(fold, &QToolButton::toggled, body, [fold, body](bool open) {
            fold->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            body->setVisible(open);
        });
        sectionLayout->addWidget(fold);
        body->hide();
        m_foldButtons[body] = fold;
    } else {
        QLabel *heading = new QLabel(title, page);
        heading->setFont(headingFont);
        heading->setContentsMargins(0, sectionLayout->count() ? 12 : 0, 0, 0);
        sectionLayout->addWidget(heading);
    }
    m_group = new QVBoxLayout(body);
    m_group->setContentsMargins(12, 0, 0, 0);
    m_group->setSpacing(8);
    sectionLayout->addWidget(body);
}

void KisSettingsView::insertUnit(QWidget *label, QWidget *widget, QLayout *layout)
{
    if (!label && widget) {
        m_group->addWidget(widget);
        return;
    }
    QHBoxLayout *row = new QHBoxLayout;
    row->setSpacing(12);
    if (label) {
        if (QLabel *text = qobject_cast<QLabel *>(label)) {
            text->setWordWrap(true);
            text->setMinimumWidth(100);
        }
        label->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        row->addWidget(label, 1);
    }
    if (widget) {
        row->addWidget(widget, 1);
    } else if (layout) {
        layout->setParent(nullptr);
        row->addLayout(layout, 1);
    }
    m_group->addLayout(row);
}

void KisSettingsView::take(QWidget *page, const char *name, const QString &label)
{
    QWidget *widget = page->findChild<QWidget *>(QLatin1String(name));
    if (!widget) {
        qWarning() << "KisSettingsView: no setting" << name << "in" << page->objectName();
        return;
    }
    for (QWidget *ancestor = widget->parentWidget(); ancestor; ancestor = ancestor->parentWidget()) {
        if (!m_firstTaken.contains(ancestor)) {
            m_firstTaken[ancestor] = widget;
        }
    }

    QWidget *labelWidget = nullptr;
    QLayout *parentLayout = widget->parentWidget()->layout();
    if (QFormLayout *form = qobject_cast<QFormLayout *>(parentLayout)) {
        for (int row = 0; row < form->rowCount(); row++) {
            QLayoutItem *labelItem = form->itemAt(row, QFormLayout::LabelRole);
            QLayoutItem *fieldItem = form->itemAt(row, QFormLayout::FieldRole);
            QLayoutItem *spanningItem = form->itemAt(row, QFormLayout::SpanningRole);
            if (!contains(labelItem, widget) && !contains(fieldItem, widget) && !contains(spanningItem, widget)) {
                continue;
            }
            QFormLayout::TakeRowResult result = form->takeRow(row);
            QLayoutItem *item = result.fieldItem ? result.fieldItem : result.labelItem;
            labelWidget = result.fieldItem && result.labelItem ? result.labelItem->widget() : nullptr;
            insertUnit(labelWidget, item->widget(), item->layout());
            if (result.labelItem && !result.labelItem->layout()) {
                delete result.labelItem;
            }
            if (result.fieldItem && !result.fieldItem->layout()) {
                delete result.fieldItem;
            }
            break;
        }
    } else {
        if (parentLayout) {
            parentLayout->removeWidget(widget);
        }
        insertUnit(nullptr, widget, nullptr);
    }

    if (!label.isEmpty()) {
        if (QLabel *text = qobject_cast<QLabel *>(labelWidget)) {
            text->setText(label);
        } else {
            setOwnText(widget, label);
        }
    }
    const QString shown = labelWidget ? ownText(labelWidget) : ownText(widget);
    if (!shown.isEmpty()) {
        widget->setProperty(settingLabel, shown);
    }
}

void KisSettingsView::takeRest(QWidget *tab, const QString &title)
{
    bool somethingLeft = false;
    Q_FOREACH (QWidget *control, controlsIn(tab)) {
        somethingLeft |= control != tab && !isSwitchedOff(control);
    }
    if (!somethingLeft) {
        return;
    }
    beginGroup(title, true);
    if (!m_firstTaken.contains(tab)) {
        m_firstTaken[tab] = tab;
    }
    m_group->addWidget(tab);
    tab->show();
    if (!m_foldButtons.isEmpty()) {
        m_group->parentWidget()->hide();
    }
}

void KisSettingsView::takeWhole(QWidget *page, const QString &keywords, int minimumHeight, std::function<void()> restoreDefaults)
{
    page->setMinimumHeight(minimumHeight);
    page->setProperty(settingLabel, m_groupTitle);
    m_oldNames[page] = keywords;
    m_firstTaken[page] = page;
    m_group->addWidget(page);
    page->show();
    if (restoreDefaults) {
        m_sections.last().restoreDefaults << restoreDefaults;
    }
}

void KisSettingsView::addRow(const QString &label, QWidget *control)
{
    QLabel *text = new QLabel(label, this);
    control->setProperty(settingLabel, label);
    insertUnit(text, control, nullptr);
}

void KisSettingsView::addNote(const QString &text)
{
    QLabel *label = new QLabel(text, this);
    label->setWordWrap(true);
    label->setEnabled(false);
    m_group->addWidget(label);
}

void KisSettingsView::addLink(const QString &label, const QString &buttonText, std::function<void()> callback)
{
    QPushButton *button = new QPushButton(buttonText, this);
    connect(button, &QPushButton::clicked, this, callback);
    addRow(label, button);
}

void KisSettingsView::mirror(QWidget *page, const char *name, const QString &label)
{
    QWidget *original = page->findChild<QWidget *>(QLatin1String(name));
    if (QComboBox *combo = qobject_cast<QComboBox *>(original)) {
        QComboBox *copy = new QComboBox(this);
        for (int i = 0; i < combo->count(); i++) {
            copy->addItem(combo->itemText(i));
        }
        copy->setCurrentIndex(combo->currentIndex());
        connect(copy, QOverload<int>::of(&QComboBox::currentIndexChanged), combo, &QComboBox::setCurrentIndex);
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), copy, &QComboBox::setCurrentIndex);
        addRow(label, copy);
    } else if (original && controlValue(original).type() == QVariant::Bool) {
        QCheckBox *copy = new QCheckBox(label, this);
        copy->setChecked(controlValue(original).toBool());
        connect(copy, &QCheckBox::toggled, original, [original](bool on) { setControlValue(original, on); });
        connect(original, SIGNAL(toggled(bool)), copy, SLOT(setChecked(bool)));
        m_group->addWidget(copy);
    } else if (QSpinBox *spin = qobject_cast<QSpinBox *>(original)) {
        QSpinBox *copy = new QSpinBox(this);
        copy->setRange(spin->minimum(), spin->maximum());
        copy->setSuffix(spin->suffix());
        copy->setValue(spin->value());
        connect(copy, QOverload<int>::of(&QSpinBox::valueChanged), spin, &QSpinBox::setValue);
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), copy, &QSpinBox::setValue);
        addRow(label, copy);
    } else {
        qWarning() << "KisSettingsView: can't mirror" << name;
    }
}

void KisSettingsView::polishControls(QWidget *root)
{
    // Large enough for a finger
    Q_FOREACH (QWidget *widget, root->findChildren<QWidget *>()) {
        const bool isControl = qobject_cast<QComboBox *>(widget) || qobject_cast<QAbstractSpinBox *>(widget)
            || qobject_cast<QPushButton *>(widget) || qobject_cast<QCheckBox *>(widget)
            || qobject_cast<QRadioButton *>(widget)
            || (qobject_cast<QLineEdit *>(widget) && !widget->objectName().startsWith(QLatin1String("qt_")));
        if (isControl && widget->maximumHeight() > 40) {
            widget->setMinimumHeight(38);
        }
    }
}

void KisSettingsView::finish()
{
    m_sectionButtons->addStretch();
    for (int i = 0; i < m_sections.size(); i++) {
        m_sections[i].layout->addStretch();
        QWidget *page = m_sections[i].area->widget();
        polishControls(page);

        Q_FOREACH (QWidget *widget, page->findChildren<QWidget *>()) {
            if (isSwitchedOff(widget) && !m_foldButtons.contains(widget)) {
                continue;
            }
            const QString ownLabel = widget->property(settingLabel).toString();
            const bool isText = qobject_cast<QAbstractButton *>(widget) || qobject_cast<QGroupBox *>(widget)
                || qobject_cast<QLabel *>(widget);
            const QString text = !ownLabel.isEmpty() ? ownLabel : isText ? ownText(widget) : QString();
            if (text.size() < 3 || text.size() > 110) {
                continue;
            }
            Entry entry;
            entry.text = text;
            entry.section = i;
            entry.widget = widget;
            entry.oldNames = m_oldNames.value(widget);
            entry.place = m_sections[i].title;
            for (QWidget *w = widget; w && w != page; w = w->parentWidget()) {
                if (m_groupTitles.contains(w) && m_groupTitles[w] != text) {
                    entry.place += QStringLiteral(" › ") + m_groupTitles[w];
                }
            }
            const bool known = std::any_of(m_entries.constBegin(), m_entries.constEnd(), [&](const Entry &other) {
                return other.section == i && other.text == text && other.place == entry.place;
            });
            if (!known) {
                m_entries << entry;
            }
        }
    }
    setCurrentSection(m_sections.first().title);
}

QString KisSettingsView::currentSection() const
{
    const int index = m_sectionGroup->checkedId();
    return index >= 0 ? m_sections[index].title : QString();
}

void KisSettingsView::setCurrentSection(const QString &title)
{
    for (int i = 0; i < m_sections.size(); i++) {
        if (m_sections[i].title == title) {
            {
                QSignalBlocker blocker(m_search);
                m_search->clear();
            }
            m_changedButton->setChecked(false);
            m_sectionGroup->setExclusive(true);
            m_sectionGroup->button(i)->setChecked(true);
            m_stack->setCurrentWidget(m_sections[i].area);
            m_title->setText(title);
            m_defaultsButton->show();
        }
    }
}

int KisSettingsView::sectionOf(QWidget *widget) const
{
    for (int i = 0; i < m_sections.size(); i++) {
        if (m_sections[i].area->isAncestorOf(widget)) {
            return i;
        }
    }
    return -1;
}

bool KisSettingsView::showSetting(QWidget *widget)
{
    QWidget *target = sectionOf(widget) >= 0 ? widget : m_firstTaken.value(widget).data();
    if (!target) {
        return false;
    }
    goTo(target);
    return true;
}

void KisSettingsView::goTo(QWidget *widget)
{
    const int section = sectionOf(widget);
    if (section < 0) {
        return;
    }
    setCurrentSection(m_sections[section].title);
    for (QWidget *w = widget; w; w = w->parentWidget()) {
        if (m_foldButtons.contains(w)) {
            m_foldButtons[w]->setChecked(true);
        }
    }
    QScrollArea *area = m_sections[section].area;
    QPointer<QWidget> target(widget);
    QTimer::singleShot(30, area, [this, area, target]() {
        if (!target) {
            return;
        }
        area->ensureWidgetVisible(target, 0, 80);
        // A frame around it for a moment, so it is easy to spot
        QWidget *content = area->widget();
        QFrame *marker = new QFrame(content);
        marker->setAttribute(Qt::WA_TransparentForMouseEvents);
        marker->setStyleSheet(QStringLiteral("QFrame { border: 2px solid %1; border-radius: 8px; background: transparent; }")
                                  .arg(palette().color(QPalette::Highlight).name()));
        marker->setGeometry(QRect(target->mapTo(content, QPoint()), target->size()).adjusted(-6, -4, 6, 4));
        marker->show();
        QTimer::singleShot(1600, marker, &QObject::deleteLater);
    });
}

void KisSettingsView::addResult(QVBoxLayout *layout, const QString &text, const QString &place, QWidget *widget, bool withReset)
{
    QWidget *parent = layout->parentWidget();
    QHBoxLayout *row = new QHBoxLayout;
    QToolButton *button = new QToolButton(parent);
    button->setText(text + QLatin1Char('\n') + place);
    button->setMinimumHeight(56);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setIcon(KisIconUtils::loadIcon("arrow-right"));
    button->setFocusPolicy(Qt::NoFocus);
    QPointer<QWidget> target(widget);
    connect(button, &QToolButton::clicked, this, [this, target]() {
        if (target) {
            goTo(target);
        }
    });
    row->addWidget(button, 1);
    if (withReset) {
        QToolButton *reset = KisTouch::textButton(i18n("Back to default"), parent);
        connect(reset, &QToolButton::clicked, this, [this, target]() {
            if (!target) {
                return;
            }
            const Source &source = m_sources[m_controlSource.value(target)];
            if (qobject_cast<QRadioButton *>(target.data())) {
                Q_FOREACH (QRadioButton *radio, target->parentWidget()->findChildren<QRadioButton *>()) {
                    if (source.defaults.value(radio->objectName()).toBool()) {
                        radio->setChecked(true);
                    }
                }
            } else {
                setControlValue(target, source.defaults.value(target->objectName()));
            }
            showChanged();
        });
        row->addWidget(reset);
    }
    layout->addLayout(row);
}

void KisSettingsView::updateSearch()
{
    const QString query = m_search->text().trimmed();
    if (query.isEmpty()) {
        const QString section = currentSection();
        setCurrentSection(section.isEmpty() ? m_sections.first().title : section);
        return;
    }
    struct Match {
        int score;
        int index;
    };
    QVector<Match> matches;
    for (int i = 0; i < m_entries.size(); i++) {
        KisActionCatalog::Entry entry;
        entry.text = m_entries[i].text;
        entry.hint = m_entries[i].oldNames + QLatin1Char(' ') + m_entries[i].place;
        const int score = KisActionCatalog::matchScore(entry, query);
        if (score > 0) {
            matches << Match {score, i};
        }
    }
    std::stable_sort(matches.begin(), matches.end(), [](const Match &a, const Match &b) { return a.score > b.score; });

    KisTouch::clearLayout(m_results);
    const int most = 40;
    for (int i = 0; i < qMin(most, matches.size()); i++) {
        const Entry &entry = m_entries[matches[i].index];
        if (entry.widget) {
            addResult(m_results, entry.text, entry.place, entry.widget, false);
        }
    }
    if (matches.isEmpty()) {
        m_results->addWidget(KisTouch::note(i18n("No setting has that in its name. Try another word for it."), m_resultArea->widget()));
    }
    m_results->addStretch();
    m_changedButton->setChecked(false);
    m_title->setText(i18n("Search"));
    m_defaultsButton->hide();
    m_stack->setCurrentWidget(m_resultArea);
}

void KisSettingsView::loadDefaults(Source &source)
{
    if (source.defaultsLoaded || !source.createDefaults) {
        return;
    }
    source.defaultsLoaded = true;
    QScopedPointer<QWidget> page(source.createDefaults());
    if (page) {
        Q_FOREACH (QWidget *control, controlsIn(page.data())) {
            source.defaults[control->objectName()] = controlValue(control);
        }
    }
}

QList<QWidget *> KisSettingsView::changedControls(Source &source, int section)
{
    loadDefaults(source);
    const int sourceIndex = int(&source - m_sources.data());
    QList<QWidget *> result;
    for (auto it = m_controlSource.constBegin(); it != m_controlSource.constEnd(); ++it) {
        if (it.value() != sourceIndex) {
            continue;
        }
        QWidget *control = it.key();
        const int controlSection = sectionOf(control);
        const auto byDefault = source.defaults.constFind(control->objectName());
        if (byDefault == source.defaults.constEnd() || controlSection < 0 || (section >= 0 && section != controlSection)
            || isSwitchedOff(control) || sameValue(control, controlValue(control), byDefault.value())) {
            continue;
        }
        // Of a group of choices only the chosen one is interesting
        if (qobject_cast<QRadioButton *>(control) && !controlValue(control).toBool()) {
            continue;
        }
        result << control;
    }
    return result;
}

QString KisSettingsView::describe(QWidget *widget) const
{
    const QString ownLabel = widget->property(settingLabel).toString();
    QString text = !ownLabel.isEmpty() ? ownLabel : ownText(widget);
    if (text.isEmpty() && widget->parentWidget()) {
        if (QFormLayout *form = qobject_cast<QFormLayout *>(widget->parentWidget()->layout())) {
            if (QWidget *label = form->labelForField(widget)) {
                text = ownText(label);
            }
        }
    }
    // Otherwise it is named by what it sits in
    for (QWidget *w = widget->parentWidget(); text.isEmpty() && w && w != this; w = w->parentWidget()) {
        text = !w->property(settingLabel).toString().isEmpty() ? w->property(settingLabel).toString()
            : m_groupTitles.contains(w)                        ? m_groupTitles.value(w)
                                                               : ownText(w);
    }
    return text;
}

void KisSettingsView::showChanged()
{
    KisTouch::clearLayout(m_results);
    int count = 0;
    QVector<QPair<int, QWidget *>> changed;
    for (Source &source : m_sources) {
        Q_FOREACH (QWidget *control, changedControls(source, -1)) {
            changed << qMakePair(sectionOf(control), control);
        }
    }
    std::stable_sort(changed.begin(), changed.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &item : changed) {
        const QVariant value = controlValue(item.second);
        QString text = describe(item.second);
        if (value.type() != QVariant::Bool && !qobject_cast<KisColorButton *>(item.second)) {
            text += QStringLiteral(": ") + value.toString();
        } else if (value.type() == QVariant::Bool && !qobject_cast<QRadioButton *>(item.second)) {
            text += QStringLiteral(": ") + (value.toBool() ? i18nc("A setting is switched on", "on")
                                                           : i18nc("A setting is switched off", "off"));
        }
        addResult(m_results, text, m_sections[item.first].title, item.second, true);
        count++;
    }
    if (count == 0) {
        m_results->addWidget(KisTouch::note(i18n("Everything is as Krita comes."), m_resultArea->widget()));
    }
    m_results->addStretch();
    {
        QSignalBlocker blocker(m_search);
        m_search->clear();
    }
    m_sectionGroup->setExclusive(false);
    if (QAbstractButton *checked = m_sectionGroup->checkedButton()) {
        checked->setChecked(false);
    }
    m_changedButton->setChecked(true);
    m_title->setText(i18n("What I changed"));
    m_defaultsButton->hide();
    m_stack->setCurrentWidget(m_resultArea);
}

void KisSettingsView::restoreSectionDefaults()
{
    const int section = m_sectionGroup->checkedId();
    if (section < 0) {
        return;
    }
    for (Source &source : m_sources) {
        Q_FOREACH (QWidget *control, changedControls(source, section)) {
            if (!qobject_cast<QRadioButton *>(control)) {
                setControlValue(control, source.defaults.value(control->objectName()));
                continue;
            }
            Q_FOREACH (QRadioButton *radio, control->parentWidget()->findChildren<QRadioButton *>()) {
                if (source.defaults.value(radio->objectName()).toBool()) {
                    radio->setChecked(true);
                }
            }
        }
    }
    for (const auto &restore : m_sections[section].restoreDefaults) {
        restore();
    }
}

// ---- KisGestureTable

namespace
{
struct GestureRow {
    KisShortcutConfiguration::TouchGestureAction gesture;
    QString text;
    bool isDrag;
};

/// Plain words for what most people use.
QString plainGestureName(const QString &actionId, int mode)
{
    if (actionId == QLatin1String("Show Popup Widget") && mode == 0) {
        return i18n("Open the radial menu");
    } else if (actionId == QLatin1String("Pan Canvas") && mode == 0) {
        return i18n("Pan the canvas");
    } else if (actionId == QLatin1String("Zoom and Rotate Canvas") && mode == 0) {
        return i18n("Move, zoom and rotate the canvas");
    } else if (actionId == QLatin1String("Alternate Invocation") && mode == 4) {
        return i18n("Sample a color from the picture");
    } else if (actionId == QLatin1String("Touch Gestures") && mode == 2) {
        return i18n("Show only the canvas");
    }
    return QString();
}

bool isDragMode(const QString &actionId, int mode)
{
    // These follow the fingers, all others happen once.
    return (actionId == QLatin1String("Pan Canvas") && mode == 0) || actionId == QLatin1String("Zoom and Rotate Canvas")
        || (actionId == QLatin1String("Zoom Canvas") && (mode < 2 || mode == 7 || mode == 8))
        || (actionId == QLatin1String("Rotate Canvas") && mode < 2) || actionId == QLatin1String("Change Primary Setting");
}
}

KisGestureTable::KisGestureTable(QWidget *parent)
    : QWidget(parent)
{
    new QFormLayout(this);
    layout()->setContentsMargins(0, 0, 0, 0);
    reload();
    connect(KisInputProfileManager::instance(), SIGNAL(currentProfileChanged()), SLOT(reload()));
    connect(KisInputProfileManager::instance(), SIGNAL(profilesChanged()), SLOT(reload()));
}

void KisGestureTable::reload()
{
    QFormLayout *form = static_cast<QFormLayout *>(layout());
    while (form->rowCount()) {
        form->removeRow(0);
    }
    KisInputProfileManager *manager = KisInputProfileManager::instance();
    KisInputProfile *profile = manager->currentProfile();
    if (!profile) {
        return;
    }
    using S = KisShortcutConfiguration;
    const QVector<GestureRow> rows {
        {S::OneFingerTap, i18n("Tap, one finger"), false},     {S::TwoFingerTap, i18n("Tap, two fingers"), false},
        {S::ThreeFingerTap, i18n("Tap, three fingers"), false}, {S::FourFingerTap, i18n("Tap, four fingers"), false},
        {S::FiveFingerTap, i18n("Tap, five fingers"), false},   {S::OneFingerHold, i18n("Hold, one finger"), false},
        {S::OneFingerDrag, i18n("Drag, one finger"), true},     {S::TwoFingerDrag, i18n("Drag, two fingers"), true},
        {S::ThreeFingerDrag, i18n("Drag, three fingers"), true}, {S::FourFingerDrag, i18n("Drag, four fingers"), true},
        {S::FiveFingerDrag, i18n("Drag, five fingers"), true}};

    for (const GestureRow &row : rows) {
        QComboBox *combo = new QComboBox(this);
        combo->setMinimumHeight(38);
        combo->setFocusPolicy(Qt::StrongFocus);
        combo->addItem(i18nc("A gesture that does nothing", "Nothing"));

        S *current = nullptr;
        Q_FOREACH (S *shortcut, profile->allShortcuts()) {
            if (shortcut->type() == S::TouchGestureType && shortcut->touchGesture() == row.gesture) {
                current = shortcut;
            }
        }
        Q_FOREACH (KisAbstractInputAction *action, manager->actions()) {
            const QHash<QString, int> modes = action->shortcutIndexes();
            QStringList names = modes.keys();
            names.sort();
            Q_FOREACH (const QString &name, names) {
                const int mode = modes[name];
                const bool isCurrent = current && current->action() == action && int(current->mode()) == mode;
                const bool isUseful = action->id() != QLatin1String("Tool Invocation")
                    && action->id() != QLatin1String("Exposure or Gamma") && isDragMode(action->id(), mode) == row.isDrag;
                if (!isCurrent && !isUseful) {
                    continue;
                }
                const QString plainName = plainGestureName(action->id(), mode);
                const QString text = !plainName.isEmpty()                             ? plainName
                    : action->id() == QLatin1String("Touch Gestures")                ? name
                    : modes.size() == 1                                              ? action->name()
                                                                                     : action->name() + QStringLiteral(": ") + name;
                combo->addItem(text, QVariantList {action->id(), mode});
                if (isCurrent) {
                    combo->setCurrentIndex(combo->count() - 1);
                }
            }
        }
        const int gesture = row.gesture;
        connect(combo, QOverload<int>::of(&QComboBox::activated), this, [this, combo, gesture]() {
            const QVariantList data = combo->currentData().toList();
            setGesture(gesture, data.value(0).toString(), data.value(1).toInt());
        });
        form->addRow(row.text, combo);
    }
}

void KisGestureTable::setGesture(int gesture, const QString &actionId, int mode)
{
    KisInputProfileManager *manager = KisInputProfileManager::instance();
    KisInputProfile *profile = manager->currentProfile();
    Q_FOREACH (KisShortcutConfiguration *shortcut, profile->allShortcuts()) {
        if (shortcut->type() == KisShortcutConfiguration::TouchGestureType && shortcut->touchGesture() == gesture) {
            profile->removeShortcut(shortcut);
        }
    }
    Q_FOREACH (KisAbstractInputAction *action, manager->actions()) {
        if (!actionId.isEmpty() && action->id() == actionId) {
            KisShortcutConfiguration *shortcut = new KisShortcutConfiguration;
            shortcut->setAction(action);
            shortcut->setType(KisShortcutConfiguration::TouchGestureType);
            shortcut->setTouchGesture(KisShortcutConfiguration::TouchGestureAction(gesture));
            shortcut->setMode(mode);
            profile->addShortcut(shortcut);
        }
    }
}
