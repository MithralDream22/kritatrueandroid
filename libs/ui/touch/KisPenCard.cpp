/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisPenCard.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisPaintOpPresetUpdateProxy.h>
#include <brushengine/kis_combo_based_paintop_property.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>
#include <brushengine/kis_slider_based_paintop_property.h>
#include <brushengine/kis_uniform_paintop_property.h>
#include <kis_config.h>
#include <kis_image_config.h>

#include "KisActionCatalog.h"
#include "KisMainWindow.h"
#include "KisPenStore.h"
#include "KisPenTray.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "kis_canvas_resource_provider.h"
#include "widgets/kis_preset_live_preview_view.h"

namespace
{
struct PressureCurve {
    const char *name;
    const char *curve;
};

/// The response of a pen to pressure, in the format of Krita's curves.
const PressureCurve pressureCurves[] = {
    {I18N_NOOP("Soft"), "0,0;0.3,0.55;1,1;"},
    {I18N_NOOP("Normal"), "0,0;1,1;"},
    {I18N_NOOP("Firm"), "0,0;0.65,0.35;1,1;"},
};
}

KisPenCard::KisPenCard(KisMainWindow *window, QWidget *parent)
    : QWidget(parent)
    , m_window(window)
    , m_layout(new QVBoxLayout(this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(8);
    m_state = KisTouch::heading(QString(), this);
    m_state->setWordWrap(true);
    m_layout->addWidget(m_state);
    m_preview = new KisPresetLivePreviewView(this);
    m_preview->resize(300, 84);
    m_preview->setFixedHeight(84);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setup(window->viewManager()->canvasResourceProvider()->resourceManager());
    m_layout->addWidget(m_preview);
    connect(window->viewManager()->canvasResourceProvider(), &KisCanvasResourceProvider::sigPaintOpPresetChanged, this,
            [this]() { QTimer::singleShot(0, this, [this]() { rebuild(); }); });
    connect(KisPenStore::instance(), &KisPenStore::sigChanged, this,
            [this]() { QTimer::singleShot(0, this, [this]() { rebuild(); }); });
    rebuild();
}

KisPenCard::~KisPenCard()
{
}

void KisPenCard::rebuild()
{
    m_connections.clear();
    m_properties.clear();
    if (m_content) {
        m_content->hide();
        m_content->deleteLater();
        m_content = nullptr;
    }

    m_preset = m_window->viewManager()->canvasResourceProvider()->currentPreset();
    m_preview->setVisible(m_preset);
    if (!m_preset) {
        m_state->setText(i18n("Open a picture to change the pen."));
        return;
    }
    m_preview->setCurrentPreset(m_preset);

    QVBoxLayout *content = nullptr;
    QScrollArea *area = KisTouch::scrollArea(this, &content);
    content->setSpacing(8);
    content->setContentsMargins(0, 0, 8, 0);
    m_content = area;
    m_layout->addWidget(area, 1);
    QWidget *page = area->widget();

    // Whatever the pen can have adjusted quickly: size, opacity and flow first, then its own settings.
    m_properties = m_preset->uniformProperties();
    std::stable_sort(m_properties.begin(), m_properties.end(),
                     [](KisUniformPaintOpPropertySP a, KisUniformPaintOpPropertySP b) {
        static const QStringList order {"size", "paintop_size", "paintop_opacity", "paintop_flow"};
        auto rank = [](const QString &id) { return order.contains(id) ? order.indexOf(id) : order.size(); };
        return rank(a->id()) < rank(b->id());
    });
    QHBoxLayout *switches = nullptr;
    Q_FOREACH (KisUniformPaintOpPropertySP property, m_properties) {
        if (!property->isVisible()) {
            continue;
        }
        KisUniformPaintOpProperty *raw = property.data();
        property->requestReadValue();

        if (property->type() == KisUniformPaintOpProperty::Bool) {
            if (!switches || switches->count() == 2) {
                switches = new QHBoxLayout;
                switches->setSpacing(6);
                content->addLayout(switches);
            }
            QToolButton *button = KisTouch::textButton(property->name(), page);
            button->setCheckable(true);
            button->setChecked(property->value().toBool());
            button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            connect(button, &QToolButton::clicked, raw, [raw](bool on) { raw->setValue(on); });
            connect(raw, &KisUniformPaintOpProperty::valueChanged, button,
                    [button](const QVariant &value) { button->setChecked(value.toBool()); });
            switches->addWidget(button, 1);
        } else if (property->type() == KisUniformPaintOpProperty::Combo) {
            KisComboBasedPaintOpProperty *combo = dynamic_cast<KisComboBasedPaintOpProperty *>(raw);
            if (!combo) {
                continue;
            }
            const QList<QString> items = combo->items();
            QToolButton *button = KisTouch::textButton(QString(), page);
            button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            auto showValue = [button, items, raw](const QVariant &value) {
                button->setText(raw->name() + QStringLiteral(": ") + items.value(value.toInt()));
            };
            showValue(raw->value());
            connect(raw, &KisUniformPaintOpProperty::valueChanged, button, showValue);
            connect(button, &QToolButton::clicked, raw, [button, items, raw]() {
                QMenu menu(button);
                menu.setStyleSheet(KisTouch::menuStyleSheet(button->palette()));
                for (int i = 0; i < items.size(); i++) {
                    QAction *action = menu.addAction(items[i]);
                    action->setCheckable(true);
                    action->setChecked(raw->value().toInt() == i);
                    connect(action, &QAction::triggered, raw, [raw, i]() { raw->setValue(i); });
                }
                menu.exec(button->mapToGlobal(QPoint(0, button->height())));
            });
            content->addWidget(button);
        } else {
            qreal factor = 1.0;
            KisTouchSlider *slider = new KisTouchSlider(property->name(), Qt::Horizontal, page);
            if (auto *range = dynamic_cast<KisDoubleSliderBasedPaintOpProperty *>(raw)) {
                qreal maximum = range->max();
                if (property->id().contains("size")) {
                    maximum = qMin(maximum, qreal(KisImageConfig(true).maxBrushSize()));
                }
                const bool isShare = range->min() >= 0.0 && qFuzzyCompare(maximum, 1.0) && range->suffix().isEmpty();
                factor = isShare ? 100.0 : 1.0;
                slider->setRange(range->min() * factor, maximum * factor, isShare ? 0 : range->decimals(),
                                 qMax(1.0, range->exponentRatio()));
                slider->setSuffix(isShare ? QStringLiteral("%") : range->suffix());
            } else if (auto *range = dynamic_cast<KisIntSliderBasedPaintOpProperty *>(raw)) {
                slider->setRange(range->min(), range->max(), 0, qMax(1.0, range->exponentRatio()));
                slider->setSuffix(range->suffix());
            } else {
                slider->setRange(0, 100, 0);
            }
            slider->setValue(raw->value().toReal() * factor);
            const bool isInt = property->type() == KisUniformPaintOpProperty::Int;
            connect(slider, &KisTouchSlider::valueChanged, raw, [raw, isInt, factor](qreal value) {
                raw->setValue(isInt ? QVariant(qRound(value)) : QVariant(value / factor));
            });
            connect(raw, &KisUniformPaintOpProperty::valueChanged, slider,
                    [slider, factor](const QVariant &value) { slider->setValue(value.toReal() * factor); });
            content->addWidget(slider);
        }
    }

    addPressure(content, m_preset);
    content->addStretch();

    QToolButton *editor = KisTouch::textButton(i18n("Every setting"), page);
    editor->setToolTip(i18n("Open the brush editor"));
    editor->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect(editor, &QToolButton::clicked, this, [this]() {
        KisMainWindow *window = m_window;
        Q_EMIT closeRequested();
        QTimer::singleShot(0, window, [window]() { KisActionCatalog::run(window, "show_brush_editor"); });
    });
    content->insertWidget(content->count() - 1, editor);

    m_connections.addConnection(m_preset->updateProxy(), &KisPaintOpPresetUpdateProxy::sigSettingsChanged, this,
                                &KisPenCard::updateChanged);
    updateChanged();
}

void KisPenCard::addPressure(QVBoxLayout *layout, KisPaintOpPresetSP preset)
{
    struct Target { const char *id; const char *name; };
    static const Target targets[] = {
        {"Size", I18N_NOOP("Size")}, {"Opacity", I18N_NOOP("Opacity")}, {"Flow", I18N_NOOP("Flow")}};

    QHBoxLayout *row = new QHBoxLayout;
    row->setSpacing(6);
    QStringList ids;
    for (const Target &target : targets) {
        const QString key = QStringLiteral("Pressure") + target.id;
        if (!preset->settings()->hasProperty(key)) {
            continue; // this kind of brush doesn't have it
        }
        ids << target.id;
        QToolButton *button = KisTouch::textButton(i18n(target.name), layout->parentWidget());
        button->setCheckable(true);
        button->setChecked(preset->settings()->getBool(key));
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect(button, &QToolButton::clicked, this, [preset, key](bool on) {
            KisPaintOpPreset::UpdatedPostponer postponer(preset);
            preset->settings()->setProperty(key, on);
        });
        row->addWidget(button, 1);
    }
    if (ids.isEmpty()) {
        delete row;
        return;
    }
    layout->addWidget(KisTouch::note(i18n("Pressing harder changes"), layout->parentWidget()));
    layout->addLayout(row);

    layout->addWidget(KisTouch::note(i18n("How the pen reacts to pressure"), layout->parentWidget()));
    QHBoxLayout *curves = new QHBoxLayout;
    curves->setSpacing(6);
    QButtonGroup *group = new QButtonGroup(layout->parentWidget());
    const QString current = preset->settings()->getString(ids.first() + "commonCurve");
    for (const PressureCurve &curve : pressureCurves) {
        QToolButton *button = KisTouch::textButton(i18n(curve.name), layout->parentWidget());
        button->setCheckable(true);
        button->setChecked(current == QLatin1String(curve.curve));
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        group->addButton(button);
        const QString value = QLatin1String(curve.curve);
        connect(button, &QToolButton::clicked, this, [preset, ids, value]() {
            KisPaintOpPreset::UpdatedPostponer postponer(preset);
            Q_FOREACH (const QString &id, ids) {
                preset->settings()->setProperty(id + "UseCurve", true);
                preset->settings()->setProperty(id + "UseSameCurve", true);
                preset->settings()->setProperty(id + "commonCurve", value);
            }
        });
        curves->addWidget(button, 1);
    }
    layout->addLayout(curves);
}

void KisPenCard::updateChanged()
{
    if (!m_preset) {
        return;
    }
    const QString name = m_preset->name();
    QString text = KisPenStore::displayName(KisPenStore::instance()->penOf(name));
    if (KisPenStore::instance()->variants(name).size() > 1) {
        text += QStringLiteral(", ") + KisPenStore::instance()->variantLabel(name);
    }
    m_state->setText(m_preset->isDirty() ? i18nc("Name of a pen", "%1 (changed)", text) : text);
    if (isVisible()) {
        m_preview->requestUpdateStroke();
    }
}

void KisPenCard::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    updateChanged();
}
