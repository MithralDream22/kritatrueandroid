/*
 *  SPDX-FileCopyrightText: 2026 Krita True Android contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisTouchSideBars.h"

#include <QApplication>
#include <QDockWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QTouchEvent>
#include <QVBoxLayout>
#include <QVariantAnimation>

#include <klocalizedstring.h>

#include <KoCanvasController.h>
#include <KoCanvasResourceProvider.h>
#include <KoCanvasResourcesIds.h>
#include <KoColorDisplayRendererInterface.h>
#include <KoDockWidgetTitleBar.h>
#include <KoDualColorButton.h>
#include <KoToolManager.h>
#include <brushengine/kis_paintop_preset.h>
#include <kis_icon_utils.h>
#include <kis_image_config.h>

#include "KisActionCatalog.h"
#include "KisMainWindow.h"
#include "KisPensPanel.h"
#include "KisSideBarEditor.h"
#include "KisTouchPanels.h"
#include "KisTouchWidgets.h"
#include "KisViewManager.h"
#include "KisWorkspacePanel.h"
#include "canvas/kis_canvas2.h"
#include "canvas/kis_display_color_converter.h"
#include "kis_canvas_resource_provider.h"
#include "kis_config.h"

namespace
{
const int stripWidth = 60;
const int handleWidth = 22;
const char colorDocker[] = "ColorSelectorNg";
const char layerDocker[] = "KisLayerBox";
const char toolDocker[] = "sharedtooldocker";

struct KnownPanel {
    const char *id;
    const char *name; ///< null keeps the docker's own title
    const char *icon;
};

const KnownPanel knownPanels[] = {
    {"menu", I18N_NOOP("Menu"), "touch-menu"},
    {"tools", I18N_NOOP("Tools"), "touch-brush"},
    {"pens", I18N_NOOP("Pens"), "touch-pen"},
    {"workspaces", I18N_NOOP("Workspaces"), "touch-grid"},
    {"references", I18N_NOOP("References"), "touch-image"},
    {"ColorSelectorNg", I18N_NOOP("Color"), "touch-drop"},
    {"KisLayerBox", I18N_NOOP("Layers"), "touch-layers"},
    {"sharedtooldocker", I18N_NOOP("Tool settings"), "touch-tune"},
    {"OverviewDocker", I18N_NOOP("Overview"), "touch-map"},
    {"History", I18N_NOOP("Undo history"), "touch-clock"},
    {"TimelineDocker", nullptr, "touch-film"},
    {"AnimationCurvesDocker", nullptr, "touch-film"},
    {"OnionSkinsDocker", nullptr, "onionOn"},
    {"StoryboardDocker", nullptr, "touch-film"},
    {"PresetDocker", nullptr, "touch-pen"},
    {"PresetHistory", nullptr, "touch-clock"},
    {"BrushHudDocker", nullptr, "touch-tune"},
    {"PaletteDocker", nullptr, "palette-library"},
    {"PatternDocker", nullptr, "pattern"},
    {"HistogramDocker", nullptr, "touch-chart"},
    {"GridDocker", nullptr, "view-grid"},
    {"WideGamutColorSelector", nullptr, "touch-drop"},
    {"ArtisticColorSelector", nullptr, "touch-drop"},
    {"SpecificColorSelector", nullptr, "touch-drop"},
    {"DigitalMixer", nullptr, "touch-drop"},
    {"GamutMask", nullptr, "gamut-mask-on"},
    {"TextProperties", nullptr, "touch-text"},
    {"ToolBox", nullptr, "touch-brush"},
    {"RecorderDocker", nullptr, "media-record"},
    {"Snapshot", nullptr, "snapshot-load"},
};

const char *const ownPanels[] = {"menu", "tools", "pens", "workspaces", "references"};

/// Dockers that are of little use when they are narrow.
bool isWidePanel(const QString &id)
{
    static const QStringList wide {"TimelineDocker", "AnimationCurvesDocker", "StoryboardDocker"};
    return wide.contains(id);
}

bool isColorPanel(const QString &id)
{
    static const QStringList color {"ColorSelectorNg", "WideGamutColorSelector", "ArtisticColorSelector"};
    return color.contains(id);
}

QToolButton *barButton(const char *icon, const QString &toolTip, QWidget *parent)
{
    QToolButton *button = KisTouch::iconButton(QLatin1String(icon), toolTip, parent);
    button->setProperty("iconName", QLatin1String(icon));
    return button;
}

void restyle(QWidget *widget)
{
    widget->setStyleSheet(KisTouch::styleSheet(widget->palette()));
    Q_FOREACH (QToolButton *button, widget->findChildren<QToolButton *>()) {
        const QString icon = button->property("iconName").toString();
        if (!icon.isEmpty()) {
            button->setIcon(KisIconUtils::loadIcon(icon));
        }
    }
}

/// Both colors, with the dialog that has every way to choose one.
QWidget *dualColorButton(KisMainWindow *window, QWidget *parent)
{
    KisCanvasResourceProvider *provider = window->viewManager()->canvasResourceProvider();
    KoDualColorButton *colors = new KoDualColorButton(
        provider, KisDisplayColorConverter::dumbConverterInstance()->displayRendererInterface(), parent, window);
    colors->setPopDialog(true);
    colors->setFixedSize(44, 44);
    colors->setForegroundColor(provider->fgColor());
    colors->setBackgroundColor(provider->bgColor());
    QObject::connect(colors, SIGNAL(foregroundColorChanged(KoColor)), provider, SLOT(slotSetFGColor(KoColor)));
    QObject::connect(colors, SIGNAL(backgroundColorChanged(KoColor)), provider, SLOT(slotSetBGColor(KoColor)));
    QObject::connect(provider, SIGNAL(sigFGColorChanged(KoColor)), colors, SLOT(setForegroundColor(KoColor)));
    QObject::connect(provider, SIGNAL(sigBGColorChanged(KoColor)), colors, SLOT(setBackgroundColor(KoColor)));
    auto updateRenderer = [window, colors]() {
        KisCanvas2 *canvas = window->viewManager()->canvasBase();
        const KisDisplayColorConverter *converter =
            canvas ? canvas->displayColorConverter() : KisDisplayColorConverter::dumbConverterInstance();
        colors->setDisplayRenderer(converter->displayRendererInterface());
    };
    QObject::connect(window->viewManager(), &KisViewManager::viewChanged, colors, updateRenderer);
    updateRenderer();
    return colors;
}

/// One panel in a bar: its name, the buttons for the bar and the panel itself.
class BarSection : public QWidget
{
public:
    BarSection(KisMainWindow *window, bool upper, QWidget *parent)
        : QWidget(parent)
        , m_header(new QWidget(this))
        , m_title(new QLabel(m_header))
    {
        QVBoxLayout *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        m_header->setObjectName("touchBar");
        m_header->setAttribute(Qt::WA_StyledBackground);
        QHBoxLayout *header = new QHBoxLayout(m_header);
        header->setContentsMargins(14, 4, 4, 4);
        header->setSpacing(0);
        m_title->setProperty("touchHeading", true);
        m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        header->addWidget(m_title, 1);
        colors = dualColorButton(window, m_header);
        header->addWidget(colors);
        if (upper) {
            split = barButton("touch-split", i18n("Show a second panel below"), m_header);
            split->setCheckable(true);
            header->addWidget(split);
            pin = barButton("touch-pin", i18n("Keep open beside the picture"), m_header);
            pin->setCheckable(true);
            header->addWidget(pin);
        }
        close = barButton("touch-close", i18n("Close"), m_header);
        header->addWidget(close);
        layout->addWidget(m_header);

        m_body = new QVBoxLayout;
        m_body->setContentsMargins(6, 0, 6, 6);
        layout->addLayout(m_body, 1);

        // Some dockers want more room than a bar has, they can be scrolled
        m_dockerArea = new QScrollArea(this);
        m_dockerArea->setWidgetResizable(true);
        m_dockerArea->setFrameShape(QFrame::NoFrame);
        m_dockerArea->setFocusPolicy(Qt::NoFocus);
        QWidget *inside = new QWidget(m_dockerArea);
        m_dockerBody = new QVBoxLayout(inside);
        m_dockerBody->setContentsMargins(0, 0, 0, 0);
        m_dockerArea->setWidget(inside);
        m_dockerArea->viewport()->setAutoFillBackground(false);
        inside->setAutoFillBackground(false);
        m_dockerArea->hide();
        m_body->addWidget(m_dockerArea);

        wait = KisTouch::note(i18n("Now touch another panel. It opens down here."), this);
        wait->setMargin(14);
        layout->addWidget(wait);
        updateStyle();
    }

    void updateStyle() { restyle(m_header); }

    void setContent(const QString &id, const QString &name, QWidget *content)
    {
        this->id = id;
        m_title->setText(name);
        colors->setVisible(isColorPanel(id));
        const bool isDocker = qobject_cast<QDockWidget *>(content);
        m_dockerArea->setVisible(isDocker);
        if (content && content->parentWidget() != (isDocker ? m_dockerArea->widget() : this)) {
            (isDocker ? m_dockerBody : m_body)->addWidget(content);
            content->show();
            if (isDocker) {
                KisTouch::setFingerSized(content, true, id == QLatin1String(layerDocker));
            }
        }
    }

    /// The width at which nothing has to be scrolled sideways, as far as that is reasonable.
    int contentMinimum() const
    {
        const int docker = m_dockerArea->isHidden() ? 0 : m_dockerBody->minimumSize().width() + 12;
        return qMax(minimumSizeHint().width(), qMin(docker, 580));
    }

    QString id;
    QToolButton *split {nullptr};
    QToolButton *pin {nullptr};
    QToolButton *close;
    QLabel *wait;
    QWidget *colors;

private:
    QWidget *m_header;
    QLabel *m_title;
    QVBoxLayout *m_body;
    QScrollArea *m_dockerArea;
    QVBoxLayout *m_dockerBody;
};
}

/// The part that slides. Its inner edge can be dragged to push it out or to make it wider.
class KisSlidingBar : public QWidget
{
public:
    KisSlidingBar(KisTouchSideBars *owner, KisTouchSideBars::Bar bar, QWidget *host)
        : QWidget(host)
        , m_owner(owner)
        , m_bar(bar)
        , m_splitter(new QSplitter(Qt::Vertical, this))
    {
        setCursor(Qt::ArrowCursor);
        for (int i = 0; i < 2; i++) {
            sections[i] = new BarSection(owner->m_window, i == 0, m_splitter);
            m_splitter->addWidget(sections[i]);
            m_splitter->setCollapsible(i, false);
            connect(sections[i]->close, &QToolButton::clicked, owner, [owner, bar, i]() { owner->closePanel(bar, i == 1); });
        }
        m_splitter->setHandleWidth(10);
        connect(sections[0]->split, &QToolButton::clicked, owner, [owner, bar](bool on) {
            owner->m_state[bar].split = on;
            owner->m_state[bar].lower.clear();
            owner->update();
        });
        connect(sections[0]->pin, &QToolButton::clicked, owner, [owner, bar](bool on) {
            owner->m_state[bar].pinned = on;
            owner->update();
        });
        m_animation.setDuration(170);
        m_animation.setEasingCurve(QEasingCurve::OutCubic);
        connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            m_progress = value.toReal();
            place();
        });
        connect(&m_animation, &QVariantAnimation::finished, this, [this]() {
            if (m_progress < 0.01) {
                hide();
                m_owner->update(); // the panels can go
            }
        });
        hide();
    }

    /// @p open geometry: where the bar is when it is fully in.
    void setOpen(bool open, const QRect &geometry, bool onLeft)
    {
        m_open = open;
        m_geometry = geometry;
        m_onLeft = onLeft;
        const qreal target = open ? 1.0 : 0.0;
        if (open && isHidden()) {
            m_progress = 0.0;
            show();
        }
        if (!isHidden() && qAbs(m_progress - target) > 0.001) {
            if (m_animation.state() != QAbstractAnimation::Running || m_animation.endValue().toReal() != target) {
                m_animation.stop();
                m_animation.setStartValue(m_progress);
                m_animation.setEndValue(target);
                m_animation.start();
            }
        }
        place();
    }

    /// Without sliding, for when everything goes.
    void vanish()
    {
        m_animation.stop();
        m_progress = 0.0;
        m_open = false;
        hide();
    }

    bool isEmptyNow() const { return isHidden(); }

    int contentMinimum() const
    {
        const int lower = sections[1]->isHidden() ? 0 : sections[1]->contentMinimum();
        return qMax(sections[0]->contentMinimum(), lower) + handleWidth;
    }

    void showSecond(bool shown)
    {
        const bool was = !sections[1]->isHidden();
        sections[1]->setVisible(shown);
        if (shown && !was) {
            m_splitter->setSizes({500, 500});
        }
    }

    BarSection *sections[2];

protected:
    void resizeEvent(QResizeEvent *) override { placeSplitter(); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        const QColor window = palette().color(QPalette::Window);
        const QColor text = palette().color(QPalette::WindowText);
        painter.fillRect(rect(), window);
        const QRect handle = handleRect();
        painter.fillRect(handle, KisTouch::mix(window, text, 0.03));
        painter.setPen(KisTouch::mix(window, text, 0.18));
        const int edge = m_onLeft ? width() - 1 : 0;
        painter.drawLine(edge, 0, edge, height());
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(KisTouch::mix(window, text, 0.5));
        painter.drawRoundedRect(QRectF(handle.center().x() - 1.5, height() / 2.0 - 28, 4, 56), 2, 2);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        event->accept(); // never to the canvas below
        m_dragging = event->button() == Qt::LeftButton && handleRect().contains(event->pos());
        m_dragStart = event->globalPos().x();
        m_dragWidth = width();
        m_push = 0;
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        event->accept();
        if (!m_dragging) {
            return;
        }
        const int outward = (event->globalPos().x() - m_dragStart) * (m_onLeft ? -1 : 1);
        m_push = outward;
        KisTouchSideBars::State &state = m_owner->m_state[m_bar];
        const bool wide = !m_owner->m_wide.isEmpty() && (state.upper == m_owner->m_wide || state.lower == m_owner->m_wide);
        if (outward < -8 && !wide) {
            state.width = m_dragWidth - outward;
            m_owner->update();
        }
        place();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        event->accept();
        if (!m_dragging) {
            return;
        }
        m_dragging = false;
        const int outward = m_push;
        m_push = 0;
        if (outward > 70 || qAbs(outward) < 8) {
            if (outward > 0) {
                m_progress = qMax(0.01, 1.0 - qreal(outward) / travel());
            }
            m_owner->m_state[m_bar].open = false;
        }
        m_owner->save();
        m_owner->update();
        place();
    }

private:
    QRect handleRect() const
    {
        return QRect(m_onLeft ? width() - handleWidth : 0, 0, handleWidth, height());
    }

    void placeSplitter()
    {
        m_splitter->setGeometry(m_onLeft ? 0 : handleWidth, 0, width() - handleWidth, height());
    }

    int travel() const { return m_geometry.width() + stripWidth; }

    void place()
    {
        const int away = qRound((1.0 - m_progress) * travel()) + qMax(0, m_push);
        const QRect geometry = m_geometry.translated(m_onLeft ? -away : away, 0);
        if (this->geometry() != geometry) {
            setGeometry(geometry);
        }
        placeSplitter();
    }

private:
    KisTouchSideBars *m_owner;
    KisTouchSideBars::Bar m_bar;
    QSplitter *m_splitter;
    QVariantAnimation m_animation;
    QRect m_geometry;
    qreal m_progress {0.0};
    bool m_open {false};
    bool m_onLeft {true};
    bool m_dragging {false};
    int m_dragStart {0};
    int m_dragWidth {0};
    int m_push {0};
};

/// The icons of a bar's panels. The first strip also has size, opacity, undo and redo.
class KisSideBarStrip : public QWidget
{
public:
    KisSideBarStrip(KisTouchSideBars *owner, KisTouchSideBars::Bar bar, QWidget *host)
        : QWidget(host)
        , m_owner(owner)
        , m_window(owner->m_window)
        , m_bar(bar)
    {
        setObjectName("touchBar");
        setAttribute(Qt::WA_StyledBackground);
        QVBoxLayout *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 6, 0, 6);
        layout->setSpacing(4);
        QScrollArea *area = KisTouch::scrollArea(this, &m_itemLayout);
        area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        layout->addWidget(area, 1);

        m_controls = new QWidget(this);
        m_controlLayout = new QVBoxLayout(m_controls);
        m_controlLayout->setContentsMargins(0, 0, 0, 0);
        m_controlLayout->setSpacing(4);
        layout->addWidget(m_controls);
        bar == KisTouchSideBars::First ? addBrushControls() : addWindowControls();
        hide();
    }

    void rebuild(const QStringList &items)
    {
        if (items == m_items) {
            return;
        }
        m_items = items;
        KisTouch::clearLayout(m_itemLayout);
        m_buttons.clear();
        Q_FOREACH (const QString &id, items) {
            const KisTouchSideBars::Panel panel = m_owner->panel(id);
            QToolButton *button = KisTouch::iconButton(panel.icon, panel.name, m_itemLayout->parentWidget());
            if (panel.icon.isEmpty()) {
                button->setText(panel.name.left(3)); // better than several with the same picture
            } else {
                button->setProperty("iconName", panel.icon);
            }
            button->setCheckable(true);
            QObject::connect(button, &QToolButton::clicked, m_owner, [this, id]() {
                m_owner->tapped(m_bar, id);
                updateChecked();
            });
            m_itemLayout->addWidget(button, 0, Qt::AlignHCenter);
            m_buttons[id] = button;
        }
        m_itemLayout->addStretch();
        updateChecked();
        updateTool();
        updatePen();
        updateColor();
    }

    void updateChecked()
    {
        for (auto it = m_buttons.begin(); it != m_buttons.end(); ++it) {
            it.value()->setChecked(m_owner->isOpen(it.key()));
        }
    }

    void setControlsShown(bool shown) { m_controls->setVisible(shown); }

    void updateStyle()
    {
        restyle(this);
        updateTool();
        updatePen();
        updateColor();
    }

protected:
    void mousePressEvent(QMouseEvent *event) override { event->accept(); }

    void resizeEvent(QResizeEvent *) override
    {
        if (!m_size) {
            return;
        }
        // The sliders take what the icons leave
        const int icons = m_items.size() * (KisTouch::targetSize + 4);
        const int rest = height() - 12 - icons - 2 * (KisTouch::targetSize + 4) - 2 * (fontMetrics().height() + 8);
        const int each = qMin(190, rest / 2 - 8);
        for (QWidget *slider : {static_cast<QWidget *>(m_size), static_cast<QWidget *>(m_opacity)}) {
            slider->setVisible(each >= 70);
            slider->setFixedHeight(qMax(70, each));
        }
        m_sizeLabel->setVisible(each >= 70);
        m_opacityLabel->setVisible(each >= 70);
    }

private:
    QToolButton *addControl(const char *icon, const QString &toolTip, const QString &action)
    {
        QToolButton *button = barButton(icon, toolTip, m_controls);
        QObject::connect(button, &QToolButton::clicked, m_owner, [this, action]() { KisActionCatalog::run(m_window, action); });
        m_controlLayout->addWidget(button, 0, Qt::AlignHCenter);
        return button;
    }

    QLabel *addLabel(const QString &text)
    {
        QLabel *label = new QLabel(text, m_controls);
        label->setProperty("touchNote", true);
        label->setAlignment(Qt::AlignCenter);
        QFont small = font();
        small.setPointSizeF(font().pointSizeF() * 0.85);
        label->setFont(small);
        m_controlLayout->addWidget(label);
        return label;
    }

    void addBrushControls()
    {
        KisCanvasResourceProvider *provider = m_window->viewManager()->canvasResourceProvider();
        m_sizeLabel = addLabel(i18nc("Brush size, short", "Size"));
        m_size = new KisTouchSlider(i18n("Brush size"), Qt::Vertical, m_controls);
        m_size->setRange(1, qMin(1000, KisImageConfig(true).maxBrushSize()), 1, 3.0);
        m_size->setToolTip(i18n("Brush size"));
        QObject::connect(m_size, &KisTouchSlider::valueChanged, provider, &KisCanvasResourceProvider::setSize);
        m_controlLayout->addWidget(m_size, 0, Qt::AlignHCenter);

        m_opacityLabel = addLabel(i18n("Opacity"));
        m_opacity = new KisTouchSlider(i18n("Opacity"), Qt::Vertical, m_controls);
        m_opacity->setRange(0, 100, 0);
        m_opacity->setSuffix("%");
        m_opacity->setToolTip(i18n("Opacity"));
        QObject::connect(m_opacity, &KisTouchSlider::valueChanged, provider,
                         [provider](qreal value) { provider->setOpacity(value / 100.0); });
        m_controlLayout->addWidget(m_opacity, 0, Qt::AlignHCenter);

        QToolButton *undo = addControl("touch-undo", i18n("Undo"), "edit_undo");
        QToolButton *redo = addControl("touch-redo", i18n("Redo"), "edit_redo");
        for (QToolButton *button : {undo, redo}) {
            button->setAutoRepeat(true);
            button->setAutoRepeatDelay(450);
            button->setAutoRepeatInterval(110);
        }

        QObject::connect(provider->resourceManager(), &KoCanvasResourceProvider::canvasResourceChanged, this,
                         [this](int key, const QVariant &) {
            if (key == KoCanvasResource::Size || key == KoCanvasResource::Opacity) {
                updateBrush();
            }
        });
        QObject::connect(provider, &KisCanvasResourceProvider::sigPaintOpPresetChanged, this, [this]() {
            updateBrush();
            updatePen();
        });
        QObject::connect(provider, &KisCanvasResourceProvider::sigFGColorChanged, this, [this]() { updateColor(); });
        QObject::connect(m_window->viewManager()->toolManager(), &KoToolManager::changedTool, this, [this]() { updateTool(); });
        updateBrush();
    }

    void addWindowControls()
    {
        addControl("touch-arrange", i18n("Choose the panels in both bars"), "touch_panels");
        addControl("touch-pad", i18n("Controller buttons"), "touch_controller");
        addControl("touch-full", i18n("Hide the bars"), "view_show_canvas_only");
    }

    void updateBrush()
    {
        KisCanvasResourceProvider *provider = m_window->viewManager()->canvasResourceProvider();
        m_size->setValue(provider->size());
        m_opacity->setValue(provider->opacity() * 100);
    }

    void updateTool()
    {
        if (QToolButton *button = m_buttons.value("tools")) {
            const QString id = m_window->viewManager()->toolManager()->activeToolId();
            const KisActionCatalog::Entry entry = KisActionCatalog::entry(m_window, id);
            if (!entry.icon.isNull()) {
                button->setIcon(entry.icon);
                button->setToolTip(i18nc("Name of the panel, then what is in use", "%1: %2", i18n("Tools"), entry.text));
            }
        }
    }

    void updatePen()
    {
        QToolButton *button = m_buttons.value("pens");
        KisPaintOpPresetSP preset = m_window->viewManager()->canvasResourceProvider()->currentPreset();
        if (!button || !preset || preset->image().isNull()) {
            return;
        }
        const qreal ratio = devicePixelRatioF();
        QPixmap pixmap(QSize(38, 38) * ratio);
        pixmap.setDevicePixelRatio(ratio);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        painter.setPen(Qt::NoPen);
        QBrush brush(preset->image());
        const qreal scale = 38.0 / preset->image().width();
        brush.setTransform(QTransform::fromScale(scale, scale));
        painter.setBrush(Qt::white);
        painter.drawRoundedRect(QRectF(0, 0, 38, 38), 8, 8);
        painter.setBrush(brush);
        painter.drawRoundedRect(QRectF(0, 0, 38, 38), 8, 8);
        button->setIconSize(QSize(38, 38));
        button->setIcon(QIcon(pixmap));
    }

    void updateColor()
    {
        QToolButton *button = m_buttons.value(colorDocker);
        if (!button) {
            return;
        }
        const qreal ratio = devicePixelRatioF();
        QPixmap pixmap(QSize(32, 32) * ratio);
        pixmap.setDevicePixelRatio(ratio);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(KisTouch::mix(palette().color(QPalette::Window), palette().color(QPalette::WindowText), 0.8), 2));
        QColor color = m_window->viewManager()->canvasResourceProvider()->fgColor().toQColor();
        color.setAlpha(255);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(2, 2, 28, 28));
        button->setIconSize(QSize(32, 32));
        button->setIcon(QIcon(pixmap));
    }

private:
    KisTouchSideBars *m_owner;
    KisMainWindow *m_window;
    KisTouchSideBars::Bar m_bar;
    QStringList m_items;
    QVBoxLayout *m_itemLayout;
    QWidget *m_controls;
    QVBoxLayout *m_controlLayout;
    QMap<QString, QToolButton *> m_buttons;
    KisTouchSlider *m_size {nullptr};
    KisTouchSlider *m_opacity {nullptr};
    QLabel *m_sizeLabel {nullptr};
    QLabel *m_opacityLabel {nullptr};
};

namespace
{
/// The handle at the edge of the screen that a hidden bar leaves behind.
class SideGrip : public QWidget
{
public:
    SideGrip(std::function<void()> callback, QWidget *parent)
        : QWidget(parent)
        , m_callback(callback)
    {
        setFixedSize(30, 150);
        setCursor(Qt::ArrowCursor);
        setAccessibleName(i18n("Slide the side bar in"));
        hide();
    }

    void setOnLeft(bool onLeft)
    {
        m_onLeft = onLeft;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        QColor window = palette().color(QPalette::Window);
        window.setAlpha(190);
        painter.setBrush(window);
        painter.drawRoundedRect(QRectF(m_onLeft ? -14 : 0, 0, width() + 14, height()), 14, 14);
        painter.setBrush(palette().color(QPalette::WindowText));
        painter.drawRoundedRect(QRectF(width() / 2.0 - 2.5, height() / 2.0 - 42, 5, 84), 2.5, 2.5);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        event->accept();
        m_start = event->globalPos();
        m_pressed = true;
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        event->accept();
        const int inward = (event->globalPos().x() - m_start.x()) * (m_onLeft ? 1 : -1);
        if (m_pressed && inward > 14) {
            m_pressed = false;
            m_callback();
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        event->accept();
        if (m_pressed) {
            m_pressed = false;
            m_callback();
        }
    }

private:
    std::function<void()> m_callback;
    QPoint m_start;
    bool m_onLeft {true};
    bool m_pressed {false};
};
}

KisTouchSideBars::KisTouchSideBars(KisMainWindow *window, QWidget *host)
    : QObject(host)
    , m_window(window)
    , m_host(host)
    , m_store(new QWidget(host))
{
    m_store->hide();
    for (Bar bar : {First, Second}) {
        m_bars[bar] = new KisSlidingBar(this, bar, host);
        m_strips[bar] = new KisSideBarStrip(this, bar, host);
        m_grips[bar] = new SideGrip([this, bar]() {
            if (m_mode == CanvasOnly) {
                Q_EMIT sigLeaveCanvasOnly();
            } else {
                m_state[bar].open = true;
                update();
            }
        }, host);
        m_state[bar].items = defaultItems(bar);
    }
    m_state[First].upper = QStringLiteral("pens");
    m_state[Second].upper = QLatin1String(layerDocker);
    qApp->installEventFilter(this);
    updateStyle();
}

KisTouchSideBars::~KisTouchSideBars()
{
    qApp->removeEventFilter(this);
}

QStringList KisTouchSideBars::defaultItems(Bar bar)
{
    return bar == First ? QStringList {"menu", "tools", "pens", colorDocker}
                        : QStringList {"workspaces", layerDocker, toolDocker, "OverviewDocker", "History", "references"};
}

// ---- the dockers

void KisTouchSideBars::takeDockers()
{
    m_moving = true;
    Q_FOREACH (QDockWidget *docker, m_window->dockWidgets()) {
        const QString id = docker->objectName();
        m_dockers[id] = docker;
        docker->setFloating(false);
        m_window->removeDockWidget(docker);
        docker->setParent(m_store);
        docker->hide();
        // The bar shows the name. Title bars with controls of their own stay.
        if (qobject_cast<KoDockWidgetTitleBar *>(docker->titleBarWidget())) {
            m_titleBars[id] = docker->titleBarWidget();
            docker->setTitleBarWidget(new QWidget(docker));
        }
        docker->installEventFilter(this);
    }
    m_moving = false;

    const QString saved = KisConfig(true).readEntry("TouchSideBars", QString());
    if (!saved.isEmpty()) {
        setState(saved);
    }
}

void KisTouchSideBars::giveDockersBack()
{
    m_mode = Off;
    m_moving = true;
    for (auto it = m_dockers.constBegin(); it != m_dockers.constEnd(); ++it) {
        QDockWidget *docker = it.value();
        if (!docker) {
            continue;
        }
        docker->removeEventFilter(this);
        KisTouch::setFingerSized(docker, false, true);
        docker->hide();
        if (QWidget *titleBar = m_titleBars.value(it.key())) {
            QWidget *empty = docker->titleBarWidget();
            docker->setTitleBarWidget(titleBar);
            titleBar->show();
            delete empty;
        }
        docker->setParent(m_window);
        m_window->addDockWidget(Qt::RightDockWidgetArea, docker);
        docker->hide();
    }
    m_dockers.clear();
    m_titleBars.clear();
    m_moving = false;
    update();
}

// ---- the panels

KisTouchSideBars::Panel KisTouchSideBars::panel(const QString &id) const
{
    Panel result;
    result.id = id;
    if (QDockWidget *docker = m_dockers.value(id)) {
        result.name = docker->windowTitle().remove(QLatin1Char('&'));
    }
    for (const KnownPanel &known : knownPanels) {
        if (id == QLatin1String(known.id)) {
            result.icon = QLatin1String(known.icon);
            if (known.name) {
                result.name = i18n(known.name);
            }
        }
    }
    return result;
}

QVector<KisTouchSideBars::Panel> KisTouchSideBars::allPanels() const
{
    QVector<Panel> result;
    for (const char *id : ownPanels) {
        result << panel(QLatin1String(id));
    }
    Q_FOREACH (const QString &id, m_dockers.keys()) {
        result << panel(id);
    }
    std::sort(result.begin(), result.end(), [](const Panel &a, const Panel &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return result;
}

QStringList KisTouchSideBars::knownItems(const QStringList &items) const
{
    QStringList result;
    Q_FOREACH (const QString &id, items) {
        const bool own = std::any_of(std::begin(ownPanels), std::end(ownPanels),
                                     [&](const char *name) { return id == QLatin1String(name); });
        if ((own || m_dockers.contains(id)) && !result.contains(id)) {
            result << id;
        }
    }
    return result;
}

QStringList KisTouchSideBars::items(Bar bar) const
{
    return knownItems(m_state[bar].items);
}

void KisTouchSideBars::setItems(const QStringList &first, const QStringList &second)
{
    m_state[First].items = first;
    m_state[Second].items = second;
    if (!first.contains("menu") && !second.contains("menu")) {
        m_state[First].items.prepend("menu"); // the only way to everything else
    }
    save();
    update();
}

QWidget *KisTouchSideBars::contentOf(const QString &id)
{
    if (QDockWidget *docker = m_dockers.value(id)) {
        return docker;
    }
    QPointer<QWidget> &content = m_own[id];
    if (content) {
        return content;
    }
    if (id == QLatin1String("menu")) {
        KisTouchMenuPanel *menu = new KisTouchMenuPanel(m_window, m_store);
        connect(menu, &KisTouchMenuPanel::sigDone, this, [this]() {
            for (Bar bar : {First, Second}) {
                if (!m_state[bar].pinned && isOpen("menu") && (m_state[bar].upper == "menu" || m_state[bar].lower == "menu")) {
                    close("menu");
                }
            }
        });
        content = menu;
    } else if (id == QLatin1String("tools")) {
        content = new KisTouchToolsPanel(m_window, m_store);
    } else if (id == QLatin1String("pens")) {
        KisPensPanel *pens = new KisPensPanel(m_window, m_store);
        connect(pens, &KisPensPanel::sigWideWanted, this, [this](bool wide) { setWide("pens", wide); });
        connect(pens, &KisPensPanel::sigDone, this, [this]() { closeUnpinned(); });
        content = pens;
    } else if (id == QLatin1String("workspaces")) {
        content = new KisWorkspacePanel(m_window, false, m_store);
    } else if (id == QLatin1String("references")) {
        content = new KisTouchReferencePanel(m_window, m_store);
    } else {
        return nullptr;
    }
    content->setStyleSheet(KisTouch::styleSheet(m_window->palette()));
    return content;
}

KisTouchToolsPanel *KisTouchSideBars::toolsPanel()
{
    return static_cast<KisTouchToolsPanel *>(contentOf("tools"));
}

void KisTouchSideBars::release(const QString &id)
{
    QWidget *content = m_dockers.contains(id) ? m_dockers.value(id).data() : m_own.value(id).data();
    if (content && content->parentWidget() != m_store) {
        content->hide();
        content->setParent(m_store);
    }
}

void KisTouchSideBars::setWide(const QString &id, bool wide)
{
    m_wide = wide ? id : QString();
    update();
}

// ---- sliding in and out

bool KisTouchSideBars::isOpen(const QString &id) const
{
    return !id.isEmpty()
        && std::any_of(std::begin(m_state), std::end(m_state),
                       [&](const State &state) { return state.open && (state.upper == id || state.lower == id); });
}

void KisTouchSideBars::open(const QString &id)
{
    if (isOpen(id) || knownItems({id}).isEmpty()) {
        return;
    }
    const Bar bar = m_state[First].items.contains(id) ? First : Second;
    State &state = m_state[bar];
    if (state.open && state.split) {
        state.lower = id;
    } else {
        state.upper = id;
        state.lower.clear();
        state.split = false;
    }
    state.open = true;
    leaveRoom(bar);
    save();
    update();
}

bool KisTouchSideBars::leaveRoom(Bar keep)
{
    // On a narrow screen there is only room for one, or nothing of the drawing would be left
    State &other = m_state[keep == First ? Second : First];
    if (m_state[keep].open && other.open
        && widthOf(First) + widthOf(Second) + 2 * stripWidth + 240 > m_area.width()) {
        other.open = false;
        return true;
    }
    return false;
}

void KisTouchSideBars::closePanel(Bar bar, bool lower)
{
    State &state = m_state[bar];
    if (lower) {
        state.lower.clear();
    } else if (!state.lower.isEmpty()) {
        state.upper = state.lower;
        state.lower.clear();
    } else {
        state.open = false;
    }
    state.split = false;
    save();
    update();
}

void KisTouchSideBars::close(const QString &id)
{
    for (Bar bar : {First, Second}) {
        if (m_state[bar].open && !id.isEmpty()) {
            if (m_state[bar].lower == id) {
                closePanel(bar, true);
            } else if (m_state[bar].upper == id) {
                closePanel(bar, false);
            }
        }
    }
}

void KisTouchSideBars::toggle(const QString &id)
{
    isOpen(id) ? close(id) : open(id);
}

void KisTouchSideBars::tapped(Bar, const QString &id)
{
    toggle(id);
}

void KisTouchSideBars::toggleAll()
{
    if (m_state[First].open || m_state[Second].open) {
        for (Bar bar : {First, Second}) {
            m_before[bar] = m_state[bar];
            m_state[bar].open = false;
        }
    } else if (m_before[First].open || m_before[Second].open) {
        for (Bar bar : {First, Second}) {
            m_state[bar].open = m_before[bar].open;
        }
        leaveRoom(First);
    } else {
        m_state[Second].open = true;
    }
    save();
    update();
}

void KisTouchSideBars::closeUnpinned()
{
    bool changed = false;
    for (State &state : m_state) {
        if (state.open && !state.pinned) {
            state.open = false;
            changed = true;
        }
    }
    if (changed) {
        save();
        update();
    }
}

int KisTouchSideBars::widthOf(Bar bar) const
{
    const State &state = m_state[bar];
    const bool narrow = m_area.width() < 1000;
    int width = state.width > 0 ? state.width : narrow ? 300 : 320;
    if (!m_wide.isEmpty() && (state.upper == m_wide || state.lower == m_wide)) {
        width = qMax(width, narrow ? 600 : 660);
    }
    if (isWidePanel(state.upper) || isWidePanel(state.lower)) {
        width = qMax(width, 600);
    }
    if (state.open) {
        width = qMax(width, m_bars[bar]->contentMinimum());
    }
    return qBound(240, width, qMax(240, m_area.width() - stripWidth - 24));
}

bool KisTouchSideBars::stripShown(Bar bar) const
{
    if (m_mode == MenuOnly) {
        return bar == First;
    }
    return m_mode == Normal && (!m_thinGrips || m_state[bar].open || !m_bars[bar]->isEmptyNow());
}

void KisTouchSideBars::setMode(Mode mode)
{
    if (m_mode != mode) {
        m_mode = mode;
        update();
    }
}

void KisTouchSideBars::setLeftHanded(bool leftHanded)
{
    if (m_leftHanded != leftHanded) {
        m_leftHanded = leftHanded;
        update();
    }
}

void KisTouchSideBars::setThinGrips(bool thinGrips)
{
    if (m_thinGrips != thinGrips) {
        m_thinGrips = thinGrips;
        update();
    }
}

void KisTouchSideBars::update()
{
    if (m_moving) {
        return;
    }
    m_moving = true;
    for (Bar bar : {First, Second}) {
        State &state = m_state[bar];
        KisSlidingBar *slider = m_bars[bar];
        bool open = state.open && m_mode == Normal;
        QString upper = state.upper;
        QString lower = state.split ? state.lower : QString();
        if (m_mode == MenuOnly) {
            open = bar == First && isOpen("menu");
            upper = QStringLiteral("menu");
            lower.clear();
        }
        if (open && knownItems({upper}).isEmpty()) {
            open = state.open = false; // a docker from a plugin that is gone
        }
        if (open) {
            Q_FOREACH (BarSection *section, QList<BarSection *>() << slider->sections[0] << slider->sections[1]) {
                if (!section->id.isEmpty() && section->id != upper && section->id != lower) {
                    release(section->id);
                    section->id.clear();
                }
            }
            slider->sections[0]->setContent(upper, panel(upper).name, contentOf(upper));
            slider->sections[0]->split->setChecked(state.split);
            slider->sections[0]->split->setVisible(m_mode == Normal);
            slider->sections[0]->pin->setChecked(state.pinned);
            slider->sections[0]->pin->setVisible(m_mode == Normal);
            slider->sections[0]->wait->setVisible(state.split && lower.isEmpty());
            slider->sections[1]->wait->hide();
            if (!lower.isEmpty()) {
                slider->sections[1]->setContent(lower, panel(lower).name, contentOf(lower));
            }
            slider->showSecond(!lower.isEmpty());
        } else if (slider->isEmptyNow() || m_mode == Off || m_mode == CanvasOnly) {
            slider->vanish();
            Q_FOREACH (BarSection *section, QList<BarSection *>() << slider->sections[0] << slider->sections[1]) {
                release(section->id);
                section->id.clear();
            }
        }
    }
    for (Bar bar : {First, Second}) {
        m_strips[bar]->rebuild(m_mode == MenuOnly ? QStringList {"menu"} : items(bar));
        m_strips[bar]->updateChecked();
        m_strips[bar]->setControlsShown(m_mode == Normal);
    }
    m_moving = false;
    Q_EMIT sigLayoutChanged();
}

QRect KisTouchSideBars::arrange(const QRect &area)
{
    const bool turned = area.width() < m_area.width();
    m_area = area;
    if (turned && m_mode == Normal && leaveRoom(m_state[Second].pinned ? Second : First)) {
        QTimer::singleShot(0, this, [this]() { update(); });
    }
    QRect canvas = area;
    m_free = area;
    for (Bar bar : {First, Second}) {
        const bool left = onLeft(bar);
        const bool strip = stripShown(bar);
        const bool open = m_mode == MenuOnly ? bar == First && isOpen("menu") : m_mode == Normal && m_state[bar].open;
        const int width = widthOf(bar);

        QRect stripRect(left ? area.left() : area.right() - stripWidth + 1, area.top(), stripWidth, area.height());
        m_strips[bar]->setGeometry(stripRect);
        QRect barRect(left ? area.left() + stripWidth : area.right() - stripWidth - width + 1, area.top(), width, area.height());
        m_bars[bar]->setOpen(open, barRect, left);
        m_strips[bar]->setVisible(strip);

        SideGrip *grip = static_cast<SideGrip *>(m_grips[bar]);
        grip->setOnLeft(left);
        grip->move(left ? area.left() : area.right() - grip->width() + 1, area.center().y() - grip->height() / 2);
        grip->setVisible(m_mode == CanvasOnly || (m_mode == Normal && m_thinGrips && !strip));

        m_bars[bar]->raise();
        m_strips[bar]->raise();
        grip->raise();

        // A pinned bar that would leave next to nothing of the canvas lies above it
        const bool pinned = open && m_state[bar].pinned && m_mode == Normal
            && canvas.width() - width - 2 * stripWidth >= 240;
        const int taken = (strip && (!m_thinGrips || pinned || m_mode == MenuOnly) ? stripWidth : 0) + (pinned ? width : 0);
        left ? canvas.setLeft(canvas.left() + taken) : canvas.setRight(canvas.right() - taken);
        const int covered = (strip ? stripWidth : 0) + (open ? width : 0);
        left ? m_free.setLeft(m_free.left() + covered) : m_free.setRight(m_free.right() - covered);
    }
    return canvas;
}

QVector<QRect> KisTouchSideBars::shownParts() const
{
    QVector<QRect> result;
    for (Bar bar : {First, Second}) {
        for (QWidget *part : {static_cast<QWidget *>(m_bars[bar]), static_cast<QWidget *>(m_strips[bar])}) {
            if (part->isVisible()) {
                result << part->geometry();
            }
        }
    }
    return result;
}

QWidget *KisTouchSideBars::lowestPart() const
{
    return m_bars[First]; // the first one that arrange() raises
}

bool KisTouchSideBars::eventFilter(QObject *watched, QEvent *event)
{
    if (m_mode == Off) {
        return false;
    }
    switch (event->type()) {
    case QEvent::ShowToParent:
    case QEvent::HideToParent: {
        // Somebody else shows or hides a docker: slide it in or out
        if (m_moving) {
            break;
        }
        QDockWidget *docker = qobject_cast<QDockWidget *>(watched);
        if (docker && m_dockers.value(docker->objectName()) == docker) {
            const QString id = docker->objectName();
            const bool shown = event->type() == QEvent::ShowToParent;
            QTimer::singleShot(0, this, [this, id, shown]() { shown ? open(id) : close(id); });
        }
        break;
    }
    case QEvent::TabletPress:
    case QEvent::MouseButtonPress:
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd: {
        // Drawing pushes the bars out of the way
        const bool any = (m_state[First].open && !m_state[First].pinned) || (m_state[Second].open && !m_state[Second].pinned);
        QWidget *widget = any && watched->isWidgetType() ? static_cast<QWidget *>(watched) : nullptr;
        KisCanvas2 *canvas = widget && m_mode == Normal ? m_window->viewManager()->canvasBase() : nullptr;
        if (!canvas || widget != canvas->canvasWidget()) {
            break;
        }
        if (event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate || event->type() == QEvent::TouchEnd) {
            // Two fingers move the canvas, that can go on with the bar open
            const int fingers = static_cast<QTouchEvent *>(event)->touchPoints().size();
            m_fingers = event->type() == QEvent::TouchBegin ? fingers : qMax(m_fingers, fingers);
            if (event->type() != QEvent::TouchEnd || m_fingers > 1) {
                break;
            }
        }
        QTimer::singleShot(0, this, &KisTouchSideBars::closeUnpinned);
        break;
    }
    case QEvent::KeyPress:
        if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Back && watched == m_window
            && ((m_state[First].open && !m_state[First].pinned) || (m_state[Second].open && !m_state[Second].pinned))) {
            closeUnpinned();
            return true;
        }
        break;
    default:
        break;
    }
    return false;
}

// ---- saving

QString KisTouchSideBars::state() const
{
    QJsonObject object;
    for (Bar bar : {First, Second}) {
        const State &state = m_state[bar];
        object[bar == First ? "first" : "second"] = QJsonObject {
            {"items", QJsonArray::fromStringList(state.items)}, {"upper", state.upper}, {"lower", state.lower},
            {"open", state.open}, {"split", state.split}, {"pinned", state.pinned}, {"width", state.width}};
    }
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

void KisTouchSideBars::setState(const QString &text)
{
    const QJsonObject object = QJsonDocument::fromJson(text.toUtf8()).object();
    if (object.isEmpty()) {
        return;
    }
    for (Bar bar : {First, Second}) {
        const QJsonObject saved = object[bar == First ? "first" : "second"].toObject();
        State state;
        Q_FOREACH (const QJsonValue &item, saved["items"].toArray()) {
            state.items << item.toString();
        }
        state.upper = saved["upper"].toString();
        state.lower = saved["lower"].toString();
        state.pinned = saved["pinned"].toBool();
        // What only slid in for a moment doesn't have to be there again
        state.open = saved["open"].toBool() && state.pinned;
        state.split = saved["split"].toBool() && !state.lower.isEmpty();
        state.width = saved["width"].toInt();
        m_state[bar] = state;
    }
    setItems(m_state[First].items, m_state[Second].items);
}

void KisTouchSideBars::setClassicState(const QByteArray &dockerState)
{
    // Let a stand-in window read it, the real dockers aren't in the main window
    QMainWindow reader;
    QList<QDockWidget *> dockers;
    Q_FOREACH (const QString &id, m_dockers.keys()) {
        QDockWidget *docker = new QDockWidget(&reader);
        docker->setObjectName(id);
        reader.addDockWidget(Qt::RightDockWidgetArea, docker);
        docker->hide();
        dockers << docker;
    }
    if (!reader.restoreState(dockerState)) {
        return;
    }
    QStringList first = defaultItems(First);
    QStringList second {"workspaces"};
    Q_FOREACH (QDockWidget *docker, dockers) {
        const QString id = docker->objectName();
        if (docker->isHidden() || first.contains(id) || id == QLatin1String("ToolBox")) {
            continue;
        }
        (reader.dockWidgetArea(docker) == Qt::LeftDockWidgetArea ? first : second) << id;
    }
    Q_FOREACH (const QString &id, defaultItems(Second)) {
        if (!first.contains(id) && !second.contains(id)) {
            second << id;
        }
    }
    for (State &state : m_state) {
        state.open = state.split = false;
        state.lower.clear();
    }
    setItems(first, second);
}

void KisTouchSideBars::save()
{
    if (!m_dockers.isEmpty()) {
        KisConfig(false).writeEntry("TouchSideBars", state());
    }
}

void KisTouchSideBars::updateStyle()
{
    const QString sheet = KisTouch::styleSheet(m_window->palette());
    for (Bar bar : {First, Second}) {
        m_strips[bar]->updateStyle();
        m_bars[bar]->sections[0]->updateStyle();
        m_bars[bar]->sections[1]->updateStyle();
    }
    Q_FOREACH (const QPointer<QWidget> &content, m_own) {
        if (content) {
            content->setStyleSheet(sheet);
        }
    }
}

void KisTouchSideBars::openEditor()
{
    KisSideBarEditor::open(m_window, this);
}
