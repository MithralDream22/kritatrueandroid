/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPenTray.h"

#include <QAbstractButton>
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>

#include <klocalizedstring.h>

#include <KisKineticScroller.h>
#include <KisPaintOpPresetUpdateProxy.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisResourceUserOperations.h>
#include <KoResourceServer.h>
#include <brushengine/kis_paintop_preset.h>
#include <kis_icon_utils.h>
#include <kis_signal_compressor.h>

#include "KisActionCatalog.h"
#include "KisMainWindow.h"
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
    KisPenButton(const QString &pen, QWidget *parent)
        : QAbstractButton(parent)
        , m_pen(pen)
    {
        setCheckable(true);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(76, 74);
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

        const int side = 48;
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
        {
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
    bool m_changed {false};
};

KisPenTray::KisPenTray(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
    , m_rebuildCompressor(new KisSignalCompressor(50, KisSignalCompressor::POSTPONE, this))
{
    setCursor(Qt::ArrowCursor);
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    // Scrolls when there are more pens than room
    QScrollArea *area = new QScrollArea(this);
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFocusPolicy(Qt::NoFocus);
    QWidget *content = new QWidget(area);
    m_pens = new QHBoxLayout(content);
    m_pens->setContentsMargins(0, 0, 0, 0);
    m_pens->setSpacing(2);
    area->setWidget(content);
    KisKineticScroller::createPreconfiguredScroller(area);
    layout->addWidget(area);

    connect(m_rebuildCompressor, SIGNAL(timeout()), SLOT(rebuild()));
    connect(KisPenStore::instance(), SIGNAL(sigChanged()), m_rebuildCompressor, SLOT(start()));
    connect(window->viewManager()->canvasResourceProvider(), SIGNAL(sigPaintOpPresetChanged(KisPaintOpPresetSP)),
            SLOT(slotPresetChanged()));
    rebuild();
}

KisPenTray::~KisPenTray()
{
}

QStringList KisPenTray::shownPens(KisMainWindow *window)
{
    QStringList names = KisPenStore::instance()->pens();
    if (names.isEmpty() && window->viewManager()->paintOpBox()) {
        // Until the user picks their own pens, show the ones of the radial menu.
        names = window->viewManager()->paintOpBox()->favoriteResourcesManager()->favoritePresetNamesList().toList();
    }
    return names;
}

QSize KisPenTray::sizeFor(int width) const
{
    const int wanted = 12 + m_buttons.size() * 76 + qMax(0, m_buttons.size() - 1) * m_pens->spacing();
    return QSize(qMin(width, wanted), 86);
}

void KisPenTray::rebuild()
{
    KisTouch::clearLayout(m_pens);
    m_buttons.clear();
    Q_FOREACH (const QString &name, shownPens(m_window)) {
        if (!KisPenStore::preset(name)) {
            continue;
        }
        KisPenButton *button = new KisPenButton(name, m_pens->parentWidget());
        connect(button, &QAbstractButton::clicked, this, [this, name]() {
            KisPaintOpPresetSP preset = m_window->viewManager()->canvasResourceProvider()->currentPreset();
            if (preset && KisPenStore::instance()->penOf(preset->name()) == name) {
                Q_EMIT sigSettingsWanted();
            } else {
                selectPen(m_window, KisPenStore::instance()->lastVariant(name));
            }
            updateState();
        });
        new KisTouchLongPress(button, [this, name, button]() { openPenMenu(m_window, name, true, button); });
        m_pens->addWidget(button);
        m_buttons << button;
    }
    m_pens->addStretch();
    slotPresetChanged();
    Q_EMIT sigSizeChanged();
}

void KisPenTray::slotPresetChanged()
{
    m_presetConnections.clear();
    KisPaintOpPresetSP preset = m_window->viewManager()->canvasResourceProvider()->currentPreset();
    if (preset) {
        m_presetConnections.addConnection(preset->updateProxy(), SIGNAL(sigSettingsChanged()), this, SLOT(updateState()));
        KisPenStore::instance()->setUsed(preset->name());
    }
    updateState();
}

void KisPenTray::updateState()
{
    KisPaintOpPresetSP preset = m_window->viewManager()->canvasResourceProvider()->currentPreset();
    const QString pen = preset ? KisPenStore::instance()->penOf(preset->name()) : QString();
    Q_FOREACH (KisPenButton *button, m_buttons) {
        const bool isCurrent = button->pen() == pen;
        button->refresh();
        button->setChecked(isCurrent);
        button->setChanged(isCurrent && preset->isDirty());
    }
}

void KisPenTray::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor window = palette().color(QPalette::Window);
    painter.setPen(KisTouch::mix(window, palette().color(QPalette::WindowText), 0.18));
    painter.setBrush(window);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 16, 16);
}

void KisPenTray::mousePressEvent(QMouseEvent *event)
{
    event->accept(); // don't draw underneath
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

namespace
{
/// Saves a copy of @p preset as a variant. @return the copy's name, or nothing if that failed.
QString addVariantPreset(KisMainWindow *window, KisPaintOpPresetSP preset, const QString &pen, const QString &label)
{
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
    return KisResourceUserOperations::addResourceWithUserInput(window, variant) ? name : QString();
}

bool setPresetActive(KisPaintOpPresetSP preset, bool active)
{
    KisResourceModel model(ResourceType::PaintOpPresets);
    model.setResourceFilter(KisResourceModel::ShowAllResources);
    return model.setResourceActive(model.indexForResource(preset), active);
}
}

void KisPenTray::openVariantMenu(KisMainWindow *window, const QString &variant, QWidget *anchor)
{
    KisPenStore *store = KisPenStore::instance();
    const QString pen = store->penOf(variant);
    const QString label = store->variantLabel(variant);
    KisPaintOpPresetSP preset = KisPenStore::preset(variant);
    if (!preset) {
        return;
    }
    const int index = store->variants(pen).indexOf(variant);

    // Taking away the pen in use means going back to its original
    auto leave = [=]() {
        KisPaintOpPresetSP current = window->viewManager()->canvasResourceProvider()->currentPreset();
        const bool inUse = current && current->name() == variant;
        if (inUse) {
            selectPen(window, pen);
        }
        return inUse;
    };

    QMenu menu(window);
    menu.setStyleSheet(KisTouch::menuStyleSheet(window->palette()));
    menu.setProperty("touchTitle", label);
    if (store->isOwnVariant(variant)) {
        connect(menu.addAction(KisIconUtils::loadIcon("touch-edit"), i18n("Rename")), &QAction::triggered, store, [=]() {
            kisTouchAskForText(window, i18n("Rename %1", label), label, i18n("Rename"), [=](const QString &text) {
                if (text == label) {
                    return;
                }
                const QString name = KisPenStore::variantName(pen, text);
                if (KisResourceUserOperations::renameResourceWithUserInput(window, preset, name)) {
                    store->renameVariant(variant, name);
                }
            });
        });
    }
    connect(menu.addAction(KisIconUtils::loadIcon("touch-duplicate"), i18n("Duplicate")), &QAction::triggered, store, [=]() {
        const QString name = addVariantPreset(window, preset, pen, i18nc("Name of a copied variant of a pen", "%1 copy", label));
        if (!name.isEmpty()) {
            store->addVariant(pen, name);
            selectPen(window, name);
        }
    });
    if (store->isOwnVariant(variant)) {
        connect(menu.addAction(KisIconUtils::loadIcon("touch-trash"), i18n("Delete variant")), &QAction::triggered, store, [=]() {
            const bool inUse = leave();
            if (!setPresetActive(preset, false)) {
                return;
            }
            store->removeVariant(variant);
            kisTouchOfferUndo(window, i18n("\"%1\" deleted", label), [=]() {
                setPresetActive(preset, true);
                store->insertVariant(pen, variant, index);
                if (inUse) {
                    selectPen(window, variant);
                }
            });
        });
    } else if (variant != pen) {
        // A pen of Krita's or the user's that was joined with this one is only let go
        connect(menu.addAction(KisIconUtils::loadIcon("touch-trash"), i18n("Take out of this pen")), &QAction::triggered, store, [=]() {
            leave();
            store->removeVariant(variant);
            kisTouchOfferUndo(window, i18n("\"%1\" taken out", label), [=]() { store->insertVariant(pen, variant, index); });
        });
    }
    menu.exec(anchor->mapToGlobal(QPoint(anchor->width() + 4, 0)));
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
        const QString name = addVariantPreset(window, preset, pen, label);
        if (name.isEmpty()) {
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

void KisPenTray::openPenMenu(KisMainWindow *window, const QString &pen, bool horizontal, QWidget *anchor)
{
    KisPenStore *store = KisPenStore::instance();
    if (store->pens().isEmpty()) {
        store->setPens(shownPens(window)); // from here on they are the user's own
    }
    const QStringList pens = store->pens();
    const int position = pens.indexOf(pen);

    QMenu menu(window);
    menu.setStyleSheet(KisTouch::menuStyleSheet(window->palette()));
    menu.setProperty("touchTitle", KisPenStore::displayName(pen));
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
    connect(menu.addAction(i18n("Take out of my pens")), &QAction::triggered, store, [=]() { store->removePen(pen); });
    menu.exec(anchor->mapToGlobal(QPoint(0, horizontal ? -menu.sizeHint().height() : anchor->height())));
}
