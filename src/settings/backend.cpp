#include "backend.h"
#include "../autostart.h"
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
        if (e == QProcess::FailedToStart) { emit operationFinished(what, false, tr("Nie można uruchomić polecenia")); p->deleteLater(); }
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

// ---------- dźwięk ----------
QVariantList SettingsBackend::audioDevices(const QString &kind) const { return listAudio(kind); }

void SettingsBackend::refreshAudio()
{
    if (m_audioBusy) return;          // poprzednie odświeżanie jeszcze trwa (np. serwer dźwięku nie odpowiada)
    m_audioBusy = true;
    background([] { return QVariant(QVariantList{ listAudio(QStringLiteral("sink")), listAudio(QStringLiteral("source")) }); },
               [this](const QVariant &r) {
                   m_audioBusy = false;
                   const QVariantList l = r.toList();
                   emit audioListed(l.value(0).toList(), l.value(1).toList());
               });
}

QVariantList SettingsBackend::listAudio(const QString &kind)
{
    QVariantList out;
    const QString k = kind == QLatin1String("source") ? QStringLiteral("sources") : QStringLiteral("sinks");
    const QString def = exec(QStringLiteral("pactl"), { QStringLiteral("get-default-") + kind }).trimmed();
    const auto doc = QJsonDocument::fromJson(exec(QStringLiteral("pactl"), { QStringLiteral("-f"), QStringLiteral("json"), QStringLiteral("list"), k }).toUtf8());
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
    queueAction([kind, name] { exec(QStringLiteral("pactl"), { QStringLiteral("set-default-") + kind, name }); },
                [this] { refreshAudio(); });
}
// Przeciąganie suwaka: wiele wartości na sekundę – w kolejce jest najwyżej jedno ustawienie na urządzenie,
// które w chwili wykonania bierze najświeższą wartość
void SettingsBackend::setAudioVolume(const QString &kind, const QString &name, double v)
{
    const QString key = kind + QLatin1Char('|') + name;
    {
        QMutexLocker lock(&m_volMutex);
        const bool queued = m_volWanted.contains(key);
        m_volWanted.insert(key, v);
        if (queued) return;
    }
    queueAction([this, kind, name, key] {
        double val;
        {
            QMutexLocker lock(&m_volMutex);
            val = m_volWanted.take(key);
        }
        exec(QStringLiteral("pactl"), { QStringLiteral("set-%1-volume").arg(kind), name, QString::number(qRound(qBound(0.0, val, 1.5) * 100)) + QLatin1Char('%') }, 1500);
    });
}
void SettingsBackend::setAudioMute(const QString &kind, const QString &name, bool mute)
{
    queueAction([kind, name, mute] { exec(QStringLiteral("pactl"), { QStringLiteral("set-%1-mute").arg(kind), name, mute ? QStringLiteral("1") : QStringLiteral("0") }, 1500); },
                [this] { refreshAudio(); });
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
        m_wifiAvailable = false; m_wifiKnown = true; emit wifiChanged(); emit wifiScanned({}); return;
    }
    if (m_netBusy) return;
    m_netBusy = true;
    // najpierw szybki stan karty (Sprawdzanie… znika od razu), potem lista sieci (nmcli skanuje – kilka sekund)
    background([] {
        const bool radio = exec(QStringLiteral("nmcli"), { QStringLiteral("radio"), QStringLiteral("wifi") }).trimmed() == QLatin1String("enabled");
        const bool avail = exec(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("TYPE"), QStringLiteral("device") })
                               .split(QLatin1Char('\n')).contains(QStringLiteral("wifi"));
        // aktywne połączenie Wi-Fi od razu (lista sieci przyjdzie dopiero po skanowaniu)
        QString active;
        for (const QString &l : exec(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("NAME,TYPE"),
                                                               QStringLiteral("connection"), QStringLiteral("show"), QStringLiteral("--active") }).split(QLatin1Char('\n')))
            if (l.endsWith(QLatin1String(":802-11-wireless"))) { active = splitEscaped(l.section(QLatin1Char(':'), 0, -2)).value(0); break; }
        return QVariant(QVariantList{ radio, avail, active });
    }, [this](const QVariant &r) {
        m_wifiEnabled = r.toList().value(0).toBool();
        m_wifiAvailable = r.toList().value(1).toBool();
        m_activeSsid = m_wifiEnabled ? r.toList().value(2).toString() : QString();
        m_wifiKnown = true;
        emit wifiChanged();
        if (!m_wifiAvailable || !m_wifiEnabled) { m_netBusy = false; emit wifiScanned({}); return; }
        scanWifi();
    });
}

void SettingsBackend::scanWifi()
{
    auto *p = new QProcess(this);
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { m_netBusy = false; p->deleteLater(); } });
    connect(p, &QProcess::finished, this, [this, p] {
        m_netBusy = false;
        QVariantList nets; QString active; QSet<QString> seen;
        for (const QString &line : QString::fromUtf8(p->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
            const QStringList f = splitEscaped(line);   // IN-USE, SSID, SIGNAL, SECURITY
            if (f.size() < 4 || f[1].isEmpty() || seen.contains(f[1])) continue;
            seen.insert(f[1]);
            const bool act = f[0] == QLatin1String("*");
            if (act) active = f[1];
            nets << QVariantMap{ { "ssid", f[1] }, { "signal", f[2].toInt() }, { "security", f[3] }, { "active", act } };
        }
        m_activeSsid = active;
        emit wifiChanged();
        emit wifiScanned(nets);
        p->deleteLater();
    });
    p->start(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("IN-USE,SSID,SIGNAL,SECURITY"),
                                        QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("list") });
}

void SettingsBackend::setWifiEnabled(bool on)
{
    m_wifiEnabled = on;                // przełącznik reaguje od razu; odświeżenie potwierdzi stan
    if (!on) m_activeSsid.clear();
    emit wifiChanged();
    queueAction([on] { exec(QStringLiteral("nmcli"), { QStringLiteral("radio"), QStringLiteral("wifi"), on ? QStringLiteral("on") : QStringLiteral("off") }, 8000); },
                [this] { refreshNetwork(); });
}

void SettingsBackend::connectWifi(const QString &ssid, const QString &password)
{
    QStringList args { QStringLiteral("--wait"), QStringLiteral("20"), QStringLiteral("device"), QStringLiteral("wifi"), QStringLiteral("connect"), ssid };
    if (!password.isEmpty()) args << QStringLiteral("password") << password;
    async(QStringLiteral("wifi"), QStringLiteral("nmcli"), args);
}

void SettingsBackend::disconnectWifi()
{
    queueAction([] {
        const QString devs = exec(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("DEVICE,TYPE"), QStringLiteral("device") });
        for (const QString &l : devs.split('\n'))
            if (l.endsWith(QLatin1String(":wifi"))) { exec(QStringLiteral("nmcli"), { QStringLiteral("device"), QStringLiteral("disconnect"), l.section(':', 0, 0) }, 8000); break; }
    }, [this] { refreshNetwork(); });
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
    QStringList mimes;
    for (const MimeCategory &c : mimeCategories())
        if (categoryId == QLatin1String(c.id)) mimes = c.mimes;
    queueAction([mimes, desktopId] {
        for (const QString &mime : mimes) exec(QStringLiteral("xdg-mime"), { QStringLiteral("default"), desktopId, mime }, 8000);
    }, [this] { emit defaultAppsChanged(); });
}

// ---------- Bluetooth ----------
void SettingsBackend::refreshBluetooth()
{
    if (QStandardPaths::findExecutable(QStringLiteral("bluetoothctl")).isEmpty()) {
        m_btAvailable = false; m_btPowered = false; m_btKnown = true; emit btChanged(); emit btDevices({}); return;
    }
    if (m_btBusy) return;
    m_btBusy = true;
    background([] {
        const QString show = exec(QStringLiteral("bluetoothctl"), { QStringLiteral("show") });
        const bool avail = show.contains(QLatin1String("Controller"));
        QVariantList devs;
        if (avail) {
            static const QRegularExpression re(QStringLiteral("^Device\\s+(\\S+)\\s+(.*)$"));
            for (const QString &l : exec(QStringLiteral("bluetoothctl"), { QStringLiteral("devices") }).split('\n', Qt::SkipEmptyParts)) {
                const auto m = re.match(l.trimmed());
                if (!m.hasMatch()) continue;
                const QString info = exec(QStringLiteral("bluetoothctl"), { QStringLiteral("info"), m.captured(1) }, 2500);
                auto flag = [&](const char *k) { return info.contains(QLatin1String(k) + QLatin1String(": yes")); };
                devs << QVariantMap{ { "mac", m.captured(1) }, { "name", m.captured(2) }, { "paired", flag("Paired") },
                                     { "connected", flag("Connected") }, { "trusted", flag("Trusted") } };
            }
        }
        return QVariant(QVariantList{ avail, show.contains(QLatin1String("Powered: yes")), devs });
    }, [this](const QVariant &r) {
        m_btBusy = false;
        const QVariantList l = r.toList();
        m_btAvailable = l.value(0).toBool();
        m_btPowered = l.value(1).toBool();
        m_btKnown = true;
        emit btChanged();
        emit btDevices(l.value(2).toList());
    });
}

void SettingsBackend::setBtPowered(bool on)
{
    m_btPowered = on;                  // przełącznik reaguje od razu
    emit btChanged();
    queueAction([on] { exec(QStringLiteral("bluetoothctl"), { QStringLiteral("power"), on ? QStringLiteral("on") : QStringLiteral("off") }, 6000); },
                [this] { refreshBluetooth(); });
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
        p->deleteLater();
        const bool ok = code == 0 && !msg.contains(QLatin1String("Failed"));
        auto finish = [this, ok, msg] { emit operationFinished(QStringLiteral("bluetooth"), ok, msg.section('\n', -1)); refreshBluetooth(); };
        if (ok && action == QLatin1String("pair")) {
            queueAction([mac] {
                exec(QStringLiteral("bluetoothctl"), { QStringLiteral("trust"), mac });
                exec(QStringLiteral("bluetoothctl"), { QStringLiteral("connect"), mac }, 15000);
            }, finish);
        } else {
            finish();
        }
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
                             { QStringLiteral("userEntry"), e.userEntry } };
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
