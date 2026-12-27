/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPensPanel.h"

#include <cmath>

#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisPaintOpPresetUpdateProxy.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>
#include <kis_icon_utils.h>
#include <kis_signal_compressor.h>

#include "KisMainWindow.h"
#include "KisPenCard.h"
#include "KisPenLibrary.h"
#include "KisPenStore.h"
#include "KisPenTray.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "kis_canvas_resource_provider.h"

namespace
{
/// A line as thick and as see-through as the pen's, so that variants can be told apart at a glance.
QImage strokePicture(qreal size, qreal opacity, qreal ratio)
{
    const QSizeF area(92, 38);
    QImage image((area * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(QColor(0xdc, 0xdc, 0xdc));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath line(QPointF(8, 26));
    line.cubicTo(QPointF(32, 2), QPointF(56, 42), QPointF(84, 12));
    // Large brushes would fill everything
    const qreal thickness = qBound(1.0, std::pow(size, 0.55), 22.0);
    QPainterPath shape;
    shape.setFillRule(Qt::WindingFill);
    const int steps = 80;
    for (int i = 0; i <= steps; i++) {
        const qreal t = qreal(i) / steps;
        const qreal radius = qMax(0.35, thickness / 2.0 * std::sin(M_PI * (0.08 + 0.84 * t)));
        shape.addEllipse(line.pointAtPercent(t), radius, radius);
    }
    painter.setPen(Qt::NoPen);
    painter.setOpacity(qBound(0.1, opacity, 1.0));
    painter.fillPath(shape.simplified(), QColor(0x14, 0x14, 0x14));
    return image;
}

QString sizeText(qreal size, qreal opacity)
{
    return i18nc("Size and opacity of a pen", "%1 px, %2%", QString::number(size, 'f', size < 10 && size != qRound(size) ? 1 : 0),
                 qRound(opacity * 100));
}
}

KisPensPanel::KisPensPanel(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
    , m_rebuildCompressor(new KisSignalCompressor(50, KisSignalCompressor::POSTPONE, this))
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    m_list = new QWidget(this);
    QVBoxLayout *listLayout = new QVBoxLayout(m_list);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->setSpacing(6);
    listLayout->addWidget(KisTouch::scrollArea(m_list, &m_rows), 1);
    m_rows->setSpacing(4);

    m_changes = new QWidget(m_list);
    QHBoxLayout *changes = new QHBoxLayout(m_changes);
    changes->setContentsMargins(4, 0, 4, 0);
    changes->setSpacing(6);
    QToolButton *undo = KisTouch::textButton(i18n("Undo changes"), m_changes);
    connect(undo, &QToolButton::clicked, this, [this]() { KisPenTray::undoChanges(m_window); });
    QToolButton *save = KisTouch::textButton(i18n("Save to pen"), m_changes, true);
    connect(save, &QToolButton::clicked, this, [this]() {
        KisPenTray::saveCurrentPen(m_window);
        updateState();
    });
    QToolButton *library = KisTouch::textButton(i18n("All pens"), m_list);
    connect(library, &QToolButton::clicked, this, [this]() { KisPenLibrary::open(m_window); });
    for (QToolButton *button : {undo, save, library}) {
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }
    changes->addWidget(undo, 1);
    changes->addWidget(save, 1);
    listLayout->addWidget(m_changes);
    listLayout->addWidget(library);
    layout->addWidget(m_list, 1);

    m_settingsArea = new QWidget(this);
    QVBoxLayout *settings = new QVBoxLayout(m_settingsArea);
    settings->setContentsMargins(0, 0, 0, 0);
    m_back = KisTouch::textButton(i18n("Back to the pens"), m_settingsArea);
    m_back->setIcon(KisIconUtils::loadIcon("touch-left"));
    m_back->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_back, &QToolButton::clicked, this, [this]() { showSettings(false); });
    settings->addWidget(m_back);
    layout->addWidget(m_settingsArea, 1);
    m_settingsArea->hide();

    connect(m_rebuildCompressor, SIGNAL(timeout()), SLOT(rebuild()));
    connect(KisPenStore::instance(), SIGNAL(sigChanged()), m_rebuildCompressor, SLOT(start()));
    connect(window->viewManager()->canvasResourceProvider(), SIGNAL(sigPaintOpPresetChanged(KisPaintOpPresetSP)),
            SLOT(slotPresetChanged()));
    rebuild();
    slotPresetChanged();
}

void KisPensPanel::showSettings(bool shown)
{
    m_settingsShown = shown;
    if (shown && !m_card) {
        m_card = new KisPenCard(m_window, m_settingsArea);
        m_settingsArea->layout()->addWidget(m_card);
        connect(m_card, &KisPenCard::closeRequested, this, &KisPensPanel::sigDone);
    }
    if (m_settingsButton) {
        m_settingsButton->setChecked(shown);
    }
    Q_EMIT sigWideWanted(shown);
    arrange();
}

void KisPensPanel::arrange()
{
    // Side by side if there is room for both
    const bool both = width() >= 520;
    m_settingsArea->setVisible(m_settingsShown);
    m_list->setVisible(!m_settingsShown || both);
    m_back->setVisible(!both);
}

void KisPensPanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    arrange();
}

void KisPensPanel::rebuild()
{
    KisPenStore *store = KisPenStore::instance();
    QScrollArea *area = m_list->findChild<QScrollArea *>();
    const int scrolled = area->verticalScrollBar()->value();
    KisTouch::clearLayout(m_rows);
    m_currentPen = m_currentVariant = nullptr;
    m_settingsButton = nullptr;
    QWidget *page = m_rows->parentWidget();

    KisPaintOpPresetSP current = m_window->viewManager()->canvasResourceProvider()->currentPreset();
    const QString currentName = current ? current->name() : QString();
    const QString currentPen = store->penOf(currentName);

    QStringList pens = KisPenTray::shownPens(m_window);
    const bool stranger = current && !pens.contains(currentPen);
    if (stranger) {
        pens.prepend(currentPen); // in use, but not among the user's own
    }
    Q_FOREACH (const QString &pen, pens) {
        KisPaintOpPresetSP preset = KisPenStore::preset(store->lastVariant(pen));
        if (!preset) {
            continue;
        }
        const QStringList variants = store->variants(pen);
        KisTouchRow *row = new KisTouchRow(KisPenStore::displayName(pen), page);
        row->setPicture(preset->image(), QSize(42, 42));
        row->setDetail(variants.size() > 1 ? i18np("%1 variant", "%1 variants", variants.size()) : QString());
        row->setCheckable(true);
        const bool isCurrent = pen == currentPen;
        row->setChecked(isCurrent);
        connect(row, &QAbstractButton::clicked, this, [this, pen, row, isCurrent]() {
            row->setChecked(isCurrent); // until the pen has really changed
            if (isCurrent) {
                showSettings(!m_settingsShown);
            } else {
                KisPenTray::selectPen(m_window, KisPenStore::instance()->lastVariant(pen));
            }
        });
        new KisTouchLongPress(row, [this, pen, row]() { KisPenTray::openPenMenu(m_window, pen, false, row); });
        m_rows->addWidget(row);
        if (!isCurrent) {
            continue;
        }

        m_currentPen = row;
        if (stranger) {
            QToolButton *keep = KisTouch::textButton(i18n("Add to my pens"), page);
            keep->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            connect(keep, &QToolButton::clicked, store, [this, store, pen]() {
                store->setPens(KisPenTray::shownPens(m_window) + QStringList {pen});
            });
            m_rows->addWidget(keep);
        }
        Q_FOREACH (const QString &variant, variants) {
            KisPaintOpPresetSP variantPreset = KisPenStore::preset(variant);
            if (!variantPreset || variants.size() < 2) {
                continue;
            }
            KisTouchRow *variantRow = new KisTouchRow(store->variantLabel(variant), page);
            variantRow->setIndent(12);
            variantRow->setCheckable(true);
            variantRow->setChecked(variant == currentName);
            const qreal size = variantPreset->settings()->paintOpSize();
            const qreal opacity = variantPreset->settings()->paintOpOpacity();
            variantRow->setPicture(strokePicture(size, opacity, devicePixelRatioF()), QSize(92, 38));
            variantRow->setNote(sizeText(size, opacity));
            connect(variantRow, &QAbstractButton::clicked, this, [this, variant, variantRow, currentName]() {
                variantRow->setChecked(variant == currentName);
                KisPenTray::selectPen(m_window, variant);
            });
            variantRow->setCard(true);
            QToolButton *more = KisTouch::iconButton("touch-more", i18n("Rename, duplicate or delete"), variantRow);
            variantRow->setButton(more);
            connect(more, &QToolButton::clicked, this, [this, variant, more]() {
                KisPenTray::openVariantMenu(m_window, variant, more);
            });
            new KisTouchLongPress(variantRow, [this, variant, more]() { KisPenTray::openVariantMenu(m_window, variant, more); });
            m_rows->addWidget(variantRow);
            if (variant == currentName) {
                m_currentVariant = variantRow;
            }
        }
        QHBoxLayout *actions = new QHBoxLayout;
        actions->setContentsMargins(12, 2, 0, 8);
        actions->setSpacing(6);
        QToolButton *add = KisTouch::textButton(i18n("New variant"), page);
        add->setToolTip(i18n("Keep the current settings as another variant of this pen"));
        connect(add, &QToolButton::clicked, this, [this]() { KisPenTray::saveAsVariant(m_window); });
        m_settingsButton = KisTouch::textButton(i18n("Settings"), page);
        m_settingsButton->setCheckable(true);
        m_settingsButton->setChecked(m_settingsShown);
        connect(m_settingsButton, &QToolButton::clicked, this, [this](bool on) { showSettings(on); });
        for (QToolButton *button : {add, m_settingsButton}) {
            button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            actions->addWidget(button, 1);
        }
        m_rows->addLayout(actions);
    }
    m_rows->addStretch();
    m_rows->activate();
    area->verticalScrollBar()->setValue(scrolled);
    updateState();
}

void KisPensPanel::slotPresetChanged()
{
    m_presetConnections.clear();
    KisPaintOpPresetSP preset = m_window->viewManager()->canvasResourceProvider()->currentPreset();
    if (preset) {
        KisPenStore::instance()->setUsed(preset->name());
        m_presetConnections.addConnection(preset->updateProxy(), SIGNAL(sigSettingsChanged()), this, SLOT(updateState()));
    }
    m_rebuildCompressor->start();
}

void KisPensPanel::updateState()
{
    KisPaintOpPresetSP preset = m_window->viewManager()->canvasResourceProvider()->currentPreset();
    const bool changed = preset && preset->isDirty();
    m_changes->setVisible(changed);
    if (m_currentPen) {
        m_currentPen->setChanged(changed);
    }
    if (m_currentVariant && preset) {
        const qreal size = preset->settings()->paintOpSize();
        const qreal opacity = preset->settings()->paintOpOpacity();
        m_currentVariant->setPicture(strokePicture(size, opacity, devicePixelRatioF()), QSize(92, 38));
        m_currentVariant->setNote(sizeText(size, opacity));
        m_currentVariant->setChanged(changed);
    }
}
