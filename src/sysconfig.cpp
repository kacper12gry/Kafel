#include "sysconfig.h"
#include <QTime>
#include "sharedconfig.h"
#include "icontheme.h"

#include <QDir>
#include <QFile>
#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QPointer>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

static void runQuiet(const QString &program, const QStringList &args);

QString SystemConfig::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kafel/system.json");
}
QString SystemConfig::envPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kafel/session.env");
}

QString SystemConfig::toggleOption(const QString &toggle)
{
    if (toggle == QLatin1String("alt_shift")) return QStringLiteral("grp:alt_shift_toggle");
    if (toggle == QLatin1String("ctrl_shift")) return QStringLiteral("grp:ctrl_shift_toggle");
    if (toggle == QLatin1String("win_space")) return QStringLiteral("grp:win_space_toggle");
    if (toggle == QLatin1String("caps")) return QStringLiteral("grp:caps_toggle");
    return {};
}

// Skala ekranu Start: 0 = taka jak reszta powłoki, inaczej 75–200 %
static double normalizeStartScale(double s)
{
    return s <= 0 ? 0.0 : qBound(0.75, s, 2.0);
}

static QString normalizeAutoRotate(const QString &mode)
{
    return mode == QLatin1String("always") || mode == QLatin1String("off") ? mode : QStringLiteral("tablet");
}

SystemConfig::SystemConfig(QObject *parent) : QObject(parent)
{
    load();
    // Obserwujemy katalog (plik może zostać zastąpiony przy zapisie atomowym)
    const QString dir = QFileInfo(path()).absolutePath();
    QDir().mkpath(dir);
    m_watcher.addPath(dir);
    if (QFile::exists(path())) m_watcher.addPath(path());
    auto reload = [this] {
        const auto oldLayouts = m_layouts; const auto oldToggle = m_toggle, oldCaps = m_capsLock, oldCompose = m_compose, oldMethod = m_inputMethod; const bool oldNum = m_numLock;
        const int oldDelay = m_repeatDelay, oldRate = m_repeatRate; const QVariantMap oldMouse = m_mouse, oldPad = m_touchpad, oldClock = m_clock, oldAccess = m_accessibility;
        const QStringList oldLook { m_scheme, m_qtStyle, m_gtkTheme, m_iconTheme, m_accent };
        const QVariantMap oldPower = m_power, oldFonts = m_look;
        const int oldLock = m_lockMinutes, oldBlank = m_blankMinutes; const bool oldSleep = m_lockOnSleep, oldMount = m_autoMount, oldIcons = m_desktopIcons, oldUpdates = m_updateNotify, oldBoost = m_soundBoost;
        const QVariantMap oldNotes = m_notifications, oldKeys = m_shortcuts;
        const int oldWs = m_workspaces; const QString oldLang = m_language; const bool oldSc = m_scAny; const double oldStart = m_startScale;
        const QString oldTablet = m_tablet; const bool oldRestore = m_restoreWindows;
        const double oldScale = m_scale, oldSavedScale = m_savedScale; const QVariantMap oldHeads = m_heads, oldScales = m_scales, oldRotations = m_rotations; const QString oldAuto = m_autoRotate; const bool oldTearing = m_tearing;
        const QStringList oldOrder = m_order, oldOff = m_off, oldMirror = m_mirror; const QString oldPrimary = m_primary;
        const bool oldLocation = m_location; const QVariantMap oldLocationApps = m_locationApps, oldRemote = m_remoteApps;
        const QStringList oldNight { m_nightMode, QString::number(m_nightTemp), m_nightFrom, m_nightTo };
        const bool oldGT = m_gTouch, oldGP = m_gTouchpad, oldInv = m_gInvert; const double oldSens = m_gSens;
        load();
        if (!QFile::exists(path())) return;
        if (!m_watcher.files().contains(path())) m_watcher.addPath(path());
        if (oldLayouts != m_layouts || oldToggle != m_toggle || oldCaps != m_capsLock || oldCompose != m_compose || oldNum != m_numLock) emit keyboardChanged();
        if (oldMethod != m_inputMethod) emit inputMethodChanged();
        if (oldDelay != m_repeatDelay || oldRate != m_repeatRate) emit keyRepeatChanged();
        if (oldMouse != m_mouse || oldPad != m_touchpad) emit pointerChanged();
        if (oldClock != m_clock) emit clockChanged();
        if (oldRestore != m_restoreWindows) emit restoreWindowsChanged();
        if (oldAccess != m_accessibility) emit accessibilityChanged();
        if (oldRemote != m_remoteApps) emit remoteAppsChanged();
        if (oldLocation != m_location || oldLocationApps != m_locationApps) emit locationChanged();
        if (oldFonts != m_look || oldLook != QStringList { m_scheme, m_qtStyle, m_gtkTheme, m_iconTheme, m_accent }) emit appearanceChanged();
        if (oldLock != m_lockMinutes || oldSleep != m_lockOnSleep || oldBlank != m_blankMinutes || oldPower != m_power) emit powerChanged();
        if (oldMount != m_autoMount) emit mediaChanged();
        if (oldUpdates != m_updateNotify) emit updateNotifyChanged();
        if (oldBoost != m_soundBoost) emit soundBoostChanged();
        if (oldIcons != m_desktopIcons) emit desktopChanged();
        if (oldNotes != m_notifications) emit notificationsChanged();
        if (oldKeys != m_shortcuts) emit shortcutsChanged();
        if (oldWs != m_workspaces) emit workspacesChanged();
        if (oldLang != m_language) emit languageChanged();
        if (oldTablet != m_tablet) emit tabletModeChanged();
        if (!qFuzzyCompare(oldScale, m_scale) || !qFuzzyCompare(oldSavedScale, m_savedScale) || oldHeads != m_heads || oldScales != m_scales
            || oldRotations != m_rotations || oldAuto != m_autoRotate || oldTearing != m_tearing
            || oldOrder != m_order || oldOff != m_off || oldMirror != m_mirror || oldPrimary != m_primary) emit displayChanged();
        if (!qFuzzyCompare(oldStart + 1, m_startScale + 1)) emit startScaleChanged();
        if (oldNight != QStringList { m_nightMode, QString::number(m_nightTemp), m_nightFrom, m_nightTo }) emit nightLightChanged();
        if (oldSc != m_scAny) emit screencastChanged();
        if (oldGT != m_gTouch || oldGP != m_gTouchpad || oldInv != m_gInvert || !qFuzzyCompare(oldSens, m_gSens)) emit gesturesChanged();
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, reload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, reload);
}

// Nieistniejący układ (np. „en” zamiast „us”) = brak mapy klawiszy: żaden program Wayland się nie połączy
bool SystemConfig::layoutExists(const QString &layout)
{
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_-]+$"));
    if (!safe.match(layout).hasMatch()) return false;
    const QString home = QDir::homePath(), config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    bool any = false;
    for (const QString &d : { qEnvironmentVariable("XKB_CONFIG_ROOT"), config + QStringLiteral("/xkb"), home + QStringLiteral("/.xkb"), QStringLiteral("/etc/xkb"),
                              QStringLiteral("/usr/share/xkeyboard-config-2"), QStringLiteral("/usr/share/X11/xkb"), QStringLiteral("/usr/share/xkb") }) {
        if (d.isEmpty() || !QDir(d + QStringLiteral("/symbols")).exists()) continue;
        if (QFile::exists(d + QStringLiteral("/symbols/") + layout)) return true;
        any |= d.startsWith(QLatin1String("/usr/"));
    }
    return !any;                                                        // układy w nieznanym miejscu – nie zgadujemy
}

// Układ ustawiony w systemie (instalator, localectl), a gdy go brak – według kraju: en_US -> us, cs_CZ -> cz
QVariantList SystemConfig::systemLayouts(const QStringList &files, const QString &locale)
{
    static const QRegularExpression layoutRe(QStringLiteral("^\\s*(?:XKBLAYOUT=|Option\\s+\"XkbLayout\"\\s+)\"?([^\"\\n]*)"), QRegularExpression::MultilineOption),
                                    variantRe(QStringLiteral("^\\s*(?:XKBVARIANT=|Option\\s+\"XkbVariant\"\\s+)\"?([^\"\\n]*)"), QRegularExpression::MultilineOption);
    QVariantList out;
    for (const QString &file : files) {
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QString text = QString::fromUtf8(f.readAll());
        const QStringList l = layoutRe.match(text).captured(1).split(QLatin1Char(',')), v = variantRe.match(text).captured(1).split(QLatin1Char(','));
        for (int i = 0; i < l.size(); ++i)
            if (layoutExists(l[i].trimmed())) out << QVariantMap{ { "layout", l[i].trimmed() }, { "variant", i < v.size() ? v[i].trimmed() : QString() } };
        if (!out.isEmpty()) return out;
    }
    const QString country = locale.section(QLatin1Char('_'), 1, 1).section(QLatin1Char('.'), 0, 0).toLower();
    out << QVariantMap{ { "layout", country.size() == 2 && layoutExists(country) ? country : QStringLiteral("us") }, { "variant", QString() } };
    return out;
}

QVariantList SystemConfig::detectLayouts()
{
    QVariantList out;
    // 1. istniejąca konfiguracja Plasmy (kxkbrc)
    QSettings kx(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kxkbrc"), QSettings::IniFormat);
    const QStringList l = kx.value(QStringLiteral("Layout/LayoutList")).toStringList().join(',').split(',', Qt::SkipEmptyParts);
    const QStringList v = kx.value(QStringLiteral("Layout/VariantList")).toStringList().join(',').split(',');
    for (int i = 0; i < l.size(); ++i)
        if (layoutExists(l[i].trimmed())) out << QVariantMap{ { "layout", l[i].trimmed() }, { "variant", i < v.size() ? v[i].trimmed() : QString() } };
    if (!out.isEmpty()) return out;
    // 2. zmienne środowiska (sesja nadrzędna)
    const QString env = qEnvironmentVariable("XKB_DEFAULT_LAYOUT");
    if (!env.isEmpty()) {
        const QStringList ev = qEnvironmentVariable("XKB_DEFAULT_VARIANT").split(',');
        const QStringList el = env.split(',', Qt::SkipEmptyParts);
        for (int i = 0; i < el.size(); ++i)
            if (layoutExists(el[i])) out << QVariantMap{ { "layout", el[i] }, { "variant", i < ev.size() ? ev[i] : QString() } };
        if (!out.isEmpty()) return out;
    }
    return systemLayouts({ QStringLiteral("/etc/default/keyboard"), QStringLiteral("/etc/vconsole.conf"), QStringLiteral("/etc/X11/xorg.conf.d/00-keyboard.conf") },
                         QLocale::system().name());
}

bool SystemConfig::detectDark()
{
    QSettings kg(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals"), QSettings::IniFormat);
    const QString lf = kg.value(QStringLiteral("KDE/LookAndFeelPackage")).toString();
    const QString cs = kg.value(QStringLiteral("General/ColorScheme")).toString();
    return lf.contains(QLatin1String("dark"), Qt::CaseInsensitive) || cs.contains(QLatin1String("dark"), Qt::CaseInsensitive);
}

namespace {
QString capsOption(const QString &mode)
{
    if (mode == QLatin1String("ctrl")) return QStringLiteral("ctrl:nocaps");
    if (mode == QLatin1String("escape")) return QStringLiteral("caps:escape");
    if (mode == QLatin1String("backspace")) return QStringLiteral("caps:backspace");
    if (mode == QLatin1String("off")) return QStringLiteral("caps:none");
    return QString();
}
QString composeOption(const QString &key)
{
    for (const char *k : { "menu", "rctrl", "rwin", "ralt" }) if (key == QLatin1String(k)) return QStringLiteral("compose:") + key;
    return QString();
}
QString normalizeCompose(const QString &key) { return composeOption(key).isEmpty() ? QStringLiteral("off") : key; }
QString normalizeCaps(const QString &mode) { return capsOption(mode).isEmpty() ? QStringLiteral("default") : mode; }
}

QVariantMap SystemConfig::normalizePointer(const QVariantMap &in, bool touchpad)
{
    auto num = [&](const char *key, double def, double lo, double hi) {
        bool ok = false;
        const double v = in.value(QLatin1String(key)).toDouble(&ok);
        return ok && qIsFinite(v) ? qBound(lo, v, hi) : def;
    };
    auto flag = [&](const char *key, bool def) { return in.value(QLatin1String(key), def).toBool(); };
    QVariantMap m { { "speed", num("speed", 0, -1, 1) }, { "scrollSpeed", num("scrollSpeed", 1, 0.25, 3) },
                    { "natural", flag("natural", false) }, { "leftHanded", flag("leftHanded", false) } };
    if (touchpad) {
        m.insert(QStringLiteral("tap"), flag("tap", true));
        m.insert(QStringLiteral("dwt"), flag("dwt", true));
        m.insert(QStringLiteral("clickFinger"), flag("clickFinger", false));
        m.insert(QStringLiteral("offWithMouse"), flag("offWithMouse", false));
    } else {
        m.insert(QStringLiteral("acceleration"), flag("acceleration", true));
    }
    return m;
}

void SystemConfig::setMouse(const QString &key, const QVariant &value)
{
    QVariantMap m = m_mouse;
    m.insert(key, value);
    m = normalizePointer(m, false);
    if (m == m_mouse) return;
    m_mouse = m;
    save();
    emit pointerChanged();
}

void SystemConfig::setTouchpad(const QString &key, const QVariant &value)
{
    QVariantMap m = m_touchpad;
    m.insert(key, value);
    m = normalizePointer(m, true);
    if (m == m_touchpad) return;
    m_touchpad = m;
    save();
    emit pointerChanged();
}

QVariantMap SystemConfig::normalizeClock(const QVariantMap &in)
{
    const QString date = in.value(QStringLiteral("date")).toString();
    return { { "hours24", in.value(QStringLiteral("hours24"), true).toBool() }, { "seconds", in.value(QStringLiteral("seconds"), false).toBool() },
             { "date", date == QLatin1String("text") || date == QLatin1String("iso") ? date : QStringLiteral("numeric") },
             { "weekStart", in.value(QStringLiteral("weekStart")).toInt() == 7 ? 7 : 1 } };
}

QString SystemConfig::timeFormatFor(bool hours24, bool seconds)
{
    return hours24 ? (seconds ? QStringLiteral("HH:mm:ss") : QStringLiteral("HH:mm"))
                   : (seconds ? QStringLiteral("h:mm:ss AP") : QStringLiteral("h:mm AP"));
}

QString SystemConfig::dateFormatFor(const QString &style)
{
    return style == QLatin1String("iso") ? QStringLiteral("yyyy-MM-dd") : style == QLatin1String("text") ? QStringLiteral("ddd, d MMM")
                                                                                                           : QStringLiteral("dd.MM.yyyy");
}

void SystemConfig::setClock(const QString &key, const QVariant &value)
{
    QVariantMap c = m_clock;
    c.insert(key, value);
    c = normalizeClock(c);
    if (c == m_clock) return;
    m_clock = c;
    save();
    emit clockChanged();
}

QVariantMap SystemConfig::normalizeAccessibility(const QVariantMap &in)
{
    const auto on = [&](const char *key) { return in.value(QLatin1String(key), false).toBool(); };
    const double zoom = in.value(QStringLiteral("zoom"), 1.0).toDouble();
    return { { "zoom", zoom >= 1 ? qMin(zoom, 8.0) : 1.0 }, { "contrast", on("contrast") }, { "screenReader", on("screenReader") }, { "reduceMotion", on("reduceMotion") },
             { "stickyKeys", on("stickyKeys") }, { "mouseKeys", on("mouseKeys") },
             { "mouseKeysSpeed", qBound(200, in.value(QStringLiteral("mouseKeysSpeed"), 800).toInt(), 2000) } };
}

void SystemConfig::setAccessibility(const QString &key, const QVariant &value)
{
    QVariantMap m = m_accessibility;
    m.insert(key, value);
    m = normalizeAccessibility(m);
    if (m == m_accessibility) return;
    m_accessibility = m;
    save();
    emit accessibilityChanged();
}

QVariantMap SystemConfig::savedAccessibility()
{
    QFile f(path());
    return normalizeAccessibility(f.open(QIODevice::ReadOnly)
        ? QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("accessibility")).toObject().toVariantMap() : QVariantMap());
}

void SystemConfig::setCapsLock(const QString &mode)
{
    if (normalizeCaps(mode) == m_capsLock) return;
    m_capsLock = normalizeCaps(mode);
    save();
    emit keyboardChanged();
}

void SystemConfig::setNumLock(bool on)
{
    if (on == m_numLock) return;
    m_numLock = on;
    save();
    emit keyboardChanged();
}

void SystemConfig::setLocationEnabled(bool on)
{
    if (on == m_location) return;
    m_location = on;
    save();
    emit locationChanged();
}

void SystemConfig::setLocationApp(const QString &app, bool allow)
{
    if (app.isEmpty() || (m_locationApps.contains(app) && m_locationApps.value(app).toBool() == allow)) return;
    m_locationApps.insert(app, allow);
    save();
    emit locationChanged();
}

void SystemConfig::setRemoteApp(const QString &id, const QString &app, uint devices, bool capture)
{
    // jedna zgoda każdego rodzaju na program: nowa zastępuje poprzednią
    m_remoteApps.removeIf([&](const auto &it) { return !app.isEmpty() && it.value().toMap().value(QStringLiteral("app")).toString() == app
                                                             && it.value().toMap().value(QStringLiteral("capture")).toBool() == capture; });
    m_remoteApps.insert(id, QVariantMap { { "app", app }, { "devices", int(devices) }, { "capture", capture } });
    save();
    emit remoteAppsChanged();
}

void SystemConfig::forgetRemoteApp(const QString &id)
{
    if (!m_remoteApps.remove(id)) return;
    save();
    emit remoteAppsChanged();
}

void SystemConfig::forgetLocationApp(const QString &app)
{
    if (!m_locationApps.remove(app)) return;
    save();
    emit locationChanged();
}

void SystemConfig::setInputMethod(const QString &id)
{
    if (id == m_inputMethod) return;
    m_inputMethod = id;
    save();
    emit inputMethodChanged();
}

void SystemConfig::setCompose(const QString &key)
{
    if (normalizeCompose(key) == m_compose) return;
    m_compose = normalizeCompose(key);
    save();
    emit keyboardChanged();
}

void SystemConfig::setKeyRepeat(int delay, int rate)
{
    delay = qBound(150, delay, 1000); rate = qBound(0, rate, 60);
    if (delay == m_repeatDelay && rate == m_repeatRate) return;
    m_repeatDelay = delay; m_repeatRate = rate;
    save();
    emit keyRepeatChanged();
}

void SystemConfig::load()
{
    m_layouts.clear();
    QVariantMap root;
    QFile f(path());
    if (f.open(QIODevice::ReadOnly)) {
        const auto doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) root = doc.object().toVariantMap();
    }
    const QVariantMap kb = root.value(QStringLiteral("keyboard")).toMap();
    for (const QVariant &e : kb.value(QStringLiteral("layouts")).toList()) {
        const QVariantMap m = e.toMap();
        if (layoutExists(m.value(QStringLiteral("layout")).toString())) m_layouts << m;
    }
    if (m_layouts.isEmpty()) m_layouts = detectLayouts();
    m_toggle = kb.value(QStringLiteral("toggle"), QStringLiteral("alt_shift")).toString();
    m_capsLock = normalizeCaps(kb.value(QStringLiteral("capsLock")).toString());
    m_numLock = kb.value(QStringLiteral("numLock"), false).toBool();
    m_inputMethod = kb.value(QStringLiteral("inputMethod")).toString();
    m_compose = normalizeCompose(kb.value(QStringLiteral("compose")).toString());
    m_repeatDelay = qBound(150, kb.value(QStringLiteral("repeatDelay"), 400).toInt(), 1000);
    m_repeatRate = qBound(0, kb.value(QStringLiteral("repeatRate"), 40).toInt(), 60);
    m_mouse = normalizePointer(root.value(QStringLiteral("mouse")).toMap(), false);
    m_touchpad = normalizePointer(root.value(QStringLiteral("touchpad")).toMap(), true);
    m_clock = normalizeClock(root.value(QStringLiteral("clock")).toMap());
    m_accessibility = normalizeAccessibility(root.value(QStringLiteral("accessibility")).toMap());
    m_restoreWindows = root.value(QStringLiteral("session")).toMap().value(QStringLiteral("restoreWindows"), false).toBool();
    m_language = root.value(QStringLiteral("language"), QStringLiteral("auto")).toString();
    m_workspaces = qBound(1, root.value(QStringLiteral("workspaces"), 4).toInt(), 8);
    m_tablet = root.value(QStringLiteral("tablet")).toMap().value(QStringLiteral("mode"), QStringLiteral("auto")).toString();
    if (m_tablet != QLatin1String("on") && m_tablet != QLatin1String("off")) m_tablet = QStringLiteral("auto");
    m_scAny = root.value(QStringLiteral("screencast")).toMap().value(QStringLiteral("allowAny"), false).toBool();
    const QVariantMap gs = root.value(QStringLiteral("gestures")).toMap();
    m_gTouch = gs.value(QStringLiteral("touch"), true).toBool();
    m_gTouchpad = gs.value(QStringLiteral("touchpad"), true).toBool();
    m_gSens = qBound(0.5, gs.value(QStringLiteral("sensitivity"), 1.0).toDouble(), 1.5);
    m_gInvert = gs.value(QStringLiteral("invertWorkspace"), false).toBool();
    const QVariantMap dp = root.value(QStringLiteral("display")).toMap();
    const double savedBefore = m_savedScale;
    const bool first = !m_scaleLoaded;
    m_scaleLoaded = true;
    m_savedScale = qBound(1.0, dp.value(QStringLiteral("scale"), 1.0).toDouble(), 2.0);
    // KAFEL_SCALE (zmienna środowiska) ma pierwszeństwo przy starcie – tak Kafel faktycznie wystartował; potem
    // liczy się każda zmiana w Ustawieniach
    if (first) m_scale = qEnvironmentVariableIsEmpty("KAFEL_SCALE") ? m_savedScale : qBound(1.0, qEnvironmentVariable("KAFEL_SCALE").toDouble(), 2.0);
    else if (!qFuzzyCompare(savedBefore, m_savedScale)) m_scale = m_savedScale;
    m_scales.clear();
    const QVariantMap own = dp.value(QStringLiteral("scales")).toMap();
    for (auto it = own.cbegin(); it != own.cend(); ++it)
        if (const double v = it.value().toDouble(); v > 0) m_scales.insert(it.key(), qBound(1.0, v, 2.0));
    m_mode = dp.value(QStringLiteral("mode")).toMap();
    m_heads = dp.value(QStringLiteral("heads")).toMap();
    // dawny zapis: jeden tryb jednego wyjścia
    if (m_heads.isEmpty() && !m_mode.value(QStringLiteral("head")).toString().isEmpty())
        m_heads.insert(m_mode.value(QStringLiteral("head")).toString(),
                       QVariantMap { { "w", m_mode.value("w") }, { "h", m_mode.value("h") }, { "hz", m_mode.value("hz") } });
    m_rotations.clear();
    const QVariantMap turned = dp.value(QStringLiteral("rotations")).toMap();
    for (auto it = turned.cbegin(); it != turned.cend(); ++it)
        if (const int v = it.value().toInt(); v == 90 || v == 180 || v == 270) m_rotations.insert(it.key(), v);
    m_autoRotate = normalizeAutoRotate(dp.value(QStringLiteral("autoRotate")).toString());
    m_tearing = dp.value(QStringLiteral("tearing"), true).toBool();
    m_order = dp.value(QStringLiteral("order")).toStringList();
    m_primary = dp.value(QStringLiteral("primary")).toString();
    m_off = dp.value(QStringLiteral("off")).toStringList();
    m_mirror = dp.value(QStringLiteral("mirror")).toStringList();
    m_startScale = normalizeStartScale(dp.value(QStringLiteral("startScale"), 0.0).toDouble());
    const QVariantMap nl = root.value(QStringLiteral("nightLight")).toMap();
    normalizeNight(nl.value(QStringLiteral("mode"), QStringLiteral("off")).toString(), nl.value(QStringLiteral("temperature"), 3500).toInt(),
                   nl.value(QStringLiteral("from"), QStringLiteral("21:00")).toString(), nl.value(QStringLiteral("to"), QStringLiteral("07:00")).toString());
    const QVariantMap pw = root.value(QStringLiteral("power")).toMap();
    m_lockMinutes = qBound(0, pw.value(QStringLiteral("lockMinutes"), 10).toInt(), 24 * 60);
    m_lockOnSleep = pw.value(QStringLiteral("lockOnSleep"), true).toBool();
    m_autoMount = root.value(QStringLiteral("media")).toMap().value(QStringLiteral("autoMount"), true).toBool();
    m_desktopIcons = root.value(QStringLiteral("desktop")).toMap().value(QStringLiteral("icons"), false).toBool();
    m_updateNotify = root.value(QStringLiteral("updates")).toMap().value(QStringLiteral("notify"), true).toBool();
    m_soundBoost = root.value(QStringLiteral("sound")).toMap().value(QStringLiteral("boost"), false).toBool();
    m_shortcuts = root.value(QStringLiteral("shortcuts")).toMap();
    const QVariantMap location = root.value(QStringLiteral("location")).toMap();
    m_location = location.value(QStringLiteral("enabled"), false).toBool();
    m_remoteApps = root.value(QStringLiteral("remoteControl")).toMap();
    m_locationApps = location.value(QStringLiteral("apps")).toMap();
    m_notifications = normalizeNotifications(root.value(QStringLiteral("notifications")).toMap());
    m_power = normalizePower(pw);
    m_blankMinutes = qBound(0, pw.value(QStringLiteral("blankMinutes"), 15).toInt(), 24 * 60);
    const QVariantMap ap = root.value(QStringLiteral("appearance")).toMap();
    m_qtStyle = ap.value(QStringLiteral("qtStyle")).toString();
    m_gtkTheme = ap.value(QStringLiteral("gtkTheme")).toString();
    m_iconTheme = ap.value(QStringLiteral("iconTheme")).toString();
    m_look = normalizeLook(ap);
    m_accent = QColor(ap.value(QStringLiteral("accent")).toString()).isValid() ? QColor(ap.value(QStringLiteral("accent")).toString()).name() : QString();
    if (m_accent.isEmpty()) m_accent = accentColor();      // dawny zapis (start.json) albo domyślny
    m_haveAppearance = ap.contains(QStringLiteral("scheme"));
    m_scheme = m_haveAppearance ? ap.value(QStringLiteral("scheme")).toString() : (detectDark() ? QStringLiteral("dark") : QStringLiteral("light"));
}

void SystemConfig::save() const
{
    QJsonObject kb{ { "layouts", QJsonArray::fromVariantList(m_layouts) }, { "toggle", m_toggle }, { "capsLock", m_capsLock }, { "numLock", m_numLock }, { "compose", m_compose }, { "inputMethod", m_inputMethod },
                    { "repeatDelay", m_repeatDelay }, { "repeatRate", m_repeatRate } };
    QJsonObject power = QJsonObject::fromVariantMap(m_power);
    power.insert(QStringLiteral("lockMinutes"), m_lockMinutes);
    power.insert(QStringLiteral("lockOnSleep"), m_lockOnSleep);
    power.insert(QStringLiteral("blankMinutes"), m_blankMinutes);
    QJsonObject appearance = QJsonObject::fromVariantMap(m_look);
    for (const auto &[key, value] : { std::pair<const char *, QString>{ "scheme", m_scheme }, { "qtStyle", m_qtStyle }, { "gtkTheme", m_gtkTheme }, { "iconTheme", m_iconTheme }, { "accent", m_accent } })
        appearance.insert(QLatin1String(key), value);
    QJsonObject root{ { "keyboard", kb }, { "mouse", QJsonObject::fromVariantMap(m_mouse) }, { "touchpad", QJsonObject::fromVariantMap(m_touchpad) },
                      { "clock", QJsonObject::fromVariantMap(m_clock) },
                      { "accessibility", QJsonObject::fromVariantMap(m_accessibility) },
                      { "session", QJsonObject{ { "restoreWindows", m_restoreWindows } } },
                      { "shortcuts", QJsonObject::fromVariantMap(m_shortcuts) },
                      { "notifications", QJsonObject::fromVariantMap(m_notifications) },
                      { "remoteControl", QJsonObject::fromVariantMap(m_remoteApps) }, { "location", QJsonObject{ { "enabled", m_location }, { "apps", QJsonObject::fromVariantMap(m_locationApps) } } },
                      { "media", QJsonObject{ { "autoMount", m_autoMount } } },
                      { "updates", QJsonObject{ { "notify", m_updateNotify } } },
                      { "sound", QJsonObject{ { "boost", m_soundBoost } } },
                      { "desktop", QJsonObject{ { "icons", m_desktopIcons } } },
                      { "language", m_language }, { "workspaces", m_workspaces }, { "tablet", QJsonObject{ { "mode", m_tablet } } }, { "screencast", QJsonObject{ { "allowAny", m_scAny } } }, { "appearance", appearance },
                      { "display", QJsonObject{ { "scale", m_savedScale }, { "scales", QJsonObject::fromVariantMap(m_scales) }, { "startScale", m_startScale }, { "mode", QJsonObject::fromVariantMap(m_mode) },
                                                { "heads", QJsonObject::fromVariantMap(m_heads) }, { "order", QJsonArray::fromStringList(m_order) },
                                                { "rotations", QJsonObject::fromVariantMap(m_rotations) }, { "autoRotate", m_autoRotate }, { "tearing", m_tearing },
                                                { "primary", m_primary }, { "off", QJsonArray::fromStringList(m_off) }, { "mirror", QJsonArray::fromStringList(m_mirror) } } },
                      { "nightLight", QJsonObject{ { "mode", m_nightMode }, { "temperature", m_nightTemp }, { "from", m_nightFrom }, { "to", m_nightTo } } },
                      { "gestures", QJsonObject{ { "touch", m_gTouch }, { "touchpad", m_gTouchpad }, { "sensitivity", m_gSens }, { "invertWorkspace", m_gInvert } } },
                      { "power", power } };
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSaveFile f(path());
    if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) qWarning("kafel: ustawienia nie zapisane (%s): %s", qPrintable(path()), qPrintable(f.errorString()));
    writeSessionEnv();
}

// Zmienne dla skryptu sesji (Kafel potrzebuje układu, zanim wstanie interfejs). Tylko bezpieczne znaki.
void SystemConfig::writeSessionEnv() const
{
    auto safe = [](const QString &s) { static const QRegularExpression re(QStringLiteral("[^A-Za-z0-9_:,.+-]")); QString c = s; return c.remove(re); };
    QSaveFile f(envPath());
    if (!f.open(QIODevice::WriteOnly)) return;
    QString text;
    text += QStringLiteral("XKB_DEFAULT_LAYOUT=%1\n").arg(safe(keyboardLayout()));
    text += QStringLiteral("XKB_DEFAULT_VARIANT=%1\n").arg(safe(keyboardVariant()));
    text += QStringLiteral("XKB_DEFAULT_OPTIONS=%1\n").arg(safe(keyboardOptions()));
    // kursor sprzętowy powstaje przed oknem Kafla; nazwę ze znakami spoza listy Kafel ustawi sam chwilę później
    const QString cursor = m_look.value(QStringLiteral("cursor")).toString();
    if (!cursor.isEmpty() && safe(cursor) == cursor) text += QStringLiteral("XCURSOR_THEME=%1\n").arg(cursor);
    text += QStringLiteral("XCURSOR_SIZE=%1\n").arg(m_look.value(QStringLiteral("cursorSize")).toInt());
    text += QStringLiteral("KAFEL_SCALE=%1\n").arg(QString::number(m_savedScale, 'f', 2));
    f.write(text.toUtf8());
    f.commit();
}

QString SystemConfig::keyboardLayout() const
{
    QStringList l; for (const QVariant &e : m_layouts) l << e.toMap().value(QStringLiteral("layout")).toString();
    return l.join(',');
}
QString SystemConfig::keyboardVariant() const
{
    QStringList l; bool any = false;
    for (const QVariant &e : m_layouts) { const QString v = e.toMap().value(QStringLiteral("variant")).toString(); any |= !v.isEmpty(); l << v; }
    return any ? l.join(',') : QString();
}
QString SystemConfig::keyboardOptions() const
{
    QStringList o;
    if (m_layouts.size() > 1) o << toggleOption(m_toggle);
    // Caps Lock jako przełącznik układów ma pierwszeństwo przed inną rolą tego klawisza
    if (m_layouts.size() < 2 || m_toggle != QLatin1String("caps")) o << capsOption(m_capsLock);
    o << composeOption(m_compose);
    o.removeAll(QString());
    return o.join(',');
}
QStringList SystemConfig::layoutCodes() const
{
    QStringList l; for (const QVariant &e : m_layouts) l << e.toMap().value(QStringLiteral("layout")).toString();
    return l;
}

void SystemConfig::setKeyboard(const QVariantList &layouts, const QString &toggle)
{
    if (layouts.isEmpty()) return;
    m_layouts = layouts; m_toggle = toggle;
    save();
    emit keyboardChanged();
}

void SystemConfig::setGestureTuning(double sensitivity, bool invertWorkspace)
{
    m_gSens = qBound(0.5, sensitivity, 1.5); m_gInvert = invertWorkspace;
    save();
    emit gesturesChanged();
}

void SystemConfig::setScreencastAllowAny(bool on)
{
    m_scAny = on;
    save();
    emit screencastChanged();
}

void SystemConfig::setLanguage(const QString &code)
{
    if (code == m_language) return;
    m_language = code;
    save();
    emit languageChanged();
}

void SystemConfig::setWorkspaces(int n)
{
    m_workspaces = qBound(1, n, 8);
    save();
    emit workspacesChanged();
}

void SystemConfig::setTabletMode(const QString &mode)
{
    const QString m = (mode == QLatin1String("on") || mode == QLatin1String("off")) ? mode : QStringLiteral("auto");
    if (m == m_tablet) return;
    m_tablet = m;
    save();
    emit tabletModeChanged();
}

void SystemConfig::setGestures(bool touch, bool touchpad)
{
    m_gTouch = touch; m_gTouchpad = touchpad;
    save();
    emit gesturesChanged();
}

void SystemConfig::setDisplayMode(const QString &head, int w, int h, double hz)
{
    m_mode = { { "head", head }, { "w", w }, { "h", h }, { "hz", hz } };
    m_heads.insert(head, QVariantMap { { "w", w }, { "h", h }, { "hz", hz } });
    save();
    emit displayChanged();
}

void SystemConfig::setDisplayLayout(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror)
{
    if (order == m_order && primary == m_primary && off == m_off && mirror == m_mirror) return;
    m_order = order;
    m_primary = primary;
    m_off = off;
    m_off.removeAll(primary);           // ekran główny zawsze włączony
    m_mirror = mirror;
    m_mirror.removeAll(primary);
    save();
    emit displayChanged();
}

void SystemConfig::setRestoreWindows(bool on)
{
    if (on == m_restoreWindows) return;
    m_restoreWindows = on;
    save();
    emit restoreWindowsChanged();
}

void SystemConfig::setTearing(bool on)
{
    if (on == m_tearing) return;
    m_tearing = on;
    save();
    emit displayChanged();
}

void SystemConfig::setScreenRotation(const QString &screen, int degrees)
{
    if (screen.isEmpty() || degrees == m_rotations.value(screen).toInt()) return;
    if (degrees == 90 || degrees == 180 || degrees == 270) m_rotations.insert(screen, degrees);
    else m_rotations.remove(screen);
    save();
    emit displayChanged();
}

void SystemConfig::setAutoRotate(const QString &mode)
{
    if (normalizeAutoRotate(mode) == m_autoRotate) return;
    m_autoRotate = normalizeAutoRotate(mode);
    save();
    emit displayChanged();
}

void SystemConfig::setStartScale(double scale)
{
    scale = normalizeStartScale(scale);
    if (qFuzzyCompare(scale + 1, m_startScale + 1)) return;
    m_startScale = scale;
    save();
    emit startScaleChanged();
}

void SystemConfig::setDisplayScale(double scale)
{
    m_scale = m_savedScale = qBound(1.0, scale, 2.0);
    save();
    emit displayChanged();
}

void SystemConfig::setScreenScale(const QString &screen, double scale, bool only)
{
    scale = qBound(1.0, scale, 2.0);
    if (only) {
        m_scale = m_savedScale = scale;
        m_scales.remove(screen);
    } else {
        m_scales.insert(screen, scale);
    }
    save();
    emit displayChanged();
}

void SystemConfig::setPower(int lockMinutes, bool lockOnSleep)
{
    m_lockMinutes = qBound(0, lockMinutes, 24 * 60);
    m_lockOnSleep = lockOnSleep;
    save();
    emit powerChanged();
}

void SystemConfig::normalizeNight(const QString &mode, int temperature, const QString &from, const QString &to)
{
    m_nightMode = (mode == QLatin1String("schedule") || mode == QLatin1String("always")) ? mode : QStringLiteral("off");
    m_nightTemp = qBound(2500, temperature, 6000);
    const QTime f = QTime::fromString(from, QStringLiteral("HH:mm")), t = QTime::fromString(to, QStringLiteral("HH:mm"));
    m_nightFrom = f.isValid() ? f.toString(QStringLiteral("HH:mm")) : QStringLiteral("21:00");
    m_nightTo = t.isValid() ? t.toString(QStringLiteral("HH:mm")) : QStringLiteral("07:00");
}

void SystemConfig::setNightLight(const QString &mode, int temperature, const QString &from, const QString &to)
{
    const QStringList before { m_nightMode, QString::number(m_nightTemp), m_nightFrom, m_nightTo };
    normalizeNight(mode, temperature, from, to);
    if (before == QStringList { m_nightMode, QString::number(m_nightTemp), m_nightFrom, m_nightTo }) return;
    save();
    emit nightLightChanged();
}

void SystemConfig::setDesktopIcons(bool on)
{
    if (on == m_desktopIcons) return;
    m_desktopIcons = on;
    save();
    emit desktopChanged();
}

void SystemConfig::setAutoMount(bool on)
{
    m_autoMount = on;
    save();
    emit mediaChanged();
}

void SystemConfig::setUpdateNotify(bool on)
{
    if (on == m_updateNotify) return;
    m_updateNotify = on;
    save();
    emit updateNotifyChanged();
}

void SystemConfig::setSoundBoost(bool on)
{
    if (on == m_soundBoost) return;
    m_soundBoost = on;
    save();
    emit soundBoostChanged();
}

void SystemConfig::setShortcuts(const QVariantMap &map)
{
    // przez JSON: ta sama postać co po odczycie z pliku, więc obserwator pliku nie widzi zmiany drugi raz
    const QVariantMap plain = QJsonObject::fromVariantMap(map).toVariantMap();
    if (plain == m_shortcuts) return;
    m_shortcuts = plain;
    save();
    emit shortcutsChanged();
}

QVariantMap SystemConfig::normalizeNotifications(const QVariantMap &map)
{
    QVariantMap apps;
    const QVariantMap in = map.value(QStringLiteral("apps")).toMap();
    for (auto it = in.begin(); it != in.end(); ++it) {
        const QVariantMap r = it->toMap();
        const QString show = r.value(QStringLiteral("show")).toString();
        apps.insert(it.key(), QVariantMap{ { "name", r.value(QStringLiteral("name"), it.key()).toString() }, { "icon", r.value(QStringLiteral("icon")).toString() },
                                           { "show", show == QLatin1String("list") || show == QLatin1String("off") ? show : QStringLiteral("all") },
                                           { "sound", r.value(QStringLiteral("sound"), true).toBool() }, { "priority", r.value(QStringLiteral("priority"), false).toBool() } });
    }
    const auto time = [&map](const char *key, const char *def) {
        const QTime t = QTime::fromString(map.value(QLatin1String(key)).toString(), QStringLiteral("HH:mm"));
        return t.isValid() ? t.toString(QStringLiteral("HH:mm")) : QString::fromLatin1(def);
    };
    const QString lock = map.value(QStringLiteral("lock")).toString();
    return { { "quietHours", map.value(QStringLiteral("quietHours"), false).toBool() }, { "quietFrom", time("quietFrom", "22:00") }, { "quietTo", time("quietTo", "07:00") },
             { "lock", lock == QLatin1String("apps") || lock == QLatin1String("all") ? lock : QStringLiteral("count") },
             { "dnd", map.value(QStringLiteral("dnd"), false).toBool() }, { "sounds", map.value(QStringLiteral("sounds"), true).toBool() },
             { "volume", qBound(0.0, map.value(QStringLiteral("volume"), 0.7).toDouble(), 1.0) }, { "apps", apps } };
}

void SystemConfig::setNotification(const QString &key, const QVariant &value)
{
    QVariantMap map = m_notifications;
    map.insert(key, value);
    map = normalizeNotifications(map);
    if (map == m_notifications) return;
    m_notifications = map;
    save();
    emit notificationsChanged();
}

void SystemConfig::setNotificationRule(const QString &app, const QString &key, const QVariant &value)
{
    QVariantMap apps = m_notifications.value(QStringLiteral("apps")).toMap(), rule = apps.value(app).toMap();
    rule.insert(key, value);
    apps.insert(app, rule);
    setNotification(QStringLiteral("apps"), apps);
}

void SystemConfig::addNotificationApp(const QString &app, const QString &name, const QString &icon)
{
    QVariantMap apps = m_notifications.value(QStringLiteral("apps")).toMap();
    if (apps.contains(app) || apps.size() >= 100) return;               // program z losową nazwą nie rozdmucha pliku
    apps.insert(app, QVariantMap{ { "name", name }, { "icon", icon } });
    setNotification(QStringLiteral("apps"), apps);
}

// sleepBattery/sleepAc: uśpienie po tylu minutach bezczynności (0 = nigdy); hibernateAfterSleep: uśpiony komputer po czasie
// (HibernateDelaySec) przechodzi w hibernację; powerButton: ask|suspend|hibernate|poweroff|nothing; lidAction:
// suspend|hibernate|lock|nothing (bez drugiego monitora); criticalAction (prawie pusta bateria): suspend|hibernate|nothing
QVariantMap SystemConfig::normalizePower(const QVariantMap &m)
{
    const auto minutes = [&](const char *key, int def) { return qBound(0, m.value(QLatin1String(key), def).toInt(), 24 * 60); };
    const auto pick = [&](const char *key, const QStringList &allowed, const QString &def) {
        const QString v = m.value(QLatin1String(key)).toString();
        return allowed.contains(v) ? v : def;
    };
    const QString suspend = QStringLiteral("suspend"), hibernate = QStringLiteral("hibernate"), nothing = QStringLiteral("nothing");
    // do wersji 0.4.0 był tylko wyłącznik criticalSleep
    const QString critical = m.value(QStringLiteral("criticalSleep"), true).toBool() ? suspend : nothing;
    return { { "sleepBattery", minutes("sleepBattery", 30) }, { "sleepAc", minutes("sleepAc", 0) },
             { "hibernateAfterSleep", m.value(QStringLiteral("hibernateAfterSleep"), false).toBool() },
             { "fingerprint", m.value(QStringLiteral("fingerprint"), true).toBool() },       // odblokowanie ekranu palcem
             { "powerButton", pick("powerButton", { QStringLiteral("ask"), suspend, hibernate, QStringLiteral("poweroff"), nothing }, QStringLiteral("ask")) },
             { "lidAction", pick("lidAction", { suspend, hibernate, QStringLiteral("lock"), nothing }, suspend) },
             { "lidScreenOff", m.value(QStringLiteral("lidScreenOff"), true).toBool() },     // z drugim monitorem: zgaś panel
             { "criticalAction", pick("criticalAction", { suspend, hibernate, nothing }, critical) } };
}

void SystemConfig::setPowerOption(const QString &name, const QVariant &value)
{
    QVariantMap m = m_power;
    m.insert(name, value);
    m = normalizePower(m);
    if (m == m_power) return;
    m_power = m;
    save();
    emit powerChanged();
}

void SystemConfig::setBlankMinutes(int minutes)
{
    m_blankMinutes = qBound(0, minutes, 24 * 60);
    save();
    emit powerChanged();
}

void SystemConfig::setAccent(const QString &color)
{
    const QColor c(color);
    if (!c.isValid() || c.name() == m_accent) return;
    m_accent = c.name();
    save();
    emit appearanceChanged();
}

QString SystemConfig::accentColor()
{
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kafel/");
    auto read = [](const QString &file, const char *group) {
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly)) return QString();
        return QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String(group)).toObject().value(QStringLiteral("accent")).toString();
    };
    for (const QString &a : { read(cfg + QStringLiteral("system.json"), "appearance"), read(cfg + QStringLiteral("start.json"), "settings") })
        if (QColor(a).isValid()) return QColor(a).name();
    return QStringLiteral("#4a2a8c");
}

// ---------- stosowanie wyglądu w tle ----------
namespace {
std::mutex applyMutex;
std::condition_variable applyDone;
bool applyRunning = false, applyAgain = false;
}

void SystemConfig::applyAppearance()
{
    {
        std::lock_guard<std::mutex> lock(applyMutex);
        if (applyRunning) { applyAgain = true; return; }
        applyRunning = true;
    }
    m_applying = true;
    emit applyingChanged();
    std::thread([self = QPointer<SystemConfig>(this)] {
        for (;;) {
            applySessionAppearance();          // czyta aktualny system.json – ostatnie kliknięcie wygrywa
            std::lock_guard<std::mutex> lock(applyMutex);
            if (!applyAgain) { applyRunning = false; break; }
            applyAgain = false;
        }
        applyDone.notify_all();
        QMetaObject::invokeMethod(qApp, [self] {
            if (self) { self->m_applying = false; emit self->applyingChanged(); }
        }, Qt::QueuedConnection);
    }).detach();
}

void SystemConfig::waitForApply()
{
    std::unique_lock<std::mutex> lock(applyMutex);
    applyDone.wait_for(lock, std::chrono::seconds(20), [] { return !applyRunning; });
}

void SystemConfig::setQtStyle(const QString &style)
{
    m_qtStyle = style;
    save();
    emit appearanceChanged();
}

void SystemConfig::setIconTheme(const QString &theme)
{
    m_iconTheme = theme;
    save();
    emit appearanceChanged();
}

void SystemConfig::setGtkTheme(const QString &theme)
{
    m_gtkTheme = theme;
    save();
    emit appearanceChanged();
}

QVariantMap SystemConfig::normalizeLook(const QVariantMap &m)
{
    const auto text = [&](const char *key) { return m.value(QLatin1String(key)).toString().remove(QLatin1Char('\n')).trimmed(); };
    const auto size = [&](const char *key, int low, int def, int high) { const int v = m.value(QLatin1String(key), def).toInt(); return v < low || v > high ? def : v; };
    return { { "font", text("font") }, { "fontSize", size("fontSize", 7, 10, 20) }, { "mono", text("mono") }, { "monoSize", size("monoSize", 7, 10, 20) },
             { "cursor", text("cursor") }, { "cursorSize", size("cursorSize", 16, 24, 64) } };
}

void SystemConfig::setLook(const QString &key, const QVariant &value)
{
    QVariantMap m = m_look;
    m.insert(key, value);
    m = normalizeLook(m);
    if (m == m_look) return;
    m_look = m;
    save();
    emit appearanceChanged();
}

void SystemConfig::setScheme(const QString &scheme)
{
    m_scheme = scheme; m_haveAppearance = true;
    save();
    emit appearanceChanged();
}

bool SystemConfig::ensureDefaults()
{
    if (QFile::exists(path())) {
        if (!QFile::exists(envPath())) writeSessionEnv();
        return false;
    }
    // pierwszy raz: zapisz wykryte wartości i zastosuj motyw GTK zgodny z Plasmą
    m_scheme = detectDark() ? QStringLiteral("dark") : QStringLiteral("light");
    m_haveAppearance = true;
    save();
    applyScheme(m_scheme, false);
    return true;
}

void SystemConfig::applySessionAppearance()
{
    // bez obiektu SystemConfig (obserwator plików) – funkcja działa też w wątku tła
    QJsonObject ap;
    {
        QFile f(path());
        if (f.open(QIODevice::ReadOnly)) ap = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("appearance")).toObject();
    }
    const QString scheme = ap.contains(QStringLiteral("scheme")) ? ap.value(QStringLiteral("scheme")).toString()
                                                                 : (detectDark() ? QStringLiteral("dark") : QStringLiteral("light"));
    applyScheme(scheme, true);          // też motyw GTK (applyGtkTheme) i schemat kolorów KDE
    // ikony tylko wybrane jawnie – inaczej zostają takie, jakie są w systemie
    if (!ap.value(QStringLiteral("iconTheme")).toString().isEmpty()) applyIconTheme(ap.value(QStringLiteral("iconTheme")).toString());
    const QVariantMap look = normalizeLook(ap.toVariantMap());
    applyFonts(look);
    applyCursor(look);
    applyAccessibility();
}

// ---------- motyw ----------
static void runQuiet(const QString &program, const QStringList &args)
{
    if (QStandardPaths::findExecutable(program).isEmpty()) return;
    QProcess p;
    // narzędzia (plasma-apply-colorscheme to program Qt) nie potrzebują ekranu – bez tego po końcu sesji
    // (brak gniazda Wayland) kończą się błędem, a w sesji łączyłyby się z hostem zamiast z Kaflem
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    p.setProcessEnvironment(env);
    p.start(program, args);
    p.waitForFinished(5000);
}

void SystemConfig::applyScheme(const QString &scheme, bool plasma)
{
    const bool dark = scheme == QLatin1String("dark");
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);

    // GTK 4 / libadwaita i portal: color-scheme; GTK 3: nazwa motywu + preferencja ciemnego
    runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"),
                                            QStringLiteral("color-scheme"), dark ? QStringLiteral("prefer-dark") : QStringLiteral("default") });
    QString configured;
    {
        QFile f(path());
        if (f.open(QIODevice::ReadOnly))
            configured = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("appearance")).toObject().value(QStringLiteral("gtkTheme")).toString();
    }
    applyGtkTheme(configured, scheme);
    for (const QString &ver : { QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0") })
        SharedConfig::iniSet(cfg + QLatin1Char('/') + ver + QStringLiteral("/settings.ini"), QStringLiteral("Settings"),
                             QStringLiteral("gtk-application-prefer-dark-theme"), dark ? QStringLiteral("1") : QStringLiteral("0"));
    // KDE / Qt (platformtheme „kde” czyta kdeglobals)
    if (plasma && !QStandardPaths::findExecutable(QStringLiteral("plasma-apply-colorscheme")).isEmpty()) {
        writeKdeColorSchemes();
        const QString want = kdeColorSchemeName(scheme);
        const QString cur = SharedConfig::iniGet(cfg + QStringLiteral("/kdeglobals"), QStringLiteral("General"), QStringLiteral("ColorScheme"));
        // plasma-apply-colorscheme pomija schemat, który już jest ustawiony – a nasz mógł się zmienić (akcent).
        // Wtedy na chwilę drugi z pary, potem właściwy: kdeglobals dostaje nowe kolory, programy KDE je przeładowują.
        if (cur == want && (want == QLatin1String("Kafel") || want == QLatin1String("KafelDark")))
            runQuiet(QStringLiteral("plasma-apply-colorscheme"), { want == QLatin1String("Kafel") ? QStringLiteral("KafelDark") : QStringLiteral("Kafel") });
        runQuiet(QStringLiteral("plasma-apply-colorscheme"), { want });
    }
}


// ---------- motyw GTK „Kafel” ----------
namespace {
struct Pal { QString bg, panel, hover, text, sub, line; };
Pal palette(bool dark)
{
    if (SystemConfig::savedAccessibility().value(QStringLiteral("contrast")).toBool())
        return dark ? Pal { "#000000", "#000000", "#333333", "#ffffff", "#e6e6e6", "#ffffff" }
                    : Pal { "#ffffff", "#ffffff", "#d0d0d0", "#000000", "#262626", "#000000" };
    return dark ? Pal { "#1c1c20", "#27272c", "#34343b", "#f2f2f4", "#a9a9b2", "#3b3b44" }
                : Pal { "#f3f3f6", "#ffffff", "#e9e9ee", "#1a1a1d", "#62626c", "#d9d9e0" };
}

// Wspólne nadpisania (kolory + płaski, kwadratowy wygląd) dla GTK 3 i GTK 4
QString gtkOverrides(bool dark, const QString &accent, bool gtk4)
{
    const Pal p = palette(dark);
    const QColor acc(accent);
    const QString link = dark ? QColor::fromRgbF(acc.redF() * 0.55 + 0.45, acc.greenF() * 0.55 + 0.45, acc.blueF() * 0.55 + 0.45).name() : accent;
    QString css;
    auto def = [&](const char *name, const QString &val) { css += QStringLiteral("@define-color %1 %2;\n").arg(QLatin1String(name), val); };
    // Nazwy kolorów GTK 3 / Adwaita
    def("theme_selected_bg_color", accent); def("theme_selected_fg_color", QStringLiteral("#ffffff"));
    def("theme_unfocused_selected_bg_color", accent); def("theme_unfocused_selected_fg_color", QStringLiteral("#ffffff"));
    def("link_color", link); def("link_visited_color", p.sub);
    def("theme_bg_color", p.bg); def("theme_base_color", p.panel);
    def("theme_fg_color", p.text); def("theme_text_color", p.text);
    def("theme_unfocused_bg_color", p.bg); def("theme_unfocused_base_color", p.panel);
    def("theme_unfocused_fg_color", p.sub); def("theme_unfocused_text_color", p.sub);
    def("borders", p.line); def("unfocused_borders", p.line);
    def("insensitive_bg_color", p.bg); def("insensitive_fg_color", p.sub);
    def("theme_hover_bg_color", p.hover);
    // Nazwy kolorów libadwaita / GTK 4
    def("accent_color", link); def("accent_bg_color", accent); def("accent_fg_color", QStringLiteral("#ffffff"));
    def("window_bg_color", p.bg); def("window_fg_color", p.text);
    def("view_bg_color", p.panel); def("view_fg_color", p.text);
    def("headerbar_bg_color", p.panel); def("headerbar_fg_color", p.text); def("headerbar_border_color", p.line);
    def("headerbar_backdrop_color", p.bg);
    def("card_bg_color", p.panel); def("card_fg_color", p.text);
    def("popover_bg_color", p.panel); def("popover_fg_color", p.text);
    def("dialog_bg_color", p.bg); def("dialog_fg_color", p.text);
    def("sidebar_bg_color", p.panel); def("sidebar_fg_color", p.text); def("sidebar_backdrop_color", p.bg);
    def("secondary_sidebar_bg_color", p.bg); def("secondary_sidebar_fg_color", p.text);

    // Wbudowany Adwaita (GTK 3) używa gotowych kolorów, nie nazw – dlatego jawne reguły; prefiks „window” podnosi
    // specyficzność ponad regułami Adwaity.
    css += QStringLiteral(R"CSS(
/* Wygląd Kafla: płasko, kwadratowo, akcent z ustawień.
   Każda reguła stanu ustawia też background-image: none – Adwaita maluje stany gradientem/obrazem,
   który inaczej przykrywa nasz kolor tła. */
window.background, window.background.csd { background-color: %BG%; color: %TEXT%; }
window.csd, window.csd decoration, window decoration, window.csd.popup decoration { border-radius: 0; }
window label { text-shadow: none; }

/* --- przyciski --- */
window button { background-image: none; background-color: %PANEL%; color: %TEXT%; border: 1px solid %LINE%;
                border-radius: 0; box-shadow: none; text-shadow: none; -gtk-icon-shadow: none; outline-color: %ACCENT%; }
window button:hover { background-image: none; background-color: %HOVER%; }
window button:active, window button:checked, window button:checked:hover {
  background-image: none; background-color: %ACCENT%; color: #ffffff; border-color: %ACCENT%; }
window button:checked:backdrop { background-image: none; background-color: %ACCENT%; color: rgba(255,255,255,0.8); }
window button:disabled { background-image: none; background-color: %BG%; color: %SUB%; border-color: %LINE%; }
window button:checked:disabled { background-color: %ACCENT_DIM%; color: rgba(255,255,255,0.7); }
window button.flat, window button.image-button.flat, window button.circular.flat {
  background-image: none; background-color: transparent; border-color: transparent; }
window button.flat:hover { background-image: none; background-color: %HOVER%; }
window button.flat:active, window button.flat:checked { background-image: none; background-color: %ACCENT%; color: #ffffff; }
window button.suggested-action, window button.default { background-image: none; background-color: %ACCENT%; color: #ffffff; border-color: %ACCENT%; }
window button.suggested-action:hover, window button.default:hover { background-color: %ACCENT_HI%; }
window button.destructive-action { background-image: none; background-color: #c0392b; color: #ffffff; border-color: #c0392b; }
window button.destructive-action:hover { background-color: #d24a3c; }
window button.circular { border-radius: 0; }
window .linked > button, window .linked > entry, window .linked > combobox > box > button { border-radius: 0; }
window link, window button.link, window *:link { color: %LINK%; }

/* --- pola tekstowe --- */
window entry, window spinbutton { background-image: none; background-color: %PANEL%; color: %TEXT%; border: 1px solid %LINE%;
                                  border-radius: 0; box-shadow: none; outline: none; }
window entry:focus, window entry:focus-within, window spinbutton:focus, window spinbutton:focus-within {
  border-color: %ACCENT%; box-shadow: inset 0 0 0 1px %ACCENT%; }
window entry:disabled, window spinbutton:disabled { background-color: %BG%; color: %SUB%; }
window spinbutton button { border-radius: 0; background-color: %PANEL%; border-color: %LINE%; }
window selection, window entry selection, window textview text selection, window label selection {
  background-color: %ACCENT%; color: #ffffff; }

/* --- pola wyboru --- */
window check, window radio { background-image: none; background-color: %PANEL%; color: #ffffff; border: 2px solid %SUB%;
                             border-radius: 0; box-shadow: none; -gtk-icon-shadow: none; }
window radio { border-radius: 9999px; }
window check:hover, window radio:hover { border-color: %TEXT%; }
window check:checked, window check:indeterminate, window radio:checked, window radio:indeterminate {
  background-image: none; background-color: %ACCENT%; border-color: %ACCENT%; color: #ffffff; }
window check:disabled, window radio:disabled { border-color: %LINE%; background-color: %BG%; }
window check:checked:disabled, window radio:checked:disabled { background-color: %ACCENT_DIM%; border-color: %ACCENT_DIM%; }

/* przełącznik: prostokąt z obramowaniem i blokiem, włączony = akcent (jak przełączniki w Ustawieniach Kafla) */
window switch { background-image: none; background-color: %PANEL%; border: 2px solid %TEXT%; border-radius: 0;
                box-shadow: none; color: transparent; outline-color: %ACCENT%; }
window switch:checked { background-image: none; background-color: %ACCENT%; border-color: %ACCENT%; }
window switch:disabled { border-color: %LINE%; background-color: %BG%; }
window switch slider { background-image: none; background-color: %TEXT%; border: none; border-radius: 0; box-shadow: none; }
window switch:checked slider { background-color: #ffffff; }
window switch:disabled slider { background-color: %LINE%; }
window switch image { color: transparent; -gtk-icon-source: none; }

/* --- suwaki i paski postępu: tylko kolory i kształt, geometria jak w Adwaicie --- */
window scale trough, window progressbar trough, window levelbar trough {
  background-image: none; background-color: %LINE%; border-color: %LINE%; border-radius: 0; box-shadow: none; }
window scale highlight, window scale fill, window progressbar progress {
  background-image: none; background-color: %ACCENT%; border-color: %ACCENT%; border-radius: 0; box-shadow: none; }
window levelbar block { border-radius: 0; }
window levelbar block.filled, window levelbar block.low, window levelbar block.high, window levelbar block.full {
  background-image: none; background-color: %ACCENT%; border-color: %ACCENT%; }
window levelbar block.empty { background-color: %LINE%; border-color: %LINE%; }
window scale slider { background-image: none; background-color: %TEXT%; border-color: %TEXT%; border-radius: 0; box-shadow: none; outline: none; }
window scale slider:hover, window scale slider:active { background-color: %ACCENT%; border-color: %ACCENT%; }
window scale:disabled slider { background-color: %LINE%; border-color: %LINE%; }
window scale:disabled highlight { background-color: %ACCENT_DIM%; border-color: %ACCENT_DIM%; }

/* --- karty --- */
window notebook > header { background-color: %BG%; border-color: %LINE%; }
window notebook > header > tabs > tab { background-image: none; background-color: %BG%; color: %SUB%; border-radius: 0;
                                        border-color: transparent; box-shadow: none; }
window notebook > header > tabs > tab:hover { background-color: %HOVER%; color: %TEXT%; }
window notebook > header > tabs > tab:checked { background-color: %PANEL%; color: %TEXT%; box-shadow: inset 0 -3px %ACCENT%; }
window notebook > header.left > tabs > tab:checked { box-shadow: inset 3px 0 %ACCENT%; }
window notebook > header.right > tabs > tab:checked { box-shadow: inset -3px 0 %ACCENT%; }
window notebook > header.bottom > tabs > tab:checked { box-shadow: inset 0 3px %ACCENT%; }
window notebook > stack:not(:only-child) { background-color: %PANEL%; }

/* --- pasek tytułu (CSD): płaskie przyciski, czerwone „zamknij” --- */
window headerbar, window .titlebar { background-image: none; background-color: %PANEL%; color: %TEXT%; border-color: %LINE%;
                                     border-radius: 0; box-shadow: none; }
window headerbar:backdrop, window .titlebar:backdrop { background-color: %BG%; }
window headerbar button:not(.suggested-action):not(.destructive-action):not(:checked):not(:active),
window .titlebar button:not(.suggested-action):not(.destructive-action):not(:checked):not(:active) {
  background-color: transparent; border-color: transparent; }
window headerbar button:hover:not(.suggested-action):not(.destructive-action):not(:checked),
window .titlebar button:hover:not(.suggested-action):not(.destructive-action):not(:checked) { background-color: %HOVER%; }
window headerbar .linked > button:not(:checked) { border-color: %LINE%; }
window button.titlebutton, window windowcontrols > button { background-image: none; background-color: transparent;
                                                            border-color: transparent; border-radius: 0; min-width: 34px; }
window button.titlebutton:hover, window windowcontrols > button:hover { background-color: %HOVER%; }
window button.titlebutton.close:hover, window windowcontrols > button.close:hover { background-color: #e81123; color: #ffffff; }
window windowcontrols > button > image { background-image: none; background-color: transparent; border-radius: 0; box-shadow: none; }

/* --- listy i widoki --- */
window treeview.view, window list, window .view, window iconview, window textview text { background-color: %PANEL%; color: %TEXT%; }
window treeview.view:selected, window treeview.view:selected:focus, window row:selected, window .view:selected, window list row:selected,
window iconview:selected, window gridview > child:selected, window columnview row:selected {
  background-image: none; background-color: %ACCENT%; color: #ffffff; }
window row:hover:not(:selected) { background-color: %HOVER%; }
window treeview.view header button { background-color: %BG%; border-color: %LINE%; color: %SUB%; }

/* --- menu, dymki, wyskakujące okna --- */
window menu, window .menu, window popover.background, window popover > contents, window popover.menu > contents {
  background-color: %PANEL%; color: %TEXT%; border: 1px solid %LINE%; border-radius: 0; box-shadow: 0 2px 6px rgba(0,0,0,0.35); }
window popover > arrow { background-color: %PANEL%; border-color: %LINE%; }
window menuitem:hover, window modelbutton:hover, window popover.menu modelbutton:hover, window popover.menu row:hover:not(:selected) {
  background-image: none; background-color: %ACCENT%; color: #ffffff; border-radius: 0; }
window popover.menu modelbutton, window popover.menu row { border-radius: 0; }
window tooltip.background, tooltip.background { background-color: %PANEL%; color: %TEXT%; border: 1px solid %LINE%; border-radius: 0; }
tooltip.background label { color: %TEXT%; }

/* --- inne --- */
window calendar:selected, window calendar > grid > label.day-number:selected, window label.day-number:selected {
  border-radius: 0; background-color: %ACCENT%; color: #ffffff; }
window scrollbar slider { background-color: %SUB%; border-radius: 0; min-width: 6px; min-height: 6px; border: none; }
window scrollbar slider:hover, window scrollbar slider:active { background-color: %TEXT%; }
window scrollbar trough { background-color: transparent; border: none; }
window scrollbar { background-color: transparent; border-color: transparent; }
window frame > border, window frame { border-color: %LINE%; border-radius: 0; }
window infobar, window infobar > revealer > box { border-radius: 0; }
)CSS");
    if (gtk4) css += QStringLiteral(R"CSS(
/* --- libadwaita (GTK 4): karty, listy w ramkach, pasek boczny, okna dialogowe – kwadratowo --- */
window .card, window list.boxed-list, window .boxed-list, window list.boxed-list > row, window .boxed-list > row,
window list.boxed-list > row.expander list > row, window .navigation-sidebar > row, window list.navigation-sidebar > row,
window row.entry, window row.spin, window row.combo, window row.expander, window .toolbar, window toast, window .toast,
window dialog, window window.dialog, window floating-sheet > sheet, window sheet, window bottom-sheet > sheet,
window banner > revealer > widget, window tabbar tab, window taboverview card, window .osd, window toggle-group,
window toggle-group > toggle, window .linked > button, window splitbutton > button, window splitbutton > menubutton > button,
window dropdown > button, window menubutton > button, window combobox > box > button, window searchbar > revealer > box entry {
  border-radius: 0; }
window list.boxed-list, window .boxed-list, window .card { box-shadow: 0 0 0 1px %LINE%; }
window .navigation-sidebar > row:selected, window list.navigation-sidebar > row:selected {
  background-color: %ACCENT%; color: #ffffff; }
window toggle-group > toggle:checked { background-image: none; background-color: %ACCENT%; color: #ffffff; }
window tabbar tab:selected { background-color: %PANEL%; box-shadow: inset 0 -3px %ACCENT%; }
window viewswitcher button.toggle:checked { background-color: %HOVER%; color: %TEXT%; box-shadow: inset 0 -3px %ACCENT%; }
window dialog.alert, window window.dialog.message, window .message-dialog { border-radius: 0; }
)CSS");
    // wyższa specyficzność niż reguły Adwaity (stany :hover, :backdrop mają dodatkowe pseudo-klasy)
    css.replace(QStringLiteral("window "), QStringLiteral("window.background "));
    const QColor hi = acc.lighter(115);
    const QColor dim = QColor::fromRgbF(acc.redF() * 0.5 + QColor(p.bg).redF() * 0.5, acc.greenF() * 0.5 + QColor(p.bg).greenF() * 0.5,
                                        acc.blueF() * 0.5 + QColor(p.bg).blueF() * 0.5);   // akcent wyłączonych kontrolek
    css.replace(QStringLiteral("%ACCENT_HI%"), hi.name()).replace(QStringLiteral("%ACCENT_DIM%"), dim.name()).replace(QStringLiteral("%LINK%"), link).replace(QStringLiteral("%ACCENT%"), accent)
       .replace(QStringLiteral("%HOVER%"), p.hover).replace(QStringLiteral("%SUB%"), p.sub).replace(QStringLiteral("%BG%"), p.bg)
       .replace(QStringLiteral("%PANEL%"), p.panel).replace(QStringLiteral("%TEXT%"), p.text).replace(QStringLiteral("%LINE%"), p.line);
    return css;
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool writeFile(const QString &path, const QString &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(text.toUtf8());
    return f.commit();
}
}

bool SystemConfig::writeGtkTheme()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/themes/Kafel");
    const QString accent = SystemConfig::accentColor();
    bool ok = writeFile(base + QStringLiteral("/index.theme"),
        QStringLiteral("[Desktop Entry]\nType=X-GNOME-Metatheme\nName=Kafel\nComment=Płaski, kwadratowy motyw Kafla (akcent z ustawień)\n"    // bez tłumaczenia
                       "[X-GNOME-Metatheme]\nGtkTheme=Kafel\nIconTheme=breeze\n"));
    for (bool dark : { false, true }) {
        const QString suffix = dark ? QStringLiteral("gtk-dark.css") : QStringLiteral("gtk.css");
        const QString adw = dark ? QStringLiteral("gtk-dark.css") : QStringLiteral("gtk.css");
        // GTK 3: podstawą jest wbudowany Adwaita (zasób libgtk), a nasze nadpisania idą po nim
        ok &= writeFile(base + QStringLiteral("/gtk-3.0/") + suffix,
                        QStringLiteral("@import url(\"resource:///org/gtk/libgtk/theme/Adwaita/%1\");\n").arg(adw) + gtkOverrides(dark, accent, false));
        // GTK 4 (programy bez libadwaita): ten sam układ
        ok &= writeFile(base + QStringLiteral("/gtk-4.0/") + suffix,
                        QStringLiteral("@import url(\"resource:///org/gtk/libgtk/theme/Default/%1\");\n").arg(adw) + gtkOverrides(dark, accent, true));
    }
    return ok;
}

void SystemConfig::applyGtkTheme(const QString &requested, const QString &scheme)
{
    const bool dark = scheme == QLatin1String("dark");
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    QString theme = requested;
    bool rewritten = false;                                                // motyw „Kafel” ma nową treść
    if (!theme.isEmpty() && !gtkThemeInstalled(theme)) theme.clear();      // zapisanego motywu już nie ma – wróć do domyślnego
    if (theme.isEmpty() || theme == QLatin1String("Kafel")) {
        const QString css = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/themes/Kafel/gtk-3.0/")
                            + (dark ? QStringLiteral("gtk-dark.css") : QStringLiteral("gtk.css"));
        const QByteArray before = readAll(css);
        if (writeGtkTheme()) theme = QStringLiteral("Kafel");
        else theme.clear();
        rewritten = !before.isEmpty() && before != readAll(css);
    }
    if (theme.isEmpty()) {       // zapas: Breeze/Adwaita jak dawniej
        auto exists = [](const QString &n) { return QFileInfo::exists(QStringLiteral("/usr/share/themes/") + n); };
        theme = dark ? (exists(QStringLiteral("Breeze-Dark")) ? QStringLiteral("Breeze-Dark") : QStringLiteral("Adwaita-dark"))
                     : (exists(QStringLiteral("Breeze")) ? QStringLiteral("Breeze") : QStringLiteral("Adwaita"));
    }
    // Otwarte programy GTK wczytują motyw od nowa tylko po zmianie nazwy – przy nowym kontraście albo akcencie na chwilę inna.
    // (libadwaita czyta gtk.css tylko przy starcie: te programy trzeba otworzyć jeszcze raz)
    const auto setTheme = [](const QString &name) {
        runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("gtk-theme"), name });
    };
    if (rewritten && theme == QLatin1String("Kafel")) {
        setTheme(dark ? QStringLiteral("Adwaita-dark") : QStringLiteral("Adwaita"));
        std::this_thread::sleep_for(std::chrono::milliseconds(150));       // inaczej program zobaczy od razu nazwę końcową
    }
    setTheme(theme);
    for (const QString &ver : { QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0") }) {
        const QString ini = cfg + QLatin1Char('/') + ver + QStringLiteral("/settings.ini");
        SharedConfig::iniSet(ini, QStringLiteral("Settings"), QStringLiteral("gtk-theme-name"), theme);
        SharedConfig::iniSet(ini, QStringLiteral("Settings"), QStringLiteral("gtk-application-prefer-dark-theme"), dark ? QStringLiteral("1") : QStringLiteral("0"));
    }
    // libadwaita (GTK 4) ignoruje nazwę motywu – nasze kolory i kształt dokładamy przez ~/.config/gtk-4.0/gtk.css
    const QString g4 = cfg + QStringLiteral("/gtk-4.0/gtk.css");
    const QString marker = QStringLiteral("/* kafel-theme */");
    QString existing;
    { QFile f(g4); if (f.open(QIODevice::ReadOnly)) existing = QString::fromUtf8(f.readAll()); }
    // cudzy plik (np. kolory Plasmy) nadpisujemy tylko w sesji Kafla z migawką – przy wylogowaniu wraca
    const bool ours = existing.isEmpty() || existing.contains(marker) || SharedConfig::active();
    if (theme == QLatin1String("Kafel")) {
        if (ours) writeFile(g4, marker + QStringLiteral("\n") + gtkOverrides(dark, SystemConfig::accentColor(), true));
    } else if (ours && QFile::exists(g4)) {
        QFile::remove(g4);
    }
}

// ---------- środowisko Qt ----------
QString SystemConfig::kafelQtPluginDir()
{
    const QString app = QCoreApplication::applicationDirPath();
    for (const QString &d : { app + QStringLiteral("/qt-plugins"), app + QStringLiteral("/../lib64/kafel/qt-plugins"),
                              app + QStringLiteral("/../lib/kafel/qt-plugins") })
        if (QFileInfo::exists(d + QStringLiteral("/styles/libkafel.so"))) return QDir::cleanPath(d);
    return {};
}

bool SystemConfig::kafelStyleInstalled()
{
    return QFileInfo::exists(QLibraryInfo::path(QLibraryInfo::PluginsPath) + QStringLiteral("/styles/libkafel.so"));
}

bool SystemConfig::kafelStyleAvailable() { return kafelStyleInstalled() || !kafelQtPluginDir().isEmpty(); }

void SystemConfig::applyQtEnvironment(QProcessEnvironment &env)
{
    QString style;
    {
        QFile f(path());
        if (f.open(QIODevice::ReadOnly))
            style = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("appearance")).toObject().value(QStringLiteral("qtStyle")).toString();
    }
    // lokalny katalog dokładamy do QT_PLUGIN_PATH tylko, gdy styl nie jest zainstalowany w systemie
    // lokalny katalog (obok uruchomionych programów Kafla, np. build-host/) ma pierwszeństwo przed zainstalowaną wtyczką
    const QString plugins = kafelQtPluginDir();
    const bool available = kafelStyleAvailable();
    if (style.isEmpty()) style = available ? QStringLiteral("kafel") : QStringLiteral("kde");
    if (style == QLatin1String("kafel") && !available) style = QStringLiteral("kde");   // wtyczki nie ma – zapas

    const QString kdeTheme = env.value(QStringLiteral("KAFEL_APP_QT_PLATFORMTHEME"));
    if (style == QLatin1String("kde")) {
        env.remove(QStringLiteral("QT_STYLE_OVERRIDE"));
        if (!kdeTheme.isEmpty()) env.insert(QStringLiteral("QT_QPA_PLATFORMTHEME"), kdeTheme);
        return;
    }
    // Styl podaje programom motyw platformy „kafelqt” (paletę – sam styl, z ustawień Kafla). Nie QT_STYLE_OVERRIDE: programy Qt Quick
    // biorą ją za nazwę swojego modułu i nie otwierają okna.
    const QString themeFile = QStringLiteral("/platformthemes/libkafelqt.so");
    const bool localTheme = !plugins.isEmpty() && QFileInfo::exists(plugins + themeFile);
    if (localTheme || QFileInfo::exists(QLibraryInfo::path(QLibraryInfo::PluginsPath) + themeFile)) {
        env.remove(QStringLiteral("QT_STYLE_OVERRIDE"));
        env.insert(QStringLiteral("QT_QPA_PLATFORMTHEME"), QStringLiteral("kafelqt:") + style);
        if (!plugins.isEmpty()) {
            const QString cur = env.value(QStringLiteral("QT_PLUGIN_PATH"));
            env.insert(QStringLiteral("QT_PLUGIN_PATH"), cur.isEmpty() ? plugins : plugins + QLatin1Char(':') + cur);
        }
        return;
    }
    // zapas (Kafel zbudowany bez prywatnych nagłówków Qt)
    env.remove(QStringLiteral("QT_QPA_PLATFORMTHEME"));
    // natywne okna plików przez portal (xdg-desktop-portal: kde/gtk), jeśli Qt ma ten motyw platformy
    if (QFileInfo::exists(QLibraryInfo::path(QLibraryInfo::PluginsPath) + QStringLiteral("/platformthemes/libqxdgdesktopportal.so")))
        env.insert(QStringLiteral("QT_QPA_PLATFORMTHEME"), QStringLiteral("xdgdesktopportal"));
    env.insert(QStringLiteral("QT_STYLE_OVERRIDE"), style);
    if (style == QLatin1String("kafel") && !plugins.isEmpty()) {
        const QString cur = env.value(QStringLiteral("QT_PLUGIN_PATH"));
        env.insert(QStringLiteral("QT_PLUGIN_PATH"), cur.isEmpty() ? plugins : plugins + QLatin1Char(':') + cur);
    }
}


// ---------- schematy kolorów KDE „Kafel” ----------
namespace {
QString rgbText(const QColor &c) { return QStringLiteral("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue()); }
QColor mixc(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t, a.greenF() * (1 - t) + b.greenF() * t, a.blueF() * (1 - t) + b.blueF() * t);
}

QString colorGroup(const QString &name, const QColor &bg, const QColor &alt, const QColor &fg, const QColor &inactive,
                   const QColor &active, const QColor &link, const QColor &visited)
{
    return QStringLiteral("[Colors:%1]\nBackgroundAlternate=%2\nBackgroundNormal=%3\nDecorationFocus=%4\nDecorationHover=%4\n"
                          "ForegroundActive=%5\nForegroundInactive=%6\nForegroundLink=%7\nForegroundNegative=218,68,83\n"
                          "ForegroundNeutral=246,116,0\nForegroundNormal=%8\nForegroundPositive=39,174,96\nForegroundVisited=%9\n\n")
        .arg(name, rgbText(alt), rgbText(bg), rgbText(active), rgbText(active), rgbText(inactive), rgbText(link), rgbText(fg), rgbText(visited));
}

QString schemeText(bool dark, const QColor &accent)
{
    const Pal p = palette(dark);
    const Pal d = palette(true);
    const QColor bg(p.bg), panel(p.panel), hover(p.hover), text(p.text), sub(p.sub), line(p.line);
    const QColor activeFg = dark ? mixc(accent, Qt::white, 0.45) : accent;       // czytelny akcent na tle
    const QColor link = dark ? mixc(accent, Qt::white, 0.5) : accent;
    const QColor visited = mixc(sub, accent, 0.4);
    const QString nm = dark ? QStringLiteral("KafelDark") : QStringLiteral("Kafel");
    const QString title = dark ? QStringLiteral("Kafel Dark") : QStringLiteral("Kafel");
    QString t;
    t += QStringLiteral("# Schemat kolorów Kafla (generowany z ustawień Kafla; akcent zależy od ustawienia kolor akcentu).\n"    // bez tłumaczenia
                        "# SPDX-License-Identifier: MIT\n\n");
    t += QStringLiteral("[ColorEffects:Disabled]\nColor=56,56,56\nColorAmount=0\nColorEffect=0\nContrastAmount=0.65\nContrastEffect=1\nIntensityAmount=0.1\nIntensityEffect=2\n\n");
    t += QStringLiteral("[ColorEffects:Inactive]\nChangeSelectionColor=true\nColor=112,111,110\nColorAmount=0.025\nColorEffect=2\nContrastAmount=0.1\nContrastEffect=2\nEnable=false\nIntensityAmount=0\nIntensityEffect=0\n\n");
    t += colorGroup(QStringLiteral("Button"), panel, hover, text, sub, activeFg, link, visited);
    // „Complementary”: ciemna powierzchnia także w jasnym schemacie (paski, panele)
    t += colorGroup(QStringLiteral("Complementary"), QColor(d.panel), QColor(d.hover), QColor(d.text), QColor(d.sub), mixc(accent, Qt::white, 0.45), mixc(accent, Qt::white, 0.5), visited);
    t += colorGroup(QStringLiteral("Header"), panel, bg, text, sub, activeFg, link, visited);
    t += colorGroup(QStringLiteral("Header][Inactive"), bg, panel, sub, sub, activeFg, link, visited);
    // zaznaczenie: tło = akcent, tekst biały
    t += QStringLiteral("[Colors:Selection]\nBackgroundAlternate=%1\nBackgroundNormal=%2\nDecorationFocus=%2\nDecorationHover=%3\n"
                        "ForegroundActive=255,255,255\nForegroundInactive=225,225,230\nForegroundLink=255,255,255\nForegroundNegative=255,200,205\n"
                        "ForegroundNeutral=255,220,170\nForegroundNormal=255,255,255\nForegroundPositive=190,255,210\nForegroundVisited=230,220,245\n\n")
             .arg(rgbText(accent.darker(125)), rgbText(accent), rgbText(accent.lighter(130)));
    t += colorGroup(QStringLiteral("Tooltip"), dark ? hover : QColor(QStringLiteral("#f2f2f2")), panel, text, sub, activeFg, link, visited);
    t += colorGroup(QStringLiteral("View"), panel, dark ? hover : mixc(panel, bg, 0.5), text, sub, activeFg, link, visited);
    t += colorGroup(QStringLiteral("Window"), bg, panel, text, sub, activeFg, link, visited);
    t += QStringLiteral("[General]\nColorScheme=%1\nName=%2\nName[pl]=%2\nshadeSortColumn=true\nAccentColor=%3\n\n").arg(nm, title, rgbText(accent));
    t += QStringLiteral("[KDE]\ncontrast=4\n\n");
    t += QStringLiteral("[WM]\nactiveBackground=%1\nactiveBlend=255,255,255\nactiveForeground=255,255,255\ninactiveBackground=%2\ninactiveBlend=%3\ninactiveForeground=%3\n")
             .arg(rgbText(accent), rgbText(dark ? panel : bg), rgbText(sub));
    Q_UNUSED(line)
    return t;
}
}

bool SystemConfig::writeKdeColorSchemes(const QString &dir)
{
    const QString base = dir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/color-schemes") : dir;
    const QColor accent(SystemConfig::accentColor());
    bool ok = writeFile(base + QStringLiteral("/Kafel.colors"), schemeText(false, accent));
    ok &= writeFile(base + QStringLiteral("/KafelDark.colors"), schemeText(true, accent));
    return ok;
}

QString SystemConfig::kdeColorSchemeName(const QString &scheme)
{
    const bool dark = scheme == QLatin1String("dark");
    QString style;
    QFile f(path());
    if (f.open(QIODevice::ReadOnly))
        style = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("appearance")).toObject().value(QStringLiteral("qtStyle")).toString();
    // wybrano wygląd KDE – zostają schematy Breeze; wysoki kontrast mają tylko schematy Kafla
    if (style == QLatin1String("kde") && !savedAccessibility().value(QStringLiteral("contrast")).toBool())
        return dark ? QStringLiteral("BreezeDark") : QStringLiteral("BreezeLight");
    return dark ? QStringLiteral("KafelDark") : QStringLiteral("Kafel");
}


// ---------- sprawdzanie dostępności motywów ----------
bool SystemConfig::gtkAvailable()
{
    static const bool have = !systemLibrary(QStringLiteral("libgtk-3.so.0")).isEmpty()
                             || !systemLibrary(QStringLiteral("libgtk-4.so.1")).isEmpty();
    return have;
}

// Biblioteka w katalogach systemu – niezależnie od układu dystrybucji (lib64 Fedory/openSUSE, multiarch Debiana/Ubuntu,
// lib Archa) i od architektury; na końcu pamięć podręczna ldconfig (np. nietypowe prefiksy).
QString SystemConfig::systemLibrary(const QString &soname)
{
    QStringList dirs { QStringLiteral("/usr/lib64"), QStringLiteral("/usr/lib"), QStringLiteral("/lib64"), QStringLiteral("/lib") };
    for (const QString &base : { QStringLiteral("/usr/lib"), QStringLiteral("/lib") })
        for (const QString &d : QDir(base).entryList({ QStringLiteral("*-linux-gnu*"), QStringLiteral("*-linux-musl*") }, QDir::Dirs))
            dirs << base + QLatin1Char('/') + d;
    for (const QString &d : dirs)
        if (QFileInfo::exists(d + QLatin1Char('/') + soname)) return d + QLatin1Char('/') + soname;
    for (const QString &ldconfig : { QStringLiteral("/sbin/ldconfig"), QStringLiteral("/usr/sbin/ldconfig"), QStringLiteral("ldconfig") }) {
        QProcess p;
        p.start(ldconfig, { QStringLiteral("-p") });
        if (!p.waitForFinished(3000) || p.exitCode() != 0) continue;
        for (const QString &line : QString::fromUtf8(p.readAllStandardOutput()).split(QLatin1Char('\n')))
            if (line.trimmed().startsWith(soname + QLatin1Char(' '))) return line.section(QStringLiteral("=> "), 1).trimmed();
        break;
    }
    return {};
}

bool SystemConfig::gtkThemeInstalled(const QString &name)
{
    if (name.isEmpty()) return false;
    if (name == QLatin1String("Kafel")) return gtkAvailable();
    const QStringList roots { QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/themes"),
                              QDir::homePath() + QStringLiteral("/.themes"), QStringLiteral("/usr/local/share/themes"), QStringLiteral("/usr/share/themes") };
    for (const QString &r : roots) {
        const QString d = r + QLatin1Char('/') + name;
        if (QFile::exists(d + QStringLiteral("/gtk-3.0/gtk.css")) || QFile::exists(d + QStringLiteral("/gtk-4.0/gtk.css"))) return true;
    }
    return false;
}

QStringList SystemConfig::installedIconThemes() { return IconTheme::installed(); }
QString SystemConfig::resolveIconTheme(const QString &configured) { return IconTheme::resolve(configured); }

void SystemConfig::applyIconTheme(const QString &requested)
{
    const QString theme = resolveIconTheme(requested);
    if (theme.isEmpty()) return;
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("icon-theme"), theme });
    for (const QString &ver : { QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0") })
        SharedConfig::iniSet(cfg + QLatin1Char('/') + ver + QStringLiteral("/settings.ini"), QStringLiteral("Settings"),
                             QStringLiteral("gtk-icon-theme-name"), theme);
    // Qt/KDE: kdeglobals [Icons] Theme
    const QString kw = QStandardPaths::findExecutable(QStringLiteral("kwriteconfig6"));
    if (!kw.isEmpty())
        runQuiet(kw, { QStringLiteral("--file"), cfg + QStringLiteral("/kdeglobals"), QStringLiteral("--group"), QStringLiteral("Icons"),
                       QStringLiteral("--key"), QStringLiteral("Theme"), theme });
}

// ---------- dostępność w programach ----------
// Wyłączone = jak przed sesją Kafla (ktoś może mieć to włączone w innym pulpicie).
void SystemConfig::applyAccessibility()
{
    const QVariantMap a = savedAccessibility();
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), kde = cfg + QStringLiteral("/kdeglobals");
    const QString contrast = QStringLiteral("org.gnome.desktop.a11y.interface high-contrast");
    if (a.value(QStringLiteral("contrast")).toBool())
        runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.a11y.interface"), QStringLiteral("high-contrast"), QStringLiteral("true") });
    else SharedConfig::revert({ contrast }, {}, {}, {}, {});
    // Chromium, Electron i LibreOffice wystawiają się czytnikowi dopiero, gdy system mówi, że działa
    const QString reader = QStringLiteral("org.gnome.desktop.a11y.applications screen-reader-enabled");
    if (a.value(QStringLiteral("screenReader")).toBool())
        runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.a11y.applications"), QStringLiteral("screen-reader-enabled"), QStringLiteral("true") });
    else SharedConfig::revert({ reader }, {}, {}, {}, {});
    const QString animations = QStringLiteral("enable-animations"), gtk = QStringLiteral("gtk-enable-animations"), factor = QStringLiteral("AnimationDurationFactor");
    if (!a.value(QStringLiteral("reduceMotion")).toBool()) {
        SharedConfig::revert({ animations }, kde, QStringLiteral("KDE"), { factor }, { gtk });
        return;
    }
    runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"), animations, QStringLiteral("false") });
    for (const QString &ver : { QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0") })
        SharedConfig::iniSet(cfg + QLatin1Char('/') + ver + QStringLiteral("/settings.ini"), QStringLiteral("Settings"), gtk, QStringLiteral("0"));
    SharedConfig::iniSet(kde, QStringLiteral("KDE"), factor, QStringLiteral("0"));
}

// ---------- czcionki i kursor w programach ----------
// Puste = jak przed sesją Kafla: wraca wartość z migawki (gdy wcześniej wybrano coś innego).
void SystemConfig::applyFonts(const QVariantMap &look)
{
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), kde = cfg + QStringLiteral("/kdeglobals");
    const QString general = QStringLiteral("General");
    const auto apply = [&](const QString &family, int size, const QStringList &gsettings, const QStringList &kdeKeys, bool gtk) {
        if (family.isEmpty()) { SharedConfig::revert(gsettings, kde, general, kdeKeys, gtk ? QStringList{ QStringLiteral("gtk-font-name") } : QStringList()); return; }
        const QString text = family + QLatin1Char(' ') + QString::number(size);
        for (const QString &k : gsettings) runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"), k, text });
        if (gtk) for (const QString &ver : { QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0") })
            SharedConfig::iniSet(cfg + QLatin1Char('/') + ver + QStringLiteral("/settings.ini"), QStringLiteral("Settings"), QStringLiteral("gtk-font-name"), text);
        for (const QString &k : kdeKeys) SharedConfig::iniSet(kde, general, k, QStringLiteral("%1,%2,-1,5,400,0,0,0,0,0,0,0,0,0,0,1").arg(family).arg(size));     // QFont::toString z Qt 6
    };
    apply(look.value(QStringLiteral("font")).toString(), look.value(QStringLiteral("fontSize")).toInt(), { QStringLiteral("font-name"), QStringLiteral("document-font-name") },
          { QStringLiteral("font"), QStringLiteral("menuFont"), QStringLiteral("toolBarFont") }, true);
    apply(look.value(QStringLiteral("mono")).toString(), look.value(QStringLiteral("monoSize")).toInt(), { QStringLiteral("monospace-font-name") }, { QStringLiteral("fixed") }, false);
}

void SystemConfig::applyCursor(const QVariantMap &look)
{
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), kde = cfg + QStringLiteral("/kcminputrc");
    const auto apply = [&](const QString &value, const QString &gsettings, const QString &kdeKey, const QString &gtk) {
        if (value.isEmpty()) { SharedConfig::revert({ gsettings }, kde, QStringLiteral("Mouse"), { kdeKey }, { gtk }); return; }
        runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"), gsettings, value });
        for (const QString &ver : { QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0") })
            SharedConfig::iniSet(cfg + QLatin1Char('/') + ver + QStringLiteral("/settings.ini"), QStringLiteral("Settings"), gtk, value);
        SharedConfig::iniSet(kde, QStringLiteral("Mouse"), kdeKey, value);
    };
    const int size = look.value(QStringLiteral("cursorSize")).toInt();
    apply(look.value(QStringLiteral("cursor")).toString(), QStringLiteral("cursor-theme"), QStringLiteral("cursorTheme"), QStringLiteral("gtk-cursor-theme-name"));
    apply(size == 24 ? QString() : QString::number(size), QStringLiteral("cursor-size"), QStringLiteral("cursorSize"), QStringLiteral("gtk-cursor-theme-size"));
}
