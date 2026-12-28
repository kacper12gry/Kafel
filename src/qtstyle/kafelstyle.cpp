#include "kafelstyle.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QStyleOption>
#include <QPointer>
#include <QTimer>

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

// pełny trójkąt (Fusion rysuje strzałki bardzo drobno)
static void drawTri(QPainter *p, const QRect &r, Qt::ArrowType dir, const QColor &color)
{
    const int sz = qMin(qMin(r.width(), r.height()), 10);
    const QPoint c = r.center();
    const int h = sz / 2, w = sz / 2 + 1;
    QPolygon poly;
    switch (dir) {
    case Qt::UpArrow: poly << QPoint(c.x() - w, c.y() + h / 2) << QPoint(c.x() + w, c.y() + h / 2) << QPoint(c.x(), c.y() - h / 2); break;
    case Qt::DownArrow: poly << QPoint(c.x() - w, c.y() - h / 2) << QPoint(c.x() + w, c.y() - h / 2) << QPoint(c.x(), c.y() + h / 2); break;
    case Qt::LeftArrow: poly << QPoint(c.x() + h / 2, c.y() - w) << QPoint(c.x() + h / 2, c.y() + w) << QPoint(c.x() - h / 2, c.y()); break;
    default: poly << QPoint(c.x() - h / 2, c.y() - w) << QPoint(c.x() - h / 2, c.y() + w) << QPoint(c.x() + h / 2, c.y()); break;
    }
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setPen(Qt::NoPen);
    p->setBrush(color);
    p->drawPolygon(poly);
    p->restore();
}

KafelStyle::Colors KafelStyle::loadColors()
{
    Colors k;
    const QString scheme = readJson(QStringLiteral("system.json")).value(QStringLiteral("appearance")).toObject().value(QStringLiteral("scheme")).toString();
    k.dark = scheme == QLatin1String("dark");
    // akcent: system.json (od 2026-11), dawniej start.json powłoki
    QString accent = readJson(QStringLiteral("system.json")).value(QStringLiteral("appearance")).toObject().value(QStringLiteral("accent")).toString();
    if (!QColor(accent).isValid())
        accent = readJson(QStringLiteral("start.json")).value(QStringLiteral("settings")).toObject().value(QStringLiteral("accent")).toString();
    k.accent = QColor(accent.isEmpty() ? QStringLiteral("#4b2c8c") : accent);
    if (!k.accent.isValid()) k.accent = QColor(QStringLiteral("#4b2c8c"));
    const QJsonObject look = readJson(QStringLiteral("system.json")).value(QStringLiteral("appearance")).toObject();
    k.font = look.value(QStringLiteral("font")).toString();
    k.fontSize = qBound(7, look.value(QStringLiteral("fontSize")).toInt(10), 20);
    k.accentText = Qt::white;
    k.accentStroke = k.dark ? mix(k.accent, Qt::white, 0.4) : k.accent;
    // wartości jak w Theme.qml aplikacji Ustawienia
    if (k.dark) {
        k.bg = QColor("#1c1c20"); k.panel = QColor("#27272c"); k.hover = QColor("#34343b");
        k.text = QColor("#f2f2f4"); k.subtext = QColor("#a9a9b2"); k.line = QColor("#3b3b44");
    } else {
        k.bg = QColor("#f3f3f6"); k.panel = QColor("#ffffff"); k.hover = QColor("#e9e9ee");
        k.text = QColor("#1a1a1d"); k.subtext = QColor("#62626c"); k.line = QColor("#d9d9e0");
    }
    const QJsonObject access = readJson(QStringLiteral("system.json")).value(QStringLiteral("accessibility")).toObject();
    k.still = access.value(QStringLiteral("reduceMotion")).toBool();
    if (access.value(QStringLiteral("contrast")).toBool()) {
        k.bg = k.panel = k.dark ? Qt::black : Qt::white;
        k.text = k.line = k.dark ? Qt::white : Qt::black;
        k.hover = QColor(k.dark ? "#333333" : "#d0d0d0");
        k.subtext = QColor(k.dark ? "#e6e6e6" : "#262626");
        k.accentStroke = mix(k.accent, k.text, 0.6);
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
    k.accentStroke = k.dark ? mix(k.accent, Qt::white, 0.4) : k.accent;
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
    else {
        app->setPalette(standardPalette());
        // jak w Ustawieniach: Noto Sans, trochę większa (programy bez własnej czcionki; nie nadpisujemy większych)
        QFont f = app->font();
        if (!QFontInfo(f).fixedPitch()) {
            const int size = c.fontSize;                    // wybrany w Ustawieniach (Czcionki)
            f.setFamily(c.font.isEmpty() ? QStringLiteral("Noto Sans") : c.font);
            f.setPointSizeF(!c.font.isEmpty() ? size : qMax(f.pointSizeF(), 10.0));
            app->setFont(f);
        }
    }
    if (qEnvironmentVariableIntValue("KAFEL_STYLE_DEBUG") == 1)
        QTimer::singleShot(4000, app, [] {
            for (QWidget *w : QApplication::allWidgets())
                if (w->isVisible() && w->width() > 200 && w->height() > 150)
                    qInfo("kafel-style: widget %s obj=%s %dx%d base=%s window=%s bgrole=%d autofill=%d", w->metaObject()->className(),
                          qPrintable(w->objectName()), w->width(), w->height(), qPrintable(w->palette().color(QPalette::Base).name()),
                          qPrintable(w->palette().color(QPalette::Window).name()), int(w->backgroundRole()), int(w->autoFillBackground()));
        });
    app->installEventFilter(this);     // programy (KDE) potrafią podmienić paletę po starcie
    if (!m_follow) watchSettings();
}

void KafelStyle::watchSettings()
{
    if (m_watcher) return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1String("/kafel");
    if (!QFileInfo::exists(dir)) return;
    m_watcher = new QFileSystemWatcher(this);
    m_reload = new QTimer(this);
    m_reload->setSingleShot(true);
    m_reload->setInterval(150);         // zapis atomowy = kilka zdarzeń; czytamy raz, gdy plik już jest
    connect(m_reload, &QTimer::timeout, this, &KafelStyle::reloadColors);
    auto rewatch = [this, dir] {
        const QString f = dir + QLatin1String("/system.json");
        if (QFileInfo::exists(f) && !m_watcher->files().contains(f)) m_watcher->addPath(f);
        m_reload->start();
    };
    m_watcher->addPath(dir);
    rewatch();
    m_reload->stop();
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, rewatch);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, rewatch);
}

void KafelStyle::reloadColors()
{
    const Colors n = loadColors();
    if ((n.font != c.font || n.fontSize != c.fontSize) && !QFontInfo(qApp->font()).fixedPitch())
        QApplication::setFont(QFont(n.font.isEmpty() ? QStringLiteral("Noto Sans") : n.font, n.font.isEmpty() ? 10 : n.fontSize));
    const bool same = n == c;
    c = n;
    if (same) return;
    const QPalette pal = standardPalette();
    m_fixingPalette = true;
    qApp->setPalette(pal);
    // okna i widżety, którym styl sam nadał paletę (polish/fixWidgetPalette), nie dziedziczą jej z aplikacji
    for (QWidget *w : QApplication::allWidgets()) {
        if (w->property("_kafel_palette_tries").isValid()) w->setProperty("_kafel_palette_tries", 0);     // inny motyw: od nowa
        if (w->property("_kafel_palette").toBool()) w->setPalette(pal);
    }
    m_fixingPalette = false;
    for (QWidget *w : QApplication::topLevelWidgets()) w->update();
}

bool KafelStyle::eventFilter(QObject *obj, QEvent *event)
{
    if (m_follow) {
        if (event->type() == QEvent::ApplicationPaletteChange && obj == qApp) c = fromPalette(qApp->palette());
        return QProxyStyle::eventFilter(obj, event);
    }
    if ((event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) && obj->isWidgetType())
        QMetaObject::invokeMethod(this, [this, w = QPointer<QWidget>(static_cast<QWidget *>(obj))] { fixWidgetPalette(w); }, Qt::QueuedConnection);
    if (event->type() == QEvent::ApplicationPaletteChange && obj == qApp && qEnvironmentVariableIntValue("KAFEL_STYLE_DEBUG") == 1)
        qInfo("kafel-style: zmiana palety aplikacji, Base=%s Window=%s fixing=%d", qPrintable(qApp->palette().color(QPalette::Base).name()),
              qPrintable(qApp->palette().color(QPalette::Window).name()), int(m_fixingPalette));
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

void KafelStyle::fixWidgetPalette(QWidget *w)
{
    if (m_follow || m_fixingPalette || !w) return;
    const auto foreign = [this, w] { return (w->palette().color(QPalette::Base).lightness() < 128) != c.dark; };
    // paleta jasna w motywie ciemnym (i odwrotnie) = narzucona przez program (KDE podmienia paletę po starcie)
    if (!foreign() || !w->testAttribute(Qt::WA_SetPalette)) return;
    // Widżet, który sam pilnuje swoich kolorów (terminal Konsoli: ciemny schemat w jasnym motywie), przywraca je zaraz
    // po poprawce. Bez limitu trwałoby to w kółko (100% procesora, program nie odpowiada) – po kilku próbach zostają jego.
    const int tries = w->property("_kafel_palette_tries").toInt();
    if (tries >= 3) return;
    m_fixingPalette = true;
    w->setPalette(standardPalette());
    m_fixingPalette = false;
    const bool own = foreign();
    w->setProperty("_kafel_palette_tries", own ? 3 : tries + 1);
    w->setProperty("_kafel_palette", !own);
}

void KafelStyle::polish(QWidget *w)
{
    QProxyStyle::polish(w);
    if (qEnvironmentVariableIntValue("KAFEL_STYLE_DEBUG") == 1 && w->palette().color(QPalette::Base).lightness() > 200)
        qInfo("kafel-style: jasny Base w %s (okno=%d) base=%s window=%s", w->metaObject()->className(), int(w->isWindow()),
              qPrintable(w->palette().color(QPalette::Base).name()), qPrintable(w->palette().color(QPalette::Window).name()));
    // Programy (np. KDE) potrafią narzucić własną paletę aplikacji – dla spójnego wyglądu okna najwyższego
    // poziomu zawsze dostają paletę Kafla (jasną/ciemną z ustawień); widżety dziedziczą ją po oknie.
    fixWidgetPalette(w);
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
    case PM_ScrollBarExtent: return 12;
    case PM_ScrollBarSliderMin: return 32;
    case PM_SliderThickness: return 24;
    case PM_SliderLength: return 12;
    case PM_ProgressBarChunkWidth: return 8;
    case PM_ButtonMargin: return 8;
    case PM_MenuPanelWidth: return 1;
    case PM_MenuHMargin: return 2;
    case PM_MenuVMargin: return 4;
    case PM_TabBarTabHSpace: return 24;
    case PM_TabBarTabVSpace: return 12;
    case PM_TabBarBaseHeight: return 0;
    case PM_TabBarBaseOverlap: return 0;
    case PM_TabBarTabShiftVertical: case PM_TabBarTabShiftHorizontal: return 0;
    // układ: większe marginesy i odstępy, żeby okna nie były „ściśnięte”
    case PM_ToolBarItemSpacing: return 2;
    case PM_ToolBarItemMargin: return 2;
    case PM_ToolBarFrameWidth: return 0;
    case PM_ToolBarHandleExtent: return 0;
    case PM_IndicatorWidth: case PM_IndicatorHeight: case PM_ExclusiveIndicatorWidth: case PM_ExclusiveIndicatorHeight: return 18;
    case PM_CheckBoxLabelSpacing: case PM_RadioButtonLabelSpacing: return 8;
    case PM_HeaderMargin: return 6;
    case PM_SplitterWidth: return 6;
    case PM_DockWidgetTitleMargin: return 4;
    case PM_DockWidgetFrameWidth: return 1;
    case PM_FocusFrameHMargin: case PM_FocusFrameVMargin: return 0;
    default: return QProxyStyle::pixelMetric(pm, opt, w);
    }
}

QSize KafelStyle::sizeFromContents(ContentsType ct, const QStyleOption *opt, const QSize &contentsSize, const QWidget *w) const
{
    QSize sz = QProxyStyle::sizeFromContents(ct, opt, contentsSize, w);
    switch (ct) {
    case CT_PushButton: {
        const auto *btn = qstyleoption_cast<const QStyleOptionButton *>(opt);
        sz.setHeight(qMax(30, sz.height() + 4));
        if (btn && !btn->text.isEmpty()) sz.setWidth(qMax(80, sz.width() + 6));
        break;
    }
    case CT_LineEdit: case CT_ComboBox: case CT_SpinBox:
        sz.setHeight(qMax(30, sz.height() + 2));
        break;
    case CT_ToolButton:
        sz += QSize(4, 4);
        break;
    case CT_TabBarTab:
        sz.setHeight(qMax(34, sz.height()));
        break;
    case CT_MenuItem: {
        const auto *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
        if (mi && mi->menuItemType == QStyleOptionMenuItem::Separator) { sz.setHeight(9); break; }
        sz.setHeight(qMax(30, sz.height() + 4));
        sz.setWidth(sz.width() + 16);
        break;
    }
    case CT_MenuBarItem:
        sz += QSize(8, 4);
        break;
    case CT_ItemViewItem:
        sz.setHeight(qMax(26, sz.height() + 2));
        break;
    case CT_HeaderSection:
        sz.setHeight(qMax(30, sz.height() + 4));
        break;
    case CT_CheckBox: case CT_RadioButton:
        sz.setHeight(qMax(24, sz.height()));
        break;
    default: break;
    }
    return sz;
}

int KafelStyle::styleHint(StyleHint sh, const QStyleOption *opt, const QWidget *w, QStyleHintReturn *ret) const
{
    switch (sh) {
    case SH_ComboBox_Popup: return 0;                // lista pod polem, bez „wyskakującego” układu
    case SH_Table_GridLineColor: return int(c.line.rgb());
    case SH_ScrollBar_Transient: return 0;
    case SH_Widget_Animation_Duration: return c.still ? 0 : QProxyStyle::styleHint(sh, opt, w, ret);
    default: return QProxyStyle::styleHint(sh, opt, w, ret);
    }
}

// ---------- prymitywy ----------
void KafelStyle::drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p, const QWidget *w) const
{
    static const bool dbg = qEnvironmentVariableIntValue("KAFEL_STYLE_DEBUG") == 1;
    if (dbg && opt->rect.width() > 300 && opt->rect.height() > 200)
        qInfo("kafel-style: PE %d widget=%s rect=%dx%d base=%s", int(pe), w ? w->metaObject()->className() : "-", opt->rect.width(), opt->rect.height(),
              qPrintable(opt->palette.color(QPalette::Base).name()));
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
        const bool checkable = btn && (btn->features & QStyleOptionButton::Flat) == 0 && (opt->state & State_On);
        QColor fill = Qt::transparent, border = c.line;
        int bw = 1;
        if (isDefault) { fill = c.accent; border = c.accent; if (hover && !down) fill = fill.lighter(112); if (down) fill = fill.darker(112); }
        else {
            if (down) fill = c.dark ? c.hover.lighter(120) : c.hover.darker(108);
            else if (hover) fill = c.hover;
            if (hover) border = c.subtext;
            if (checkable) { border = c.accentStroke; bw = 2; if (fill.alpha() == 0) fill = c.hover; }
            if (focus) { border = c.accentStroke; bw = 2; }
        }
        if (!enabled) { fill = Qt::transparent; border = c.line; }
        p->setPen(Qt::NoPen);
        p->setBrush(fill);
        p->drawRect(r);
        p->setPen(QPen(border, bw));
        p->setBrush(Qt::NoBrush);
        p->drawRect(r.adjusted(bw / 2, bw / 2, -1 - bw / 2, -1 - bw / 2));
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
        p->setPen(QPen(focus ? c.accentStroke : (hover ? c.subtext : c.line), focus ? 2 : 1));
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
        p->setBrush(pe == PE_FrameGroupBox ? QBrush(c.panel) : Qt::NoBrush);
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
        p->setPen(QPen(on ? c.accentStroke : (hover ? c.text : c.subtext), 2));
        p->setBrush(enabled ? c.panel : c.bg);
        p->drawEllipse(b.adjusted(1, 1, -1, -1));
        if (on) { p->setPen(Qt::NoPen); p->setBrush(c.accentStroke); p->drawEllipse(b.adjusted(4, 4, -4, -4)); }
        break;
    }
    case PE_PanelItemViewItem: {
        const auto *vi = qstyleoption_cast<const QStyleOptionViewItem *>(opt);
        const bool sel = opt->state & State_Selected;
        p->setPen(Qt::NoPen);
        if (sel) {
            const bool active = opt->state & State_Active;
            p->setBrush(active || !(opt->state & State_Enabled) ? c.accent : mix(c.accent, c.bg, 0.45));
            p->drawRect(r);
        } else if (hover) {
            p->setBrush(c.hover);
            p->drawRect(r);
        } else if (vi && vi->backgroundBrush.style() != Qt::NoBrush) {
            p->fillRect(r, vi->backgroundBrush);
        }
        break;
    }
    case PE_PanelTipLabel: {
        p->setPen(QPen(c.accent, 1));
        p->setBrush(c.dark ? c.hover : c.panel);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    }
    case PE_FrameFocusRect: break;       // fokus zaznaczamy kolorem ramki
    case PE_IndicatorToolBarHandle: break;
    case PE_IndicatorToolBarSeparator: {
        p->setPen(c.line);
        p->drawLine(r.center().x(), r.top() + 6, r.center().x(), r.bottom() - 6);
        break;
    }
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
        if (btn && enabled && (btn->features & QStyleOptionButton::DefaultButton)) {      // tylko on ma tło w kolorze akcentu
            QStyleOptionButton b = *btn;
            b.palette.setColor(QPalette::ButtonText, c.accentText);
            QProxyStyle::drawControl(ce, &b, p, w);
            return;
        }
        break;
    }
    case CE_HeaderSection: {
        const auto *hs = qstyleoption_cast<const QStyleOptionHeader *>(opt);
        p->save();
        p->fillRect(opt->rect, (opt->state & State_MouseOver) && enabled ? c.hover : c.panel);
        p->setPen(c.line);
        p->drawLine(opt->rect.bottomLeft(), opt->rect.bottomRight());
        if (!hs || hs->position != QStyleOptionHeader::End) p->drawLine(opt->rect.topRight() + QPoint(0, 8), opt->rect.bottomRight() - QPoint(0, 8));
        p->restore();
        return;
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
            const bool horiz = sb->orientation == Qt::Horizontal;
            p->fillRect(ar, c.dark ? c.bg : c.hover.lighter(103));
            drawTri(p, ar, horiz ? (sub == SC_ScrollBarSubLine ? Qt::LeftArrow : Qt::RightArrow)
                                 : (sub == SC_ScrollBarSubLine ? Qt::UpArrow : Qt::DownArrow), c.subtext);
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
        p->setPen(QPen((opt->state & State_HasFocus) || open ? c.accentStroke : (hover ? c.subtext : c.line), 1));
        p->setBrush(hover ? c.hover : (enabled ? c.panel : c.bg));
        p->drawRect(opt->rect.adjusted(0, 0, -1, -1));
        // strzałka
        const QRect ar = subControlRect(cc, opt, SC_ComboBoxArrow, w);
        drawTri(p, ar, Qt::DownArrow, hover || open ? c.text : c.subtext);
        p->restore();
        return;
    }
    case CC_SpinBox: {
        const auto *sp = qstyleoption_cast<const QStyleOptionSpinBox *>(opt);
        if (!sp) break;
        p->save();
        const bool focus = opt->state & State_HasFocus;
        p->setPen(QPen(focus ? c.accentStroke : (hover ? c.subtext : c.line), focus ? 2 : 1));
        p->setBrush(enabled ? c.panel : c.bg);
        const int a = focus ? 1 : 0;
        p->drawRect(opt->rect.adjusted(a, a, -1 - a, -1 - a));
        for (auto sub : { SC_SpinBoxUp, SC_SpinBoxDown }) {
            const QRect ar = subControlRect(cc, opt, sub, w);
            const bool act = sp->activeSubControls & sub;
            if (act && (opt->state & State_Sunken)) p->fillRect(ar.adjusted(1, 1, -1, -1), c.hover);
            drawTri(p, ar, sub == SC_SpinBoxUp ? Qt::UpArrow : Qt::DownArrow, hover ? c.text : c.subtext);
        }
        p->restore();
        return;
    }
    default: break;
    }
    QProxyStyle::drawComplexControl(cc, opt, p, w);
}
