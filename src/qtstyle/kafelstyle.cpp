#include "kafelstyle.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QStyleOption>

namespace {
QJsonObject readJson(const QString &name)
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1String("/kafel/") + name);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}
QColor mix(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t, a.greenF() * (1 - t) + b.greenF() * t, a.blueF() * (1 - t) + b.blueF() * t);
}
}

KafelStyle::Colors KafelStyle::loadColors()
{
    Colors k;
    const QString scheme = readJson(QStringLiteral("system.json")).value(QStringLiteral("appearance")).toObject().value(QStringLiteral("scheme")).toString();
    k.dark = scheme == QLatin1String("dark");
    const QString accent = readJson(QStringLiteral("start.json")).value(QStringLiteral("settings")).toObject().value(QStringLiteral("accent")).toString();
    k.accent = QColor(accent.isEmpty() ? QStringLiteral("#4b2c8c") : accent);
    if (!k.accent.isValid()) k.accent = QColor(QStringLiteral("#4b2c8c"));
    k.accentText = Qt::white;
    // wartości jak w Theme.qml aplikacji Ustawienia
    if (k.dark) {
        k.bg = QColor("#1c1c20"); k.panel = QColor("#27272c"); k.hover = QColor("#34343b");
        k.text = QColor("#f2f2f4"); k.subtext = QColor("#a9a9b2"); k.line = QColor("#3b3b44");
    } else {
        k.bg = QColor("#f3f3f6"); k.panel = QColor("#ffffff"); k.hover = QColor("#e9e9ee");
        k.text = QColor("#1a1a1d"); k.subtext = QColor("#62626c"); k.line = QColor("#d9d9e0");
    }
    return k;
}

KafelStyle::Colors KafelStyle::fromPalette(const QPalette &pal)
{
    Colors k;
    k.bg = pal.color(QPalette::Window);
    k.panel = pal.color(QPalette::Base);
    k.text = pal.color(QPalette::WindowText);
    k.dark = k.bg.lightness() < 128;
    k.accent = pal.color(QPalette::Highlight);
    k.accentText = pal.color(QPalette::HighlightedText);
    k.subtext = mix(k.text, k.bg, 0.4);
    k.line = mix(k.bg, k.text, 0.2);
    k.hover = mix(k.panel, k.text, 0.09);
    return k;
}

KafelStyle::KafelStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{
    // Pod KDE (platformtheme „kde”) albo bez konfiguracji Kafla styl korzysta z palety aplikacji – wtedy wybór „Kafel”
    // w ustawieniach KDE zmienia tylko kształt kontrolek, a kolory zostają ze schematu KDE.
    const QByteArray theme = qgetenv("QT_QPA_PLATFORMTHEME");
    const bool haveConfig = QFile::exists(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1String("/kafel/system.json"));
    m_follow = qEnvironmentVariableIntValue("KAFEL_STYLE_FORCE") != 1 && (theme == "kde" || !haveConfig);
    c = m_follow ? fromPalette(QPalette()) : loadColors();
}

QPalette KafelStyle::standardPalette() const
{
    if (m_follow) return QProxyStyle::standardPalette();
    QPalette p;
    const auto set = [&](QPalette::ColorRole r, const QColor &col) { p.setColor(r, col); };
    set(QPalette::Window, c.bg);
    set(QPalette::WindowText, c.text);
    set(QPalette::Base, c.panel);
    set(QPalette::AlternateBase, c.dark ? c.hover : mix(c.panel, c.bg, 0.5));
    set(QPalette::Text, c.text);
    set(QPalette::Button, c.panel);
    set(QPalette::ButtonText, c.text);
    set(QPalette::BrightText, Qt::white);
    set(QPalette::Highlight, c.accent);
    set(QPalette::HighlightedText, c.accentText);
    set(QPalette::ToolTipBase, c.dark ? c.hover : QColor("#f2f2f2"));
    set(QPalette::ToolTipText, c.text);
    set(QPalette::PlaceholderText, c.subtext);
    set(QPalette::Link, c.dark ? mix(c.accent, Qt::white, 0.45) : c.accent);
    set(QPalette::LinkVisited, c.subtext);
    set(QPalette::Light, c.dark ? c.hover : Qt::white);
    set(QPalette::Midlight, c.hover);
    set(QPalette::Mid, c.line);
    set(QPalette::Dark, c.line.darker(130));
    set(QPalette::Shadow, Qt::black);
    for (auto role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
        p.setColor(QPalette::Disabled, role, mix(c.text, c.bg, 0.6));
    p.setColor(QPalette::Disabled, QPalette::Highlight, c.subtext);
    return p;
}

void KafelStyle::polish(QPalette &pal) { if (m_follow) QProxyStyle::polish(pal); else pal = standardPalette(); }
void KafelStyle::polish(QApplication *app)
{
    QProxyStyle::polish(app);
    if (m_follow) c = fromPalette(app->palette());
    else app->setPalette(standardPalette());
    app->installEventFilter(this);     // programy (KDE) potrafią podmienić paletę po starcie
}

bool KafelStyle::eventFilter(QObject *obj, QEvent *event)
{
    if (m_follow) {
        if (event->type() == QEvent::ApplicationPaletteChange && obj == qApp) c = fromPalette(qApp->palette());
        return QProxyStyle::eventFilter(obj, event);
    }
    if (event->type() == QEvent::ApplicationPaletteChange && obj == qApp && !m_fixingPalette) {
        const QPalette want = standardPalette();
        if (qApp->palette() != want) {
            m_fixingPalette = true;
            qApp->setPalette(want);
            m_fixingPalette = false;
        }
    }
    return QProxyStyle::eventFilter(obj, event);
}

void KafelStyle::polish(QWidget *w)
{
    QProxyStyle::polish(w);
    // Programy (np. KDE) potrafią narzucić własną paletę aplikacji – dla spójnego wyglądu okna najwyższego
    // poziomu zawsze dostają paletę Kafla (jasną/ciemną z ustawień); widżety dziedziczą ją po oknie.
    if (!m_follow && w->isWindow() && !w->property("_kafel_palette").toBool()) {
        w->setProperty("_kafel_palette", true);
        w->setPalette(standardPalette());
    }
}
void KafelStyle::unpolish(QWidget *w) { QProxyStyle::unpolish(w); }

int KafelStyle::pixelMetric(PixelMetric pm, const QStyleOption *opt, const QWidget *w) const
{
    switch (pm) {
    case PM_DefaultFrameWidth: return 1;
    case PM_ScrollBarExtent: return 14;
    case PM_ScrollBarSliderMin: return 28;
    case PM_SliderThickness: return 22;
    case PM_SliderLength: return 10;
    case PM_ProgressBarChunkWidth: return 8;
    case PM_ButtonMargin: return 8;
    case PM_MenuPanelWidth: return 1;
    case PM_TabBarTabVSpace: return 12;
    default: return QProxyStyle::pixelMetric(pm, opt, w);
    }
}

int KafelStyle::styleHint(StyleHint sh, const QStyleOption *opt, const QWidget *w, QStyleHintReturn *ret) const
{
    switch (sh) {
    case SH_ComboBox_Popup: return 0;                // lista pod polem, bez „wyskakującego” układu
    case SH_Table_GridLineColor: return int(c.line.rgb());
    case SH_ScrollBar_Transient: return 0;
    default: return QProxyStyle::styleHint(sh, opt, w, ret);
    }
}

// ---------- prymitywy ----------
void KafelStyle::drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p, const QWidget *w) const
{
    const bool enabled = opt->state & State_Enabled;
    const bool hover = enabled && (opt->state & State_MouseOver);
    const bool down = enabled && (opt->state & State_Sunken);
    const bool on = opt->state & State_On;
    const bool focus = opt->state & State_HasFocus;
    const QRect r = opt->rect;
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);

    switch (pe) {
    case PE_PanelButtonCommand: {
        const auto *btn = qstyleoption_cast<const QStyleOptionButton *>(opt);
        const bool isDefault = btn && (btn->features & QStyleOptionButton::DefaultButton);
        QColor fill = c.panel, border = c.line;
        if (isDefault || on) { fill = c.accent; border = c.accent; }
        else if (down) fill = c.dark ? c.hover.lighter(115) : c.hover.darker(108);
        else if (hover) fill = c.hover;
        if (focus && !isDefault) border = c.accent;
        if (!enabled) { fill = c.bg; border = c.line; }
        if ((isDefault || on) && hover && !down) fill = fill.lighter(112);
        p->setPen(border);
        p->setBrush(fill);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    }
    case PE_PanelButtonTool: {
        if (!(hover || down || on)) break;
        p->setPen(Qt::NoPen);
        p->setBrush(down || on ? (c.dark ? c.hover.lighter(115) : c.hover.darker(108)) : c.hover);
        p->drawRect(r);
        break;
    }
    case PE_PanelLineEdit:
    case PE_FrameLineEdit: {
        if (pe == PE_PanelLineEdit) {
            // wnętrze rysuje to, co jest w opcji; ramkę dokładamy tylko, gdy widżet ją ma
            const auto *fo = qstyleoption_cast<const QStyleOptionFrame *>(opt);
            p->setPen(Qt::NoPen);
            p->setBrush(enabled ? c.panel : c.bg);
            p->drawRect(r);
            if (fo && fo->lineWidth == 0) break;
        }
        // pole w polu kombinowanym/spin boxie ma własną ramkę rodzica
        if (w && qobject_cast<QComboBox *>(w->parentWidget())) break;
        p->setPen(QPen(focus ? c.accent : c.line, focus ? 2 : 1));
        p->setBrush(Qt::NoBrush);
        const int a = focus ? 1 : 0;
        p->drawRect(r.adjusted(a, a, -1 - a, -1 - a));
        break;
    }
    case PE_Frame:
    case PE_FrameGroupBox:
    case PE_FrameTabWidget:
    case PE_FrameDockWidget:
    case PE_FrameStatusBarItem: {
        if (pe == PE_Frame && w && w->inherits("QLabel")) { QProxyStyle::drawPrimitive(pe, opt, p, w); break; }
        p->setPen(c.line);
        p->setBrush(Qt::NoBrush);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    }
    case PE_FrameMenu:
    case PE_PanelMenu: {
        p->setPen(c.line);
        p->setBrush(c.panel);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    }
    case PE_IndicatorCheckBox: {
        const int sz = qMin(16, qMin(r.width(), r.height()));
        const QRect b = QRect(r.center().x() - sz / 2, r.center().y() - sz / 2, sz, sz);
        const bool checked = opt->state & State_On;
        const bool partial = opt->state & State_NoChange;
        p->setPen(QPen(checked || partial ? c.accent : (hover ? c.text : c.subtext), 2));
        p->setBrush(checked || partial ? c.accent : (enabled ? c.panel : c.bg));
        p->drawRect(b.adjusted(1, 1, -1, -1));
        if (checked || partial) {
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(QPen(Qt::white, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            if (partial) p->drawLine(b.left() + 4, b.center().y(), b.right() - 4, b.center().y());
            else { QPolygonF chk; chk << QPointF(b.left() + 4, b.center().y()) << QPointF(b.left() + 7, b.bottom() - 4) << QPointF(b.right() - 3, b.top() + 5); p->drawPolyline(chk); }
        }
        break;
    }
    case PE_IndicatorRadioButton: {
        const int sz = qMin(16, qMin(r.width(), r.height()));
        const QRect b = QRect(r.center().x() - sz / 2, r.center().y() - sz / 2, sz, sz);
        p->setRenderHint(QPainter::Antialiasing, true);
        p->setPen(QPen(on ? c.accent : (hover ? c.text : c.subtext), 2));
        p->setBrush(enabled ? c.panel : c.bg);
        p->drawEllipse(b.adjusted(1, 1, -1, -1));
        if (on) { p->setPen(Qt::NoPen); p->setBrush(c.accent); p->drawEllipse(b.adjusted(4, 4, -4, -4)); }
        break;
    }
    case PE_FrameFocusRect: break;       // fokus zaznaczamy kolorem ramki
    default:
        p->restore();
        QProxyStyle::drawPrimitive(pe, opt, p, w);
        return;
    }
    p->restore();
}

// ---------- elementy ----------
void KafelStyle::drawControl(ControlElement ce, const QStyleOption *opt, QPainter *p, const QWidget *w) const
{
    const bool enabled = opt->state & State_Enabled;
    switch (ce) {
    case CE_PushButtonBevel: {
        const auto *btn = qstyleoption_cast<const QStyleOptionButton *>(opt);
        // menu na przycisku: strzałka rysowana przez bazę; obramowanie nasze
        drawPrimitive(PE_PanelButtonCommand, opt, p, w);
        Q_UNUSED(btn)
        return;
    }
    case CE_PushButtonLabel: {
        const auto *btn = qstyleoption_cast<const QStyleOptionButton *>(opt);
        if (btn && (btn->features & QStyleOptionButton::DefaultButton || (opt->state & State_On))) {
            QStyleOptionButton b = *btn;
            b.palette.setColor(QPalette::ButtonText, c.accentText);
            QProxyStyle::drawControl(ce, &b, p, w);
            return;
        }
        break;
    }
    case CE_ProgressBarGroove: {
        p->fillRect(opt->rect, c.line);
        return;
    }
    case CE_ProgressBarContents: {
        const auto *pb = qstyleoption_cast<const QStyleOptionProgressBar *>(opt);
        if (!pb || pb->minimum == pb->maximum) break;           // „zajęty” – Fusion
        const qreal t = qreal(pb->progress - pb->minimum) / qMax(1, pb->maximum - pb->minimum);
        QRect fill = opt->rect;
        if (pb->state & State_Horizontal) fill.setWidth(qRound(fill.width() * t));
        else { const int h = qRound(fill.height() * t); fill.setTop(fill.bottom() - h + 1); }
        p->fillRect(fill, enabled ? c.accent : c.subtext);
        return;
    }
    case CE_TabBarTabShape: {
        const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(opt);
        if (!tab) break;
        const bool sel = tab->state & State_Selected;
        const bool hov = enabled && (tab->state & State_MouseOver);
        p->save();
        p->fillRect(opt->rect, sel ? c.panel : (hov ? c.hover : c.bg));
        p->setPen(c.line);
        const QRect r = opt->rect;
        const bool bottom = tab->shape == QTabBar::RoundedSouth || tab->shape == QTabBar::TriangularSouth;
        p->drawLine(r.topLeft(), r.topRight());
        p->drawLine(r.bottomLeft(), r.bottomRight());
        if (sel) {
            // pasek akcentu od strony zawartości (jak podkreślenie w Ustawieniach)
            p->fillRect(QRect(r.left(), bottom ? r.top() : r.bottom() - 2, r.width(), 3), c.accent);
        }
        p->restore();
        return;
    }
    case CE_MenuItem: {
        const auto *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
        if (mi && mi->menuItemType == QStyleOptionMenuItem::Separator) {
            p->setPen(c.line);
            p->drawLine(opt->rect.left() + 8, opt->rect.center().y(), opt->rect.right() - 8, opt->rect.center().y());
            return;
        }
        if (mi && (opt->state & State_Selected) && enabled) {
            p->fillRect(opt->rect, c.accent);
            QStyleOptionMenuItem m = *mi;
            m.palette.setColor(QPalette::Text, c.accentText);
            m.palette.setColor(QPalette::WindowText, c.accentText);
            m.palette.setColor(QPalette::HighlightedText, c.accentText);
            m.state &= ~State_Selected;
            m.palette.setColor(QPalette::Window, c.accent);
            QProxyStyle::drawControl(ce, &m, p, w);
            return;
        }
        break;
    }
    default: break;
    }
    QProxyStyle::drawControl(ce, opt, p, w);
}

// ---------- złożone ----------
void KafelStyle::drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *p, const QWidget *w) const
{
    const bool enabled = opt->state & State_Enabled;
    const bool hover = enabled && (opt->state & State_MouseOver);
    switch (cc) {
    case CC_ScrollBar: {
        const auto *sb = qstyleoption_cast<const QStyleOptionSlider *>(opt);
        if (!sb) break;
        p->save();
        p->fillRect(opt->rect, c.dark ? c.bg : c.hover.lighter(103));
        const QRect slider = subControlRect(cc, opt, SC_ScrollBarSlider, w);
        const bool active = sb->activeSubControls & SC_ScrollBarSlider;
        p->fillRect(slider.adjusted(2, 2, -2, -2).intersected(opt->rect),
                    active ? c.accent : (hover ? c.subtext : mix(c.subtext, c.bg, 0.45)));
        // strzałki: pola z małym trójkątem
        for (auto sub : { SC_ScrollBarSubLine, SC_ScrollBarAddLine }) {
            const QRect ar = subControlRect(cc, opt, sub, w);
            if (ar.isEmpty()) continue;
            QStyleOption ao = *opt;
            ao.rect = ar;
            const bool horiz = sb->orientation == Qt::Horizontal;
            const auto arrow = horiz ? (sub == SC_ScrollBarSubLine ? PE_IndicatorArrowLeft : PE_IndicatorArrowRight)
                                     : (sub == SC_ScrollBarSubLine ? PE_IndicatorArrowUp : PE_IndicatorArrowDown);
            p->fillRect(ar, c.dark ? c.bg : c.hover.lighter(103));
            ao.rect = ar.adjusted(3, 3, -3, -3);
            ao.palette.setColor(QPalette::ButtonText, c.subtext);
            QProxyStyle::drawPrimitive(arrow, &ao, p, w);
        }
        p->restore();
        return;
    }
    case CC_Slider: {
        const auto *sl = qstyleoption_cast<const QStyleOptionSlider *>(opt);
        if (!sl) break;
        p->save();
        const bool horiz = sl->orientation == Qt::Horizontal;
        const QRect groove = subControlRect(cc, opt, SC_SliderGroove, w);
        const QRect handle = subControlRect(cc, opt, SC_SliderHandle, w);
        QRect line = horiz ? QRect(groove.left(), groove.center().y() - 2, groove.width(), 4)
                           : QRect(groove.center().x() - 2, groove.top(), 4, groove.height());
        p->fillRect(line, c.line);
        QRect done = line;
        if (horiz) done.setRight(handle.center().x()); else done.setTop(handle.center().y());
        p->fillRect(done, enabled ? c.accent : c.subtext);
        const bool dragging = sl->activeSubControls & SC_SliderHandle && (sl->state & State_Sunken);
        const QRect hr = horiz ? QRect(handle.center().x() - 5, handle.center().y() - 10, 10, 20)
                               : QRect(handle.center().x() - 10, handle.center().y() - 5, 20, 10);
        p->fillRect(hr, !enabled ? c.subtext : dragging ? c.accent : (hover ? c.text.lighter(110) : c.text));
        p->restore();
        return;
    }
    case CC_ComboBox: {
        const auto *cb = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
        if (!cb || cb->editable) break;                      // edytowalne – baza (rysuje pole tekstowe)
        p->save();
        const bool open = opt->state & State_On;
        p->setPen(QPen((opt->state & State_HasFocus) || open ? c.accent : c.line, 1));
        p->setBrush(hover ? c.hover : (enabled ? c.panel : c.bg));
        p->drawRect(opt->rect.adjusted(0, 0, -1, -1));
        // strzałka
        const QRect ar = subControlRect(cc, opt, SC_ComboBoxArrow, w);
        QStyleOption ao = *opt;
        ao.rect = QRect(ar.center().x() - 4, ar.center().y() - 3, 8, 6);
        ao.palette.setColor(QPalette::ButtonText, c.subtext);
        ao.palette.setColor(QPalette::Text, c.subtext);
        ao.state &= ~State_MouseOver;
        QProxyStyle::drawPrimitive(PE_IndicatorArrowDown, &ao, p, w);
        p->restore();
        return;
    }
    case CC_SpinBox: {
        const auto *sp = qstyleoption_cast<const QStyleOptionSpinBox *>(opt);
        if (!sp) break;
        p->save();
        const bool focus = opt->state & State_HasFocus;
        p->setPen(QPen(focus ? c.accent : c.line, focus ? 2 : 1));
        p->setBrush(enabled ? c.panel : c.bg);
        const int a = focus ? 1 : 0;
        p->drawRect(opt->rect.adjusted(a, a, -1 - a, -1 - a));
        for (auto sub : { SC_SpinBoxUp, SC_SpinBoxDown }) {
            const QRect ar = subControlRect(cc, opt, sub, w);
            const bool act = sp->activeSubControls & sub;
            if (act && (opt->state & State_Sunken)) p->fillRect(ar.adjusted(1, 1, -1, -1), c.hover);
            QStyleOption ao = *opt;
            ao.rect = QRect(ar.center().x() - 4, ar.center().y() - 2, 8, 5);
            ao.palette.setColor(QPalette::ButtonText, c.subtext);
            ao.palette.setColor(QPalette::Text, c.subtext);
            QProxyStyle::drawPrimitive(sub == SC_SpinBoxUp ? PE_IndicatorArrowUp : PE_IndicatorArrowDown, &ao, p, w);
        }
        p->restore();
        return;
    }
    default: break;
    }
    QProxyStyle::drawComplexControl(cc, opt, p, w);
}
