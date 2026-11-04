#include "backend.h"
#include "../distro.h"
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

SettingsBackend::SettingsBackend(const QString &initialPage, QObject *parent) : QObject(parent), m_page(initialPage) {}

QString SettingsBackend::run(const QString &program, const QStringList &args, int timeoutMs) const
{
    if (QStandardPaths::findExecutable(program).isEmpty())
        return {};
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(program, args);
    if (!p.waitForFinished(timeoutMs)) { p.kill(); p.waitForFinished(500); return {}; }
    return QString::fromUtf8(p.readAllStandardOutput());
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
        if (e == QProcess::FailedToStart) { emit operationFinished(what, false, tr("Nie można uruchomić polecenia")); p->deleteLater(); }
    });
    p->start(program, args);
}

QString SettingsBackend::accent() const
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kafel/start.json"));
    if (f.open(QIODevice::ReadOnly)) {
        const QString a = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("settings")).toObject().value(QStringLiteral("accent")).toString();
        if (!a.isEmpty()) return a;
    }
    return QStringLiteral("#4b2c8c");
}

QString SettingsBackend::cpuModel() const
{
    QFile f(QStringLiteral("/proc/cpuinfo"));
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray &l : f.readAll().split('\n'))
            if (l.startsWith("model name")) return QString::fromUtf8(l.mid(l.indexOf(':') + 1)).trimmed();
    return {};
}

QString SettingsBackend::gpuName() const
{
    // pierwsze urządzenie DRM z nazwą sterownika
    for (const QString &card : QDir(QStringLiteral("/sys/class/drm")).entryList({ QStringLiteral("card?") })) {
        QFile f(QStringLiteral("/sys/class/drm/%1/device/uevent").arg(card));
        if (f.open(QIODevice::ReadOnly))
            for (const QByteArray &l : f.readAll().split('\n'))
                if (l.startsWith("DRIVER=")) return QString::fromUtf8(l.mid(7));
    }
    return {};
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
    SystemConfig::applyScheme(scheme, true);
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

// ---------- dźwięk ----------
QVariantList SettingsBackend::audioDevices(const QString &kind) const
{
    QVariantList out;
    const QString k = kind == QLatin1String("source") ? QStringLiteral("sources") : QStringLiteral("sinks");
    const QString def = run(QStringLiteral("pactl"), { QStringLiteral("get-default-") + kind }).trimmed();
    const auto doc = QJsonDocument::fromJson(run(QStringLiteral("pactl"), { QStringLiteral("-f"), QStringLiteral("json"), QStringLiteral("list"), k }).toUtf8());
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject o = v.toObject();
        const QString name = o.value(QStringLiteral("name")).toString();
        if (name.startsWith(QLatin1String("input.loopback.sink.role.")))
            continue;     // wirtualne „role” (multimedia, alarmy...) z PipeWire – nie są urządzeniami
        if (kind == QLatin1String("source") && name.endsWith(QLatin1String(".monitor")))
            continue;     // „monitory” wyjść to nie mikrofony
        double vol = 0;
        const QJsonObject chans = o.value(QStringLiteral("volume")).toObject();
        if (!chans.isEmpty())
            vol = chans.begin()->toObject().value(QStringLiteral("value_percent")).toString().remove('%').toDouble() / 100.0;
        out << QVariantMap{ { "name", name }, { "description", o.value(QStringLiteral("description")).toString() },
                            { "volume", vol }, { "muted", o.value(QStringLiteral("mute")).toBool() }, { "isDefault", name == def } };
    }
    return out;
}

void SettingsBackend::setDefaultAudio(const QString &kind, const QString &name)
{
    run(QStringLiteral("pactl"), { QStringLiteral("set-default-") + kind, name });
}
void SettingsBackend::setAudioVolume(const QString &kind, const QString &name, double v)
{
    run(QStringLiteral("pactl"), { QStringLiteral("set-%1-volume").arg(kind), name, QString::number(qRound(qBound(0.0, v, 1.5) * 100)) + QLatin1Char('%') }, 1500);
}
void SettingsBackend::setAudioMute(const QString &kind, const QString &name, bool mute)
{
    run(QStringLiteral("pactl"), { QStringLiteral("set-%1-mute").arg(kind), name, mute ? QStringLiteral("1") : QStringLiteral("0") }, 1500);
}

// ---------- sieć ----------
static QStringList splitEscaped(const QString &line)
{
    QStringList out; QString cur;
    for (int i = 0; i < line.size(); ++i) {
        if (line[i] == QLatin1Char('\\') && i + 1 < line.size()) { cur += line[++i]; }
        else if (line[i] == QLatin1Char(':')) { out << cur; cur.clear(); }
        else cur += line[i];
    }
    out << cur;
    return out;
}

void SettingsBackend::refreshNetwork()
{
    if (QStandardPaths::findExecutable(QStringLiteral("nmcli")).isEmpty()) {
        m_wifiAvailable = false; emit wifiChanged(); emit wifiScanned({}); return;
    }
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p] {
        QVariantList nets; QString active; QSet<QString> seen;
        for (const QString &line : QString::fromUtf8(p->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
            const QStringList f = splitEscaped(line);   // IN-USE, SSID, SIGNAL, SECURITY
            if (f.size() < 4 || f[1].isEmpty() || seen.contains(f[1])) continue;
            seen.insert(f[1]);
            const bool act = f[0] == QLatin1String("*");
            if (act) active = f[1];
            nets << QVariantMap{ { "ssid", f[1] }, { "signal", f[2].toInt() }, { "security", f[3] }, { "active", act } };
        }
        const bool radio = run(QStringLiteral("nmcli"), { QStringLiteral("radio"), QStringLiteral("wifi") }).trimmed() == QLatin1String("enabled");
        const bool avail = run(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("TYPE"), QStringLiteral("device") })
                               .contains(QLatin1String("wifi"));
        m_wifiAvailable = avail; m_wifiEnabled = radio; m_activeSsid = active;
        emit wifiChanged();
        emit wifiScanned(nets);
        p->deleteLater();
    });
    p->start(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("IN-USE,SSID,SIGNAL,SECURITY"),
                                        QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("list") });
}

void SettingsBackend::setWifiEnabled(bool on)
{
    run(QStringLiteral("nmcli"), { QStringLiteral("radio"), QStringLiteral("wifi"), on ? QStringLiteral("on") : QStringLiteral("off") });
    refreshNetwork();
}

void SettingsBackend::connectWifi(const QString &ssid, const QString &password)
{
    QStringList args { QStringLiteral("--wait"), QStringLiteral("20"), QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("connect"), ssid };
    if (!password.isEmpty()) args << QStringLiteral("password") << password;
    async(QStringLiteral("wifi"), QStringLiteral("nmcli"), args);
}

void SettingsBackend::disconnectWifi()
{
    const QString devs = run(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("DEVICE,TYPE"), QStringLiteral("device") });
    for (const QString &l : devs.split('\n'))
        if (l.endsWith(QLatin1String(":wifi"))) { run(QStringLiteral("nmcli"), { QStringLiteral("device"), QStringLiteral("disconnect"), l.section(':', 0, 0) }, 8000); break; }
    refreshNetwork();
}

bool SettingsBackend::hasNetworkEditor() const { return !QStandardPaths::findExecutable(QStringLiteral("nm-connection-editor")).isEmpty(); }
void SettingsBackend::openNetworkEditor() { QProcess::startDetached(QStringLiteral("nm-connection-editor"), {}); }

// ---------- domyślne aplikacje ----------
namespace {
struct MimeCategory { const char *id; const char *label; QStringList mimes; };
const QList<MimeCategory> &mimeCategories()
{
    static const QList<MimeCategory> c {
        { "browser", "Przeglądarka internetowa", { "x-scheme-handler/http", "x-scheme-handler/https", "text/html" } },
        { "mail", "Poczta e-mail", { "x-scheme-handler/mailto" } },
        { "files", "Menedżer plików", { "inode/directory" } },
        { "text", "Edytor tekstu", { "text/plain" } },
        { "image", "Przeglądarka obrazów", { "image/png", "image/jpeg", "image/gif", "image/webp" } },
        { "video", "Odtwarzacz wideo", { "video/mp4", "video/x-matroska", "video/webm" } },
        { "audio", "Odtwarzacz muzyki", { "audio/mpeg", "audio/flac", "audio/x-wav" } },
        { "pdf", "Przeglądarka PDF", { "application/pdf" } },
        { "archive", "Archiwa", { "application/zip", "application/x-compressed-tar" } },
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
        out << QVariantMap{ { "id", QLatin1String(c.id) }, { "label", QString::fromUtf8(c.label) }, { "current", cur },
                            { "currentName", curName.isEmpty() ? cur : curName }, { "candidates", cands } };
    }
    return out;
}

void SettingsBackend::setDefaultApp(const QString &categoryId, const QString &desktopId)
{
    for (const MimeCategory &c : mimeCategories())
        if (categoryId == QLatin1String(c.id))
            for (const QString &mime : c.mimes)
                run(QStringLiteral("xdg-mime"), { QStringLiteral("default"), desktopId, mime }, 8000);
}

// ---------- Bluetooth ----------
void SettingsBackend::refreshBluetooth()
{
    if (QStandardPaths::findExecutable(QStringLiteral("bluetoothctl")).isEmpty()) {
        m_btAvailable = false; m_btPowered = false; emit btChanged(); emit btDevices({}); return;
    }
    const QString show = run(QStringLiteral("bluetoothctl"), { QStringLiteral("show") });
    m_btAvailable = show.contains(QLatin1String("Controller"));
    m_btPowered = show.contains(QLatin1String("Powered: yes"));
    emit btChanged();
    QVariantList devs;
    if (m_btAvailable) {
        static const QRegularExpression re(QStringLiteral("^Device\\s+(\\S+)\\s+(.*)$"));
        for (const QString &l : run(QStringLiteral("bluetoothctl"), { QStringLiteral("devices") }).split('\n', Qt::SkipEmptyParts)) {
            const auto m = re.match(l.trimmed());
            if (!m.hasMatch()) continue;
            const QString info = run(QStringLiteral("bluetoothctl"), { QStringLiteral("info"), m.captured(1) }, 2500);
            auto flag = [&](const char *k) { return info.contains(QLatin1String(k) + QLatin1String(": yes")); };
            devs << QVariantMap{ { "mac", m.captured(1) }, { "name", m.captured(2) }, { "paired", flag("Paired") },
                                 { "connected", flag("Connected") }, { "trusted", flag("Trusted") } };
        }
    }
    emit btDevices(devs);
}

void SettingsBackend::setBtPowered(bool on)
{
    run(QStringLiteral("bluetoothctl"), { QStringLiteral("power"), on ? QStringLiteral("on") : QStringLiteral("off") }, 6000);
    refreshBluetooth();
}

void SettingsBackend::btScan()
{
    emit btScanning(true);
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p] { p->deleteLater(); emit btScanning(false); refreshBluetooth(); });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) { p->deleteLater(); emit btScanning(false); } });
    p->start(QStringLiteral("bluetoothctl"), { QStringLiteral("--timeout"), QStringLiteral("8"), QStringLiteral("scan"), QStringLiteral("on") });
}

void SettingsBackend::btAction(const QString &action, const QString &mac)
{
    static const QStringList allowed { QStringLiteral("connect"), QStringLiteral("disconnect"), QStringLiteral("pair"), QStringLiteral("remove") };
    static const QRegularExpression macRe(QStringLiteral("^[0-9A-Fa-f:]{17}$"));
    if (!allowed.contains(action) || !macRe.match(mac).hasMatch()) return;
    // parowanie: zaufaj i połącz od razu po udanym sparowaniu
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p, action, mac](int code, QProcess::ExitStatus) {
        QString msg = QString::fromUtf8(p->readAllStandardOutput()).trimmed();
        if (code == 0 && action == QLatin1String("pair")) {
            run(QStringLiteral("bluetoothctl"), { QStringLiteral("trust"), mac });
            run(QStringLiteral("bluetoothctl"), { QStringLiteral("connect"), mac }, 15000);
        }
        emit operationFinished(QStringLiteral("bluetooth"), code == 0 && !msg.contains(QLatin1String("Failed")), msg.section('\n', -1));
        p->deleteLater();
        refreshBluetooth();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) { emit operationFinished(QStringLiteral("bluetooth"), false, QStringLiteral("Nie można uruchomić bluetoothctl")); p->deleteLater(); } });
    p->start(QStringLiteral("bluetoothctl"), { QStringLiteral("--timeout"), QStringLiteral("30"), action, mac });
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

void SettingsBackend::outputConfirm() { if (outputIface()->isValid()) outputIface()->asyncCall(QStringLiteral("Confirm")); }
void SettingsBackend::outputRevert() { if (outputIface()->isValid()) outputIface()->asyncCall(QStringLiteral("Revert")); }

// ---------- udostępnianie ekranu ----------
bool SettingsBackend::screencastPortalInstalled() const
{
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation) << QStringLiteral("/usr/local/share"))
        if (QFile::exists(d + QStringLiteral("/xdg-desktop-portal/portals/wlr.portal"))) return true;
    return !Distro::findHelper(QStringLiteral("xdg-desktop-portal-wlr"), { QStringLiteral("xdg-desktop-portal") }).isEmpty();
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
                            { "desc", "Płaski, kwadratowy, z akcentem Kafla i jasnym/ciemnym motywem z ustawień – jak aplikacja Ustawienia. Zalecany." } };
    if (QFile::exists(QLibraryInfo::path(QLibraryInfo::PluginsPath) + QStringLiteral("/platformthemes/KDEPlasmaPlatformTheme6.so")))
        out << QVariantMap{ { "id", "kde" }, { "label", "KDE (Breeze, kolory z kdeglobals)" },
                            { "desc", "Wygląd Plasmy: styl i kolory jak w KDE (zmieniaj kolory w Wygląd lub w ustawieniach KDE)." } };
    if (!SystemConfig::kafelStyleInstalled() && !SystemConfig::kafelQtPluginDir().isEmpty())
        QCoreApplication::addLibraryPath(SystemConfig::kafelQtPluginDir());
    for (const QString &k : QStyleFactory::keys()) {
        if (k.compare(QLatin1String("kafel"), Qt::CaseInsensitive) == 0) continue;
        out << QVariantMap{ { "id", k }, { "label", k },
                            { "desc", k.compare(QLatin1String("Fusion"), Qt::CaseInsensitive) == 0 ? QStringLiteral("Standardowy styl Qt z domyślnymi, jasnymi kolorami.")
                                       : k.compare(QLatin1String("Windows"), Qt::CaseInsensitive) == 0 ? QStringLiteral("Klasyczny, płaski styl Windows.")
                                       : QStringLiteral("Styl Qt zainstalowany w systemie.") } };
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
                            { "desc", "Płaski, kwadratowy motyw z akcentem Kafla (jasny/ciemny wg ustawień). Dotyczy GTK 3 oraz – przez nakładkę – programów libadwaita (GTK 4). Zalecany." } };
    QStringList seen { QStringLiteral("Kafel") };
    const QStringList roots { QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/themes"),
                              QDir::homePath() + QStringLiteral("/.themes"), QStringLiteral("/usr/local/share/themes"), QStringLiteral("/usr/share/themes") };
    for (const QString &root : roots)
        for (const QString &name : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (seen.contains(name)) continue;
            const QDir d(root + QLatin1Char('/') + name);
            if (!d.exists(QStringLiteral("gtk-3.0/gtk.css")) && !d.exists(QStringLiteral("gtk-4.0/gtk.css"))) continue;
            seen << name;
            out << QVariantMap{ { "id", name }, { "label", name }, { "desc", QStringLiteral("Motyw zainstalowany w systemie.") } };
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
        out << QVariantMap{ { "id", n }, { "label", name }, { "desc", QStringLiteral("Motyw ikon zainstalowany w systemie.") } };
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
    QIcon::setThemeName(SystemConfig::resolveIconTheme(id));
}

void SettingsBackend::applyGtkTheme(const QString &id)
{
    SystemConfig cfg;
    cfg.setGtkTheme(id);
    SystemConfig::applyGtkTheme(id, cfg.scheme());
}
