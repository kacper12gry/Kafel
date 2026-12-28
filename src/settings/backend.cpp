#include "backend.h"
#include "../inputmethodlist.h"
#include "translator.h"
#include "terminals.h"
#include "../cursortheme.h"
#include <QBuffer>
#include <QFontDatabase>
#include <QPainter>
#include "../autostart.h"
#include "../distro.h"
#include "../sysinfo.h"
#include <QDate>
#include <QFileInfo>
#include <QLocale>
#include <QLibraryInfo>

#include "../sysconfig.h"
#include <QIcon>
#include <QSettings>

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QCoreApplication>
#include <QDir>
#include <QStyleFactory>
#include <algorithm>
#include <QSet>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QPointer>
#include <thread>

namespace { std::atomic<int> backgroundRunning { 0 }; }

SettingsBackend::SettingsBackend(const QString &initialPage, QObject *parent) : QObject(parent), m_page(initialPage)
{
    m_workerCtx = new QObject;
    m_workerCtx->moveToThread(&m_worker);
    connect(&m_worker, &QThread::finished, m_workerCtx, &QObject::deleteLater);
    m_worker.setObjectName(QStringLiteral("kafel-settings-worker"));
    m_worker.start();
}

SettingsBackend::~SettingsBackend()
{
    m_worker.quit();
    m_worker.wait(5000);
}

void SettingsBackend::waitForBackground(int ms)
{
    QElapsedTimer t; t.start();
    while (backgroundRunning.load() > 0 && t.elapsed() < ms) QThread::msleep(20);
}

void SettingsBackend::background(std::function<QVariant()> work, std::function<void(const QVariant &)> done)
{
    QPointer<SettingsBackend> self(this);
    ++backgroundRunning;
    std::thread([self, work, done] {
        const QVariant r = work();
        QMetaObject::invokeMethod(qApp, [self, done, r] { if (self && done) done(r); }, Qt::QueuedConnection);
        --backgroundRunning;
    }).detach();
}

void SettingsBackend::queueAction(std::function<void()> work, std::function<void()> done)
{
    QPointer<SettingsBackend> self(this);
    ++backgroundRunning;
    QMetaObject::invokeMethod(m_workerCtx, [self, work, done] {
        work();
        if (done) QMetaObject::invokeMethod(qApp, [self, done] { if (self) done(); }, Qt::QueuedConnection);
        --backgroundRunning;
    }, Qt::QueuedConnection);
}

QVariantList SettingsBackend::inputMethods() const { return InputMethodList::available(); }
bool SettingsBackend::screenReaderInstalled() const { return !QStandardPaths::findExecutable(QStringLiteral("orca")).isEmpty(); }

QString SettingsBackend::exec(const QString &program, const QStringList &args, int timeoutMs)
{
    if (QStandardPaths::findExecutable(program).isEmpty())
        return {};
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(program, args);
    if (!p.waitForFinished(timeoutMs)) { p.kill(); p.waitForFinished(500); return {}; }
    return QString::fromUtf8(p.readAllStandardOutput());
}

QString SettingsBackend::run(const QString &program, const QStringList &args, int timeoutMs) const
{
    return exec(program, args, timeoutMs);
}

void SettingsBackend::async(const QString &what, const QString &program, const QStringList &args)
{
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p, what](int code, QProcess::ExitStatus) {
        QString msg = QString::fromUtf8(p->readAllStandardError()).trimmed();
        if (msg.isEmpty()) msg = QString::fromUtf8(p->readAllStandardOutput()).trimmed();
        emit operationFinished(what, code == 0, msg);
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, what](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) { emit operationFinished(what, false, tl("Nie można uruchomić polecenia")); p->deleteLater(); }
    });
    p->start(program, args);
}

QStringList SettingsBackend::accents() const
{
    // ta sama lista co KTheme.accents w powłoce
    return { "#4a2a8c", "#2d5aa8", "#1f7a5c", "#a33a24", "#8c1d4a", "#23606e", "#5c6b20", "#6b3d1c", "#2a2a2a", "#7a2a8c" };
}

QString SettingsBackend::cpuModel() const
{
    QFile f(QStringLiteral("/proc/cpuinfo"));
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray &l : f.readAll().split('\n'))
            if (l.startsWith("model name")) return QString::fromUtf8(l.mid(l.indexOf(':') + 1)).trimmed();
    return {};
}

static QString sysText(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

QString SettingsBackend::gpuName() const
{
    // każda karta: nazwa z bazy PCI i sterownik; bez nazwy sam sterownik
    QStringList out;
    for (const QString &card : QDir(QStringLiteral("/sys/class/drm")).entryList({ QStringLiteral("card?") })) {
        const QString dev = QStringLiteral("/sys/class/drm/%1/device/").arg(card);
        const QString driver = QFileInfo(QFile::symLinkTarget(dev + QStringLiteral("driver"))).fileName();
        const QString name = SysInfo::pciName(sysText(dev + QStringLiteral("vendor")), sysText(dev + QStringLiteral("device")));
        const QString text = name.isEmpty() ? driver : driver.isEmpty() ? name : name + QStringLiteral(" (") + driver + QLatin1Char(')');
        if (!text.isEmpty()) out << text;
    }
    return out.join(QLatin1Char('\n'));
}

QString SettingsBackend::computerModel() const
{
    return SysInfo::modelName(sysText(QStringLiteral("/sys/class/dmi/id/sys_vendor")), sysText(QStringLiteral("/sys/class/dmi/id/product_name")),
                              sysText(QStringLiteral("/sys/class/dmi/id/product_version")));
}

QVariantMap SettingsBackend::distro() const
{
    QVariantMap d = Distro::about();
    for (const QString &name : d.value(QStringLiteral("logos")).toStringList()) {
        QString found = QIcon::fromTheme(name).isNull() ? QString() : name;
        for (const char *end : { ".svg", ".png" })
            if (const QString p = QStringLiteral("/usr/share/pixmaps/") + name + QLatin1String(end); found.isEmpty() && QFile::exists(p)) found = p;
        if (!found.isEmpty()) { d.insert(QStringLiteral("logo"), QStringLiteral("image://icon/") + found); break; }
    }
    if (const QDate end = QDate::fromString(d.value(QStringLiteral("supportEnd")).toString(), Qt::ISODate); end.isValid()) {
        const QString day = QLocale().toString(end, QStringLiteral("d MMMM yyyy"));
        d.insert(QStringLiteral("support"), end < QDate::currentDate() ? tl("%1 (już się skończyło)").arg(day) : day);
    }
    return d;
}

// ---------- klawiatura ----------
static QString xkbListPath()
{
    for (const char *p : { "/usr/share/X11/xkb/rules/evdev.lst", "/usr/share/xkb/rules/evdev.lst" })
        if (QFile::exists(QLatin1String(p))) return QLatin1String(p);
    return {};
}

QVariantList SettingsBackend::allLayouts() const
{
    QVariantList out;
    QFile f(xkbListPath());
    if (!f.open(QIODevice::ReadOnly)) return out;
    bool in = false;
    static const QRegularExpression re(QStringLiteral("^\\s+(\\S+)\\s+(.*)$"));
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QString l = QString::fromUtf8(raw);
        if (l.startsWith(QLatin1Char('!'))) { in = l.trimmed() == QLatin1String("! layout"); continue; }
        if (!in) continue;
        const auto m = re.match(l);
        if (m.hasMatch()) out << QVariantMap{ { "code", m.captured(1) }, { "name", m.captured(2).trimmed() } };
    }
    return out;
}

QVariantList SettingsBackend::variantsFor(const QString &layout) const
{
    QVariantList out;
    QFile f(xkbListPath());
    if (!f.open(QIODevice::ReadOnly)) return out;
    bool in = false;
    static const QRegularExpression re(QStringLiteral("^\\s+(\\S+)\\s+(\\S+):\\s*(.*)$"));
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QString l = QString::fromUtf8(raw);
        if (l.startsWith(QLatin1Char('!'))) { in = l.trimmed() == QLatin1String("! variant"); continue; }
        if (!in) continue;
        const auto m = re.match(l);
        if (m.hasMatch() && m.captured(2) == layout)
            out << QVariantMap{ { "code", m.captured(1) }, { "name", m.captured(3).trimmed() } };
    }
    return out;
}

QString SettingsBackend::layoutName(const QString &code, const QString &variant) const
{
    if (!variant.isEmpty())
        for (const QVariant &v : variantsFor(code))
            if (v.toMap().value(QStringLiteral("code")).toString() == variant) return v.toMap().value(QStringLiteral("name")).toString();
    for (const QVariant &v : allLayouts())
        if (v.toMap().value(QStringLiteral("code")).toString() == code) return v.toMap().value(QStringLiteral("name")).toString();
    return code;
}

// ---------- motyw ----------
void SettingsBackend::setScheme(const QString &scheme)
{
    SystemConfig cfg;
    cfg.setScheme(scheme);
    SystemConfig::applySessionAppearance();
}

// ---------- język ----------
QVariantList SettingsBackend::locales() const
{
    QVariantList out;
    for (const QString &l : run(QStringLiteral("localectl"), { QStringLiteral("list-locales") }).split('\n', Qt::SkipEmptyParts)) {
        if (!l.endsWith(QLatin1String(".UTF-8")) || l.startsWith(QLatin1String("C."))) continue;
        const QLocale loc(l.section('.', 0, 0));
        QString name = loc.nativeLanguageName();
        if (name.isEmpty()) continue;
        name[0] = name[0].toUpper();
        if (!loc.nativeTerritoryName().isEmpty()) name += QStringLiteral(" (") + loc.nativeTerritoryName() + QLatin1Char(')');
        out << QVariantMap{ { "code", l }, { "name", name } };
    }
    return out;
}

QString SettingsBackend::currentLocale() const
{
    const QString out = run(QStringLiteral("localectl"), { QStringLiteral("status") });
    static const QRegularExpression re(QStringLiteral("LANG=(\\S+)"));
    const auto m = re.match(out);
    return m.hasMatch() ? m.captured(1) : qEnvironmentVariable("LANG");
}

void SettingsBackend::setLocale(const QString &code)
{
    // localectl pyta o uprawnienia przez polkit (agent w sesji pokaże okno z hasłem)
    async(QStringLiteral("locale"), QStringLiteral("localectl"), { QStringLiteral("set-locale"), QStringLiteral("LANG=") + code });
}

// ---------- wybór pliku ----------
QString SettingsBackend::downloadDir() const
{
    const QString d = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    return QDir(d).exists() ? d : QDir::homePath();
}

QVariantList SettingsBackend::listFiles(const QString &dir, const QStringList &suffixes) const
{
    QVariantList out;
    for (const QFileInfo &f : QDir(dir).entryInfoList(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase))
        if (f.isDir() || suffixes.contains(f.suffix().toLower()))
            out << QVariantMap{ { "name", f.fileName() }, { "path", f.absoluteFilePath() }, { "folder", f.isDir() } };
    return out;
}

// ---------- domyślne aplikacje ----------
namespace {
struct MimeCategory { const char *id; const char *label; QStringList mimes; };
const QList<MimeCategory> &mimeCategories()
{
    static const QList<MimeCategory> c {
        { "browser", tlMark("Przeglądarka internetowa"), { "x-scheme-handler/http", "x-scheme-handler/https", "text/html" } },
        { "mail", tlMark("Poczta e-mail"), { "x-scheme-handler/mailto" } },
        { "files", tlMark("Menedżer plików"), { "inode/directory" } },
        { "text", tlMark("Edytor tekstu"), { "text/plain" } },
        { "image", tlMark("Przeglądarka obrazów"), { "image/png", "image/jpeg", "image/gif", "image/webp" } },
        { "video", tlMark("Odtwarzacz wideo"), { "video/mp4", "video/x-matroska", "video/webm" } },
        { "audio", tlMark("Odtwarzacz muzyki"), { "audio/mpeg", "audio/flac", "audio/x-wav" } },
        { "pdf", tlMark("Przeglądarka PDF"), { "application/pdf" } },
        { "archive", tlMark("Archiwa"), { "application/zip", "application/x-compressed-tar" } },
    };
    return c;
}

struct DesktopInfo { QString id, name; QStringList mimes; bool hidden = false; };

QList<DesktopInfo> scanDesktopFiles()
{
    QList<DesktopInfo> out;
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    QSet<QString> seen;
    const QString lang = QLocale().name().section('_', 0, 0);
    for (const QString &dir : dirs) {
        QDirIterator it(dir, { QStringLiteral("*.desktop") }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file = it.next();
            QString id = QDir(dir).relativeFilePath(file);
            id.replace('/', '-');
            if (seen.contains(id)) continue;
            seen.insert(id);
            QFile f(file);
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
            DesktopInfo d; d.id = id;
            bool inEntry = false; QString localized;
            for (const QByteArray &raw : f.readAll().split('\n')) {
                const QString l = QString::fromUtf8(raw).trimmed();
                if (l.startsWith('[')) { inEntry = l == QLatin1String("[Desktop Entry]"); continue; }
                if (!inEntry || !l.contains('=')) continue;
                const QString k = l.section('=', 0, 0), v = l.section('=', 1);
                if (k == QLatin1String("Name")) d.name = v;
                else if (k == QLatin1String("Name[") + lang + QLatin1Char(']')) localized = v;
                else if (k == QLatin1String("MimeType")) d.mimes = v.split(';', Qt::SkipEmptyParts);
                else if (k == QLatin1String("NoDisplay") || k == QLatin1String("Hidden")) d.hidden |= v.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0;
            }
            if (!localized.isEmpty()) d.name = localized;
            if (!d.hidden && !d.name.isEmpty()) out << d;
        }
    }
    return out;
}
}

QVariantList SettingsBackend::defaultApps() const
{
    QVariantList out;
    const auto apps = scanDesktopFiles();
    for (const MimeCategory &c : mimeCategories()) {
        const QString cur = run(QStringLiteral("xdg-mime"), { QStringLiteral("query"), QStringLiteral("default"), c.mimes.first() }).trimmed();
        QVariantList cands;
        QString curName;
        for (const DesktopInfo &a : apps) {
            if (a.id == cur) curName = a.name;
            if (a.mimes.contains(c.mimes.first()))
                cands << QVariantMap{ { "id", a.id }, { "name", a.name } };
        }
        std::sort(cands.begin(), cands.end(), [](const QVariant &x, const QVariant &y) {
            return x.toMap().value(QStringLiteral("name")).toString().toLower() < y.toMap().value(QStringLiteral("name")).toString().toLower(); });
        out << QVariantMap{ { "id", QLatin1String(c.id) }, { "label", tl(c.label) }, { "current", cur },
                            { "currentName", curName.isEmpty() ? cur : curName }, { "candidates", cands } };
    }
    // terminal nie ma typu MIME – osobna lista (Kafel-Ui: terminals.h)
    const QString terminal = Terminals::current();
    QVariantList cands;
    QString name;
    for (const Terminals::Terminal &t : Terminals::installed()) {
        if (t.id == terminal) name = t.name;
        cands << QVariantMap{ { "id", t.id }, { "name", t.name } };
    }
    out << QVariantMap{ { "id", "terminal" }, { "label", tl("Terminal") }, { "current", terminal }, { "currentName", name }, { "candidates", cands } };
    return out;
}

void SettingsBackend::setDefaultApp(const QString &categoryId, const QString &desktopId)
{
    if (categoryId == QLatin1String("terminal")) { Terminals::choose(desktopId); emit defaultAppsChanged(); return; }
    QStringList mimes;
    for (const MimeCategory &c : mimeCategories())
        if (categoryId == QLatin1String(c.id)) mimes = c.mimes;
    queueAction([mimes, desktopId] {
        for (const QString &mime : mimes) exec(QStringLiteral("xdg-mime"), { QStringLiteral("default"), desktopId, mime }, 8000);
    }, [this] { emit defaultAppsChanged(); });
}

// ---------- gesty ----------
bool SettingsBackend::inputReadable() const
{
    for (const QString &n : QDir(QStringLiteral("/dev/input")).entryList({ QStringLiteral("event*") }, QDir::System))
        if (QFile(QStringLiteral("/dev/input/") + n).open(QIODevice::ReadOnly)) return true;
    return false;
}

bool SettingsBackend::inInputGroup() const
{
    return run(QStringLiteral("id"), { QStringLiteral("-nG") }).split(' ').contains(QLatin1String("input"));
}

QString SettingsBackend::gestureStatus() const
{
    QFile f(qEnvironmentVariable("XDG_RUNTIME_DIR") + QStringLiteral("/kafel-gestures.status"));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

// ---------- rozdzielczość ----------
static QDBusInterface *outputIface()
{
    static QDBusInterface iface(QStringLiteral("org.kafel.Shell"), QStringLiteral("/org/kafel/Output"),
                                QStringLiteral("org.kafel.Output"), QDBusConnection::sessionBus());
    return &iface;
}

QVariantList SettingsBackend::outputs() const
{
    // testy strony Wyświetlacz bez Kafla: KAFEL_TEST_OUTPUTS='[{"name":…}]' (format odpowiedzi Describe)
    if (qEnvironmentVariableIsSet("KAFEL_TEST_OUTPUTS"))
        return QJsonDocument::fromJson(qgetenv("KAFEL_TEST_OUTPUTS")).array().toVariantList();
    QDBusInterface *i = outputIface();
    if (!i->isValid()) return {};
    QDBusReply<QString> r = i->call(QStringLiteral("Describe"));
    if (!r.isValid()) return {};
    return QJsonDocument::fromJson(r.value().toUtf8()).array().toVariantList();
}

void SettingsBackend::outputSetMode(const QString &head, int w, int h, double hz)
{
    QDBusInterface *i = outputIface();
    if (!i->isValid()) { emit outputModeApplied(false); return; }
    // odpowiedź przychodzi po zastosowaniu trybu (opóźniona); długi limit czasu
    i->setTimeout(8000);
    auto *w2 = new QDBusPendingCallWatcher(i->asyncCall(QStringLiteral("SetMode"), head, w, h, hz, false), this);
    connect(w2, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *cw) {
        QDBusPendingReply<bool> r = *cw;
        emit outputModeApplied(!r.isError() && r.value());
        cw->deleteLater();
    });
}

void SettingsBackend::outputSetLayout(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror)
{
    auto *w = new QDBusPendingCallWatcher(outputIface()->asyncCall(QStringLiteral("SetLayout"), order, primary, off, mirror), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        const QDBusPendingReply<bool> r = *w;
        emit outputLayoutApplied(!r.isError() && r.value());
        w->deleteLater();
    });
}

void SettingsBackend::outputConfirm() { if (outputIface()->isValid()) outputIface()->asyncCall(QStringLiteral("Confirm")); }
void SettingsBackend::outputRevert() { if (outputIface()->isValid()) outputIface()->asyncCall(QStringLiteral("Revert")); }

// ---------- udostępnianie ekranu ----------
bool SettingsBackend::portalFrontendInstalled() const
{
    return !Distro::findHelper(QStringLiteral("xdg-desktop-portal"), {}).isEmpty();
}

bool SettingsBackend::kafelPortalInstalled() const
{
    // xdg-desktop-portal czyta pliki .portal tylko ze swojego katalogu (albo XDG_DESKTOP_PORTAL_DIR)
    const QString dir = qEnvironmentVariable("XDG_DESKTOP_PORTAL_DIR", QStringLiteral("/usr/share/xdg-desktop-portal/portals"));
    return QFile::exists(dir + QStringLiteral("/kafel.portal"));
}

QString SettingsBackend::installCommand(const QStringList &packages) const
{
    return Distro::installCommand(packages);
}

bool SettingsBackend::pipewireRunning() const
{
    return QFile::exists(qEnvironmentVariable("XDG_RUNTIME_DIR") + QStringLiteral("/pipewire-0"));
}

// ---------- motywy aplikacji ----------
QString SettingsBackend::effectiveQtStyle() const
{
    SystemConfig cfg;
    const QString s = cfg.qtStyle();
    QStringList ids;
    for (const QVariant &v : qtStyles()) ids << v.toMap().value(QStringLiteral("id")).toString();
    if (!s.isEmpty() && ids.contains(s)) return s;                  // zapisany styl wciąż istnieje
    if (ids.contains(QStringLiteral("kafel"))) return QStringLiteral("kafel");
    return ids.contains(QStringLiteral("kde")) ? QStringLiteral("kde") : ids.value(0);
}

QVariantList SettingsBackend::qtStyles() const
{
    QVariantList out;
    if (SystemConfig::kafelStyleAvailable())
        out << QVariantMap{ { "id", "kafel" }, { "label", "Kafel" },
                            { "desc", tl("Płaski, kwadratowy, z akcentem Kafla i jasnym/ciemnym motywem z ustawień – jak aplikacja Ustawienia. Zalecany.") } };
    if (QFile::exists(QLibraryInfo::path(QLibraryInfo::PluginsPath) + QStringLiteral("/platformthemes/KDEPlasmaPlatformTheme6.so")))
        out << QVariantMap{ { "id", "kde" }, { "label", tl("KDE (Breeze, kolory z kdeglobals)") },
                            { "desc", tl("Wygląd Plasmy: styl i kolory jak w KDE (zmieniaj kolory w Wygląd lub w ustawieniach KDE).") } };
    if (!SystemConfig::kafelStyleInstalled() && !SystemConfig::kafelQtPluginDir().isEmpty())
        QCoreApplication::addLibraryPath(SystemConfig::kafelQtPluginDir());
    for (const QString &k : QStyleFactory::keys()) {
        if (k.compare(QLatin1String("kafel"), Qt::CaseInsensitive) == 0) continue;
        out << QVariantMap{ { "id", k }, { "label", k },
                            { "desc", k.compare(QLatin1String("Fusion"), Qt::CaseInsensitive) == 0 ? tl("Standardowy styl Qt z domyślnymi, jasnymi kolorami.")
                                       : k.compare(QLatin1String("Windows"), Qt::CaseInsensitive) == 0 ? tl("Klasyczny, płaski styl Windows.")
                                       : tl("Styl Qt zainstalowany w systemie.") } };
    }
    return out;
}

QString SettingsBackend::effectiveGtkTheme() const
{
    SystemConfig cfg;
    const QString t = cfg.gtkTheme();
    if (!t.isEmpty() && SystemConfig::gtkThemeInstalled(t)) return t;
    if (SystemConfig::gtkThemeInstalled(QStringLiteral("Kafel"))) return QStringLiteral("Kafel");
    const QVariantList l = gtkThemes();
    return l.isEmpty() ? QString() : l.first().toMap().value(QStringLiteral("id")).toString();
}

QVariantList SettingsBackend::gtkThemes() const
{
    QVariantList out;
    if (SystemConfig::gtkAvailable())
        out << QVariantMap{ { "id", "Kafel" }, { "label", "Kafel" },
                            { "desc", tl("Płaski, kwadratowy motyw z akcentem Kafla (jasny/ciemny wg ustawień). Dotyczy GTK 3 oraz – przez nakładkę – programów libadwaita (GTK 4). Zalecany.") } };
    QStringList seen { QStringLiteral("Kafel") };
    const QStringList roots { QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/themes"),
                              QDir::homePath() + QStringLiteral("/.themes"), QStringLiteral("/usr/local/share/themes"), QStringLiteral("/usr/share/themes") };
    for (const QString &root : roots)
        for (const QString &name : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (seen.contains(name)) continue;
            const QDir d(root + QLatin1Char('/') + name);
            if (!d.exists(QStringLiteral("gtk-3.0/gtk.css")) && !d.exists(QStringLiteral("gtk-4.0/gtk.css"))) continue;
            seen << name;
            out << QVariantMap{ { "id", name }, { "label", name }, { "desc", tl("Motyw zainstalowany w systemie.") } };
        }
    return out;
}

QVariantList SettingsBackend::iconThemes() const
{
    QVariantList out;
    for (const QString &n : SystemConfig::installedIconThemes()) {
        QString name = n;
        const QString f = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/") + n + QStringLiteral("/index.theme"));
        if (!f.isEmpty()) {
            const QString nm = QSettings(f, QSettings::IniFormat).value(QStringLiteral("Icon Theme/Name")).toString();
            if (!nm.isEmpty()) name = nm;
        }
        out << QVariantMap{ { "id", n }, { "label", name }, { "desc", tl("Motyw ikon zainstalowany w systemie.") } };
    }
    return out;
}

QString SettingsBackend::effectiveIconTheme() const
{
    SystemConfig cfg;
    return SystemConfig::resolveIconTheme(cfg.iconTheme());
}

void SettingsBackend::applyIconTheme(const QString &id)
{
    SystemConfig cfg;
    cfg.setIconTheme(id);
    SystemConfig::applyIconTheme(id);
}

void SettingsBackend::applyGtkTheme(const QString &id)
{
    SystemConfig cfg;
    cfg.setGtkTheme(id);
    SystemConfig::applySessionAppearance();
}

// ---------- autostart ----------

QVariantList SettingsBackend::autostartEntries() const
{
    QVariantList out;
    for (const Autostart::Entry &e : Autostart::entries())
        out << QVariantMap { { QStringLiteral("file"), e.file }, { QStringLiteral("name"), e.name },
                             { QStringLiteral("comment"), e.comment }, { QStringLiteral("icon"), e.icon },
                             { QStringLiteral("exec"), e.exec }, { QStringLiteral("enabled"), e.enabled },
                             { QStringLiteral("hiddenEverywhere"), e.hiddenEverywhere },
                             { QStringLiteral("userEntry"), e.userEntry }, { QStringLiteral("systemd"), e.systemd } };
    return out;
}

bool SettingsBackend::setAutostartEnabled(const QString &file, bool on)
{
    return Autostart::setEnabled(file, on);
}

bool SettingsBackend::hasBattery() const
{
    const QString root = QStringLiteral("/sys/class/power_supply/");
    auto read = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
    };
    const auto supplies = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &n : supplies)
        if (read(root + n + QStringLiteral("/type")) == "Battery" && read(root + n + QStringLiteral("/scope")) != "Device") return true;
    return false;
}

bool SettingsBackend::hasTouchpad() const
{
    if (qEnvironmentVariableIsSet("KAFEL_TEST_TOUCHPAD")) return true;      // testy strony w kontenerze
    const QDir udev(QStringLiteral("/run/udev/data"));
    const auto entries = udev.entryList({ QStringLiteral("c13:*") }, QDir::Files);       // 13 = urządzenia wejścia
    for (const QString &e : entries) {
        QFile f(udev.filePath(e));
        if (f.open(QIODevice::ReadOnly) && f.readAll().contains("ID_INPUT_TOUCHPAD=1")) return true;
    }
    return false;
}

// ---------- czcionki i kursory ----------
QVariantList SettingsBackend::fontFamilies(bool fixed) const
{
    QVariantList out;
    const QStringList all = QFontDatabase::families(QFontDatabase::Latin);
    for (const QString &f : all) {
        if (QFontDatabase::isPrivateFamily(f) || !QFontDatabase::isSmoothlyScalable(f) || (fixed && !QFontDatabase::isFixedPitch(f))) continue;
        out << QVariantMap{ { "id", f }, { "label", f } };
    }
    return out;
}

QString SettingsBackend::effectiveCursorTheme() const { return CursorTheme::name(); }

QVariantList SettingsBackend::cursorThemes() const
{
    QVariantList out;
    for (const QString &n : CursorTheme::installed()) {
        QImage sheet(4 * 36, 36, QImage::Format_ARGB32_Premultiplied);
        sheet.fill(Qt::transparent);
        QPainter p(&sheet);
        int x = 0;
        for (int shape : { Qt::ArrowCursor, Qt::PointingHandCursor, Qt::IBeamCursor, Qt::WaitCursor }) {
            QImage img; QPoint hot;
            if (CursorTheme::loadFrom(n, shape, 24, &img, &hot)) p.drawImage(x + qMax(0, (36 - img.width()) / 2), qMax(0, (36 - img.height()) / 2), img);
            x += 36;
        }
        p.end();
        QByteArray png;
        QBuffer b(&png);
        b.open(QIODevice::WriteOnly);
        sheet.save(&b, "PNG");
        out << QVariantMap{ { "id", n }, { "label", CursorTheme::title(n) }, { "image", QString(QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64())) } };
    }
    return out;
}
