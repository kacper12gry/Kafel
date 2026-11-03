#include "sysconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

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

SystemConfig::SystemConfig(QObject *parent) : QObject(parent)
{
    load();
    // Obserwujemy katalog (plik może zostać zastąpiony przy zapisie atomowym)
    const QString dir = QFileInfo(path()).absolutePath();
    QDir().mkpath(dir);
    m_watcher.addPath(dir);
    if (QFile::exists(path())) m_watcher.addPath(path());
    auto reload = [this] {
        const auto oldLayouts = m_layouts; const auto oldToggle = m_toggle; const auto oldScheme = m_scheme;
        const int oldLock = m_lockMinutes; const bool oldSleep = m_lockOnSleep;
        const int oldWs = m_workspaces; const bool oldSc = m_scAny;
        const bool oldGT = m_gTouch, oldGP = m_gTouchpad, oldInv = m_gInvert; const double oldSens = m_gSens;
        load();
        if (!QFile::exists(path())) return;
        if (!m_watcher.files().contains(path())) m_watcher.addPath(path());
        if (oldLayouts != m_layouts || oldToggle != m_toggle) emit keyboardChanged();
        if (oldScheme != m_scheme) emit appearanceChanged();
        if (oldLock != m_lockMinutes || oldSleep != m_lockOnSleep) emit powerChanged();
        if (oldWs != m_workspaces) emit workspacesChanged();
        if (oldSc != m_scAny) emit screencastChanged();
        if (oldGT != m_gTouch || oldGP != m_gTouchpad || oldInv != m_gInvert || !qFuzzyCompare(oldSens, m_gSens)) emit gesturesChanged();
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, reload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, reload);
}

QVariantList SystemConfig::detectLayouts()
{
    QVariantList out;
    // 1. istniejąca konfiguracja Plasmy (kxkbrc)
    QSettings kx(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kxkbrc"), QSettings::IniFormat);
    const QStringList l = kx.value(QStringLiteral("Layout/LayoutList")).toStringList().join(',').split(',', Qt::SkipEmptyParts);
    const QStringList v = kx.value(QStringLiteral("Layout/VariantList")).toStringList().join(',').split(',');
    for (int i = 0; i < l.size(); ++i)
        out << QVariantMap{ { "layout", l[i].trimmed() }, { "variant", i < v.size() ? v[i].trimmed() : QString() } };
    if (!out.isEmpty()) return out;
    // 2. zmienne środowiska (sesja nadrzędna)
    const QString env = qEnvironmentVariable("XKB_DEFAULT_LAYOUT");
    if (!env.isEmpty()) {
        const QStringList ev = qEnvironmentVariable("XKB_DEFAULT_VARIANT").split(',');
        const QStringList el = env.split(',', Qt::SkipEmptyParts);
        for (int i = 0; i < el.size(); ++i)
            out << QVariantMap{ { "layout", el[i] }, { "variant", i < ev.size() ? ev[i] : QString() } };
        if (!out.isEmpty()) return out;
    }
    // 3. język systemu: pl_PL -> pl
    const QString lang = QLocale::system().name().section('_', 0, 0);
    out << QVariantMap{ { "layout", lang.size() == 2 && lang != QLatin1String("C") ? lang : QStringLiteral("us") }, { "variant", QString() } };
    return out;
}

bool SystemConfig::detectDark()
{
    QSettings kg(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals"), QSettings::IniFormat);
    const QString lf = kg.value(QStringLiteral("KDE/LookAndFeelPackage")).toString();
    const QString cs = kg.value(QStringLiteral("General/ColorScheme")).toString();
    return lf.contains(QLatin1String("dark"), Qt::CaseInsensitive) || cs.contains(QLatin1String("dark"), Qt::CaseInsensitive);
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
        if (!m.value(QStringLiteral("layout")).toString().isEmpty()) m_layouts << m;
    }
    if (m_layouts.isEmpty()) m_layouts = detectLayouts();
    m_toggle = kb.value(QStringLiteral("toggle"), QStringLiteral("alt_shift")).toString();
    m_workspaces = qBound(1, root.value(QStringLiteral("workspaces"), 4).toInt(), 8);
    m_scAny = root.value(QStringLiteral("screencast")).toMap().value(QStringLiteral("allowAny"), false).toBool();
    const QVariantMap gs = root.value(QStringLiteral("gestures")).toMap();
    m_gTouch = gs.value(QStringLiteral("touch"), true).toBool();
    m_gTouchpad = gs.value(QStringLiteral("touchpad"), true).toBool();
    m_gSens = qBound(0.5, gs.value(QStringLiteral("sensitivity"), 1.0).toDouble(), 1.5);
    m_gInvert = gs.value(QStringLiteral("invertWorkspace"), false).toBool();
    const QVariantMap dp = root.value(QStringLiteral("display")).toMap();
    m_scale = qBound(1.0, dp.value(QStringLiteral("scale"), 1.0).toDouble(), 2.0);
    m_mode = dp.value(QStringLiteral("mode")).toMap();
    // KAFEL_SCALE (zmienna środowiska) ma pierwszeństwo – tak Kafel faktycznie wystartował
    if (!qEnvironmentVariableIsEmpty("KAFEL_SCALE")) m_scale = qBound(1.0, qEnvironmentVariable("KAFEL_SCALE").toDouble(), 2.0);
    const QVariantMap pw = root.value(QStringLiteral("power")).toMap();
    m_lockMinutes = qBound(0, pw.value(QStringLiteral("lockMinutes"), 10).toInt(), 24 * 60);
    m_lockOnSleep = pw.value(QStringLiteral("lockOnSleep"), true).toBool();
    const QVariantMap ap = root.value(QStringLiteral("appearance")).toMap();
    m_haveAppearance = ap.contains(QStringLiteral("scheme"));
    m_scheme = m_haveAppearance ? ap.value(QStringLiteral("scheme")).toString() : (detectDark() ? QStringLiteral("dark") : QStringLiteral("light"));
}

void SystemConfig::save() const
{
    QJsonObject kb{ { "layouts", QJsonArray::fromVariantList(m_layouts) }, { "toggle", m_toggle } };
    QJsonObject root{ { "keyboard", kb }, { "workspaces", m_workspaces }, { "screencast", QJsonObject{ { "allowAny", m_scAny } } }, { "appearance", QJsonObject{ { "scheme", m_scheme } } },
                      { "display", QJsonObject{ { "scale", m_scale }, { "mode", QJsonObject::fromVariantMap(m_mode) } } },
                      { "gestures", QJsonObject{ { "touch", m_gTouch }, { "touchpad", m_gTouchpad }, { "sensitivity", m_gSens }, { "invertWorkspace", m_gInvert } } },
                      { "power", QJsonObject{ { "lockMinutes", m_lockMinutes }, { "lockOnSleep", m_lockOnSleep } } } };
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSaveFile f(path());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        f.commit();
    }
    writeSessionEnv();
}

// Zmienne dla skryptu sesji (cage i Kafel potrzebują układu, zanim wstanie interfejs). Tylko bezpieczne znaki.
void SystemConfig::writeSessionEnv() const
{
    auto safe = [](const QString &s) { static const QRegularExpression re(QStringLiteral("[^A-Za-z0-9_:,.+-]")); QString c = s; return c.remove(re); };
    QSaveFile f(envPath());
    if (!f.open(QIODevice::WriteOnly)) return;
    QString text;
    text += QStringLiteral("XKB_DEFAULT_LAYOUT=%1\n").arg(safe(keyboardLayout()));
    text += QStringLiteral("XKB_DEFAULT_VARIANT=%1\n").arg(safe(keyboardVariant()));
    text += QStringLiteral("XKB_DEFAULT_OPTIONS=%1\n").arg(safe(keyboardOptions()));
    text += QStringLiteral("KAFEL_SCALE=%1\n").arg(QString::number(m_scale, 'f', 2));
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
QString SystemConfig::keyboardOptions() const { return m_layouts.size() > 1 ? toggleOption(m_toggle) : QString(); }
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

void SystemConfig::setWorkspaces(int n)
{
    m_workspaces = qBound(1, n, 8);
    save();
    emit workspacesChanged();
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
    save();
    emit displayChanged();
}

void SystemConfig::setDisplayScale(double scale)
{
    m_scale = qBound(1.0, scale, 2.0);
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

// ---------- motyw ----------
static void runQuiet(const QString &program, const QStringList &args)
{
    if (QStandardPaths::findExecutable(program).isEmpty()) return;
    QProcess p;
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
    auto themeExists = [](const QString &n) { return QFileInfo::exists(QStringLiteral("/usr/share/themes/") + n); };
    const QString gtkTheme = dark ? (themeExists(QStringLiteral("Breeze-Dark")) ? QStringLiteral("Breeze-Dark") : QStringLiteral("Adwaita-dark"))
                                  : (themeExists(QStringLiteral("Breeze")) ? QStringLiteral("Breeze") : QStringLiteral("Adwaita"));
    runQuiet(QStringLiteral("gsettings"), { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("gtk-theme"), gtkTheme });
    for (const QString &ver : { QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0") }) {
        QDir().mkpath(cfg + QLatin1Char('/') + ver);
        QSettings ini(cfg + QLatin1Char('/') + ver + QStringLiteral("/settings.ini"), QSettings::IniFormat);
        ini.setValue(QStringLiteral("Settings/gtk-application-prefer-dark-theme"), dark ? 1 : 0);
        ini.sync();
    }
    // KDE / Qt (platformtheme „kde” czyta kdeglobals)
    if (plasma && !QStandardPaths::findExecutable(QStringLiteral("plasma-apply-colorscheme")).isEmpty())
        runQuiet(QStringLiteral("plasma-apply-colorscheme"), { dark ? QStringLiteral("BreezeDark") : QStringLiteral("BreezeLight") });
}
