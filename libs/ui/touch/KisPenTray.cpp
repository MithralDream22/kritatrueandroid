/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPenTray.h"

#include <QAbstractButton>
#include <QBoxLayout>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QToolButton>

#include <klocalizedstring.h>

#include <KisKineticScroller.h>
#include <KisResourceUserOperations.h>
#include <KoResourceServer.h>
#include <brushengine/kis_paintop_preset.h>
#include <kis_signal_compressor.h>

#include "KisActionCatalog.h"
#include "KisMainWindow.h"
#include "KisPenCard.h"
#include "KisPenLibrary.h"
#include "KisPenStore.h"
#include "KisResourceServerProvider.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "kis_canvas_resource_provider.h"
#include "kis_favorite_resource_manager.h"
#include "kis_paintop_box.h"

/// One pen of the tray: its picture and name, a mark for changes and for variants.
class KisPenButton : public QAbstractButton
{
public:
    KisPenButton(const QString &pen, bool showName, QWidget *parent)
        : QAbstractButton(parent)
        , m_pen(pen)
        , m_showName(showName)
    {
        setCheckable(true);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(showName ? QSize(92, 74) : QSize(68, 62));
        refresh();
    }

    QString pen() const { return m_pen; }

    void refresh()
    {
        KisPenStore *store = KisPenStore::instance();
        const QString shown = store->lastVariant(m_pen);
        if (KisPaintOpPresetSP preset = KisPenStore::preset(shown)) {
            m_image = preset->image();
        }
        m_name = KisPenStore::displayName(m_pen);
        m_variantCount = store->variants(m_pen).size();
        QString toolTip = m_name;
        if (shown != m_pen) {
            toolTip += QStringLiteral(" · ") + store->variantLabel(shown);
        }
        setToolTip(toolTip);
        setAccessibleName(toolTip);
        update();
    }

    void setChanged(bool changed)
    {
        if (m_changed != changed) {
            m_changed = changed;
            update();
        }
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const QColor window = palette().color(QPalette::Window);
        QColor text = palette().color(QPalette::WindowText);
        const QColor accent = palette().color(QPalette::Highlight);

        if (isChecked() || isDown() || underMouse()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(isChecked() ? accent : KisTouch::mix(window, text, 0.1));
            painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 12, 12);
        }
        if (isChecked()) {
            text = palette().color(QPalette::HighlightedText);
        }

        const int side = m_showName ? 48 : 52;
        const QRectF imageRect((width() - side) / 2.0, 5, side, side);
        QPainterPath clip;
        clip.addRoundedRect(imageRect, 8, 8);
        painter.save();
        painter.setClipPath(clip);
        painter.fillRect(imageRect, Qt::white);
        painter.drawImage(imageRect, m_image);
        painter.restore();

        if (m_variantCount > 1) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(text);
            const int dots = qMin(m_variantCount, 4);
            for (int i = 0; i < dots; i++) {
                painter.drawEllipse(QPointF(imageRect.right() + 6, imageRect.bottom() - 4 - i * 7), 2, 2);
            }
        }
        if (m_changed) {
            painter.setPen(QPen(window, 1.5));
            painter.setBrush(KisTouch::changedColor());
            painter.drawEllipse(QPointF(imageRect.right() - 1, imageRect.top() + 2), 5.5, 5.5);
        }
        if (m_showName) {
            QFont small = font();
            small.setPointSizeF(font().pointSizeF() * 0.8);
            painter.setFont(small);
            painter.setPen(text);
            const QRect nameRect(4, int(imageRect.bottom()) + 1, width() - 8, height() - int(imageRect.bottom()) - 3);
            painter.drawText(nameRect, Qt::AlignCenter,
                             painter.fontMetrics().elidedText(m_name, Qt::ElideRight, nameRect.width()));
        }
    }

private:
    QString m_pen;
    QString m_name;
    QImage m_image;
    int m_variantCount {1};
    bool m_showName;
    bool m_changed {false};
};

namespace
{
/// A row or column of buttons that scrolls when it gets too long.
QScrollArea *buttonStrip(Qt::Orientation orientation, QBoxLayout **content, QWidget *parent)
{
    QScrollArea *area = new QScrollArea(parent);
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFocusPolicy(Qt::NoFocus);
    QWidget *widget = new QWidget(area);
    *content = new QBoxLayout(orientation == Qt::Horizontal ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom, widget);
    (*content)->setContentsMargins(0, 0, 0, 0);
    (*content)->setSpacing(4);
    area->setWidget(widget);
    KisKineticScroller::createPreconfiguredScroller(area);
    return area;
}
}

KisPenTray::KisPenTray(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
    , m_layout(new QBoxLayout(QBoxLayout::TopToBottom, this))
    , m_rebuildCompressor(new KisSignalCompressor(50, KisSignalCompressor::POSTPONE, this))
{
    setObjectName("touchBar");
    setAttribute(Qt::WA_StyledBackground);

    connect(m_rebuildCompressor, SIGNAL(timeout()), SLOT(rebuild()));
    connect(KisPenStore::instance(), SIGNAL(sigChanged()), m_rebuildCompressor, SLOT(start()));
    connect(window->viewManager()->canvasResourceProvider(), SIGNAL(sigPaintOpPresetChanged(KisPaintOpPresetSP)),
            SLOT(slotPresetChanged()));
    rebuild();
}

KisPenTray::~KisPenTray()
{
}

KisPaintOpPresetSP KisPenTray::currentPreset() const
{
    return m_window->viewManager()->canvasResourceProvider()->currentPreset();
}

void KisPenTray::setOrientation(Qt::Orientation orientation)
{
    if (m_orientation != orientation) {
        m_orientation = orientation;
        rebuild();
    }
}

void KisPenTray::rebuild()
{
    KisPenStore *store = KisPenStore::instance();
    const bool horizontal = m_orientation == Qt::Horizontal;

    KisTouch::clearLayout(m_layout);
    m_buttons.clear();
    m_variantButtons.clear();
    m_undoButton = m_saveButton = m_settingsButton = nullptr;

    m_layout->setContentsMargins(horizontal ? QMargins(10, 6, 10, 6) : QMargins(6, 8, 6, 8));
    m_layout->setSpacing(6);

    KisPaintOpPresetSP preset = currentPreset();
    const QString current = preset ? preset->name() : QString();
    m_shownPen = store->penOf(current);

    if (horizontal) {
        setMinimumWidth(0);
        setMaximumWidth(QWIDGETSIZE_MAX);

        QHBoxLayout *top = new QHBoxLayout;
        top->setSpacing(6);
        QBoxLayout *chips = nullptr;
        QScrollArea *chipArea = buttonStrip(Qt::Horizontal, &chips, this);
        chipArea->setFixedHeight(46);
        const QStringList variants = current.isEmpty() ? QStringList() : store->variants(current);
        Q_FOREACH (const QString &variant, variants) {
            QToolButton *chip = KisTouch::textButton(store->variantLabel(variant), chipArea->widget());
            chip->setCheckable(true);
            chip->setProperty("variant", variant);
            connect(chip, &QToolButton::clicked, this, [this, variant]() {
                selectPen(m_window, variant);
                updateState();
            });
            chips->addWidget(chip);
            m_variantButtons << chip;
        }
        QToolButton *add = KisTouch::textButton(i18n("+ Variant"), chipArea->widget());
        add->setToolTip(i18n("Keep the current settings as another variant of this pen"));
        connect(add, &QToolButton::clicked, this, [this]() { saveAsVariant(m_window); });
        chips->addWidget(add);
        chips->addStretch();
        top->addWidget(chipArea, 1);

        m_undoButton = KisTouch::textButton(i18n("Undo changes"), this);
        connect(m_undoButton, &QToolButton::clicked, this, [this]() { undoChanges(m_window); });
        top->addWidget(m_undoButton);
        m_saveButton = KisTouch::textButton(i18n("Save to pen"), this, true);
        connect(m_saveButton, &QToolButton::clicked, this, [this]() { saveCurrentPen(m_window); });
        top->addWidget(m_saveButton);
        m_settingsButton = KisTouch::textButton(i18n("Pen settings"), this);
        connect(m_settingsButton, &QToolButton::clicked, this, &KisPenTray::openPenSettings);
        top->addWidget(m_settingsButton);
        m_layout->addLayout(top);
    }

    QBoxLayout *bottom = new QBoxLayout(horizontal ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    bottom->setSpacing(4);
    QBoxLayout *pens = nullptr;
    QScrollArea *penArea = buttonStrip(m_orientation, &pens, this);
    if (horizontal) {
        penArea->setFixedHeight(76);
    }

    QStringList names = store->pens();
    if (names.isEmpty() && m_window->viewManager()->paintOpBox()) {
        // Until the user picks their own pens, show the ones of the radial menu.
        names = m_window->viewManager()->paintOpBox()->favoriteResourcesManager()->favoritePresetNamesList().toList();
    }
    Q_FOREACH (const QString &name, names) {
        if (!KisPenStore::preset(name)) {
            continue;
        }
        KisPenButton *button = new KisPenButton(name, horizontal, penArea->widget());
        connect(button, &QAbstractButton::clicked, this, [this, name]() {
            KisPaintOpPresetSP preset = currentPreset();
            if (preset && KisPenStore::instance()->penOf(preset->name()) == name) {
                openPenSettings();
            } else {
                selectPen(m_window, KisPenStore::instance()->lastVariant(name));
            }
            updateState();
        });
        new KisTouchLongPress(button, [this, name, button]() { openPenMenu(name, button); });
        pens->addWidget(button, 0, Qt::AlignCenter);
        m_buttons << button;
    }
    pens->addStretch();
    bottom->addWidget(penArea, 1);

    QToolButton *library = KisTouch::iconButton("list-add", i18n("All pens"), this);
    connect(library, &QToolButton::clicked, this, &KisPenTray::openPenLibrary);
    bottom->addWidget(library, 0, Qt::AlignCenter);
    if (!horizontal) {
        m_settingsButton = KisTouch::iconButton("configure-thicker", i18n("Pen settings"), this);
        connect(m_settingsButton, &QToolButton::clicked, this, &KisPenTray::openPenSettings);
        bottom->addWidget(m_settingsButton, 0, Qt::AlignCenter);
        setFixedWidth(82);
    }
    QToolButton *move = KisTouch::iconButton(horizontal ? "sidebaricon" : "arrow-down",
                                             horizontal ? i18n("Move the pens to the side")
                                                        : i18n("Move the pens to the bottom"),
                                             this);
    connect(move, &QToolButton::clicked, this, &KisPenTray::sigMoveRequested);
    bottom->addWidget(move, 0, Qt::AlignCenter);
    m_layout->addLayout(bottom, 1);

    slotPresetChanged();
}

void KisPenTray::slotPresetChanged()
{
    m_presetConnections.clear();
    KisPaintOpPresetSP preset = currentPreset();
    if (preset) {
        KisPenStore *store = KisPenStore::instance();
        m_presetConnections.addConnection(preset->updateProxy(), SIGNAL(sigSettingsChanged()), this, SLOT(updateState()));
        if (store->penOf(preset->name()) != m_shownPen) {
            m_rebuildCompressor->start(); // other variants to show
        }
        store->setUsed(preset->name());
    }
    updateState();
}

void KisPenTray::updateState()
{
    KisPaintOpPresetSP preset = currentPreset();
    const QString name = preset ? preset->name() : QString();
    const QString pen = KisPenStore::instance()->penOf(name);
    const bool changed = preset && preset->isDirty();

    Q_FOREACH (KisPenButton *button, m_buttons) {
        const bool isCurrent = button->pen() == pen;
        button->setChecked(isCurrent);
        button->setChanged(isCurrent && changed);
    }
    Q_FOREACH (QToolButton *chip, m_variantButtons) {
        chip->setChecked(chip->property("variant").toString() == name);
    }
    if (m_undoButton) {
        m_undoButton->setVisible(changed);
        m_saveButton->setVisible(changed);
    }
}

void KisPenTray::selectPen(KisMainWindow *window, const QString &name)
{
    KisPaintOpPresetSP preset = KisPenStore::preset(name);
    if (preset) {
        // Picking up a pen means drawing with it, whatever tool was in use.
        KisActionCatalog::run(window, "KritaShape/KisToolBrush");
        window->viewManager()->paintOpBox()->resourceSelected(preset);
    }
}

void KisPenTray::undoChanges(KisMainWindow *window)
{
    KisActionCatalog::run(window, "reload_preset_action");
}

void KisPenTray::saveCurrentPen(KisMainWindow *window)
{
    KisPaintOpPresetSP preset = window->viewManager()->canvasResourceProvider()->currentPreset();
    if (preset && KisResourceUserOperations::updateResourceWithUserInput(window, preset)) {
        window->viewManager()->paintOpBox()->favoriteResourcesManager()->updateFavoritePresets();
        window->viewManager()->showFloatingMessage(i18n("Saved to %1", KisPenStore::displayName(preset->name())), QIcon());
        Q_EMIT KisPenStore::instance()->sigChanged();
    }
}

void KisPenTray::saveAsVariant(KisMainWindow *window)
{
    KisPaintOpPresetSP preset = window->viewManager()->canvasResourceProvider()->currentPreset();
    if (!preset) {
        return;
    }
    const QString pen = KisPenStore::instance()->penOf(preset->name());
    const QString suggestion = i18nc("Suggested name for a variant of a pen", "%1 px",
                                     qRound(window->viewManager()->canvasResourceProvider()->size()));

    kisTouchAskForText(window, i18n("New variant of %1", KisPenStore::displayName(pen)), suggestion, i18n("Save"),
                       [=](const QString &label) {
        const QString name = KisPenStore::variantName(pen, label);
        KisPaintOpPresetSP variant = preset->clone().dynamicCast<KisPaintOpPreset>();
        variant->setResourceId(-1);
        variant->setName(name);
        QString fileName = name;
        fileName.replace(QLatin1Char(' '), QLatin1Char('_')).replace(QLatin1Char('.'), QLatin1Char('_'));
        fileName.replace(QLatin1Char('/'), QLatin1Char('_')).replace(QChar(0xB7), QLatin1Char('-'));
        variant->setFilename(fileName + variant->defaultFileExtension());
        variant->setImage(preset->image());
        variant->setValid(true);
        variant->setStorageLocation("");
        if (!KisResourceUserOperations::addResourceWithUserInput(window, variant)) {
            return;
        }
        // The changes live on in the variant, the pen itself stays as it was saved.
        if (preset->isDirty() && preset->resourceId() > -1) {
            KisResourceServerProvider::instance()->paintOpPresetServer()->reloadResource(preset);
        }
        KisPenStore::instance()->addVariant(pen, name);
        selectPen(window, name);
    });
}

void KisPenTray::openPenSettings()
{
    QWidget *anchor = m_settingsButton;
    KisPenCard::open(m_window, anchor ? anchor : this);
}

void KisPenTray::openPenLibrary()
{
    KisPenLibrary::open(m_window);
}

void KisPenTray::openPenMenu(const QString &pen, QWidget *anchor)
{
    KisPenStore *store = KisPenStore::instance();
    if (store->pens().isEmpty()) {
        // From here on the tray is the user's own.
        QStringList shown;
        Q_FOREACH (KisPenButton *button, m_buttons) {
            shown << button->pen();
        }
        store->setPens(shown);
    }
    const QStringList pens = store->pens();
    const int position = pens.indexOf(pen);
    const bool horizontal = m_orientation == Qt::Horizontal;

    QMenu menu(this);
    menu.setStyleSheet(KisTouch::menuStyleSheet(palette()));
    menu.addSection(KisPenStore::displayName(pen));
    QAction *back = menu.addAction(horizontal ? i18n("Move left") : i18n("Move up"));
    back->setEnabled(position > 0);
    connect(back, &QAction::triggered, store, [=]() { store->movePen(pen, -1); });
    QAction *forward = menu.addAction(horizontal ? i18n("Move right") : i18n("Move down"));
    forward->setEnabled(position >= 0 && position < pens.size() - 1);
    connect(forward, &QAction::triggered, store, [=]() { store->movePen(pen, 1); });

    QMenu *join = menu.addMenu(i18n("Make it a variant of"));
    Q_FOREACH (const QString &other, pens) {
        if (other != pen) {
            connect(join->addAction(KisPenStore::displayName(other)), &QAction::triggered, store,
                    [=]() { store->addVariant(other, pen); });
        }
    }
    join->setEnabled(!join->isEmpty());
    const QStringList variants = store->variants(pen);
    if (variants.size() > 1) {
        QMenu *split = menu.addMenu(i18n("Make a variant its own pen"));
        Q_FOREACH (const QString &variant, variants.mid(1)) {
            connect(split->addAction(store->variantLabel(variant)), &QAction::triggered, store, [=]() {
                store->removeVariant(variant);
                store->addPen(variant);
            });
        }
    }
    menu.addSeparator();
    connect(menu.addAction(i18n("Take out of the tray")), &QAction::triggered, store, [=]() { store->removePen(pen); });
    menu.exec(anchor->mapToGlobal(QPoint(0, horizontal ? -menu.sizeHint().height() : 0)));
}
