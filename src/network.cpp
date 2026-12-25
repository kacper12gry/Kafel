#include "network.h"
#include "translator.h"
#include "distro.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QProcess>
#include <QRegularExpression>
#include <QUuid>
#include <QtEndian>

#include <algorithm>
#include <climits>
#include <pwd.h>
#include <unistd.h>

using StringMap = QMap<QString, QString>;
using MapList = QList<QVariantMap>;

static const QString kNm = QStringLiteral("org.freedesktop.NetworkManager");
static const QString kPath = QStringLiteral("/org/freedesktop/NetworkManager");
static const QString kSettingsPath = kPath + QStringLiteral("/Settings");
static const QString kDevice = kNm + QStringLiteral(".Device");
static const QString kWireless = kDevice + QStringLiteral(".Wireless");
static const QString kWired = kDevice + QStringLiteral(".Wired");
static const QString kAp = kNm + QStringLiteral(".AccessPoint");
static const QString kActive = kNm + QStringLiteral(".Connection.Active");
static const QString kSettings = kNm + QStringLiteral(".Settings");
static const QString kConnection = kSettings + QStringLiteral(".Connection");
static const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");
static const QString kManager = QStringLiteral("org.freedesktop.DBus.ObjectManager");

static const QString kConn = QStringLiteral("connection");
static const QString kWifi = QStringLiteral("802-11-wireless");
static const QString kWifiSec = QStringLiteral("802-11-wireless-security");
static const QString kEthernet = QStringLiteral("802-3-ethernet");
static const QString kEap = QStringLiteral("802-1x");
static const QString kIp4 = QStringLiteral("ipv4");
static const QString kIp6 = QStringLiteral("ipv6");
static const QString kVpn = QStringLiteral("vpn");
static const QString kWg = QStringLiteral("wireguard");

static QString str(const QVariantMap &m, const char *k) { return m.value(QLatin1String(k)).toString(); }
static uint num(const QVariantMap &m, const char *k) { return m.value(QLatin1String(k)).toUInt(); }
static bool flag(const QVariantMap &m, const char *k) { return m.value(QLatin1String(k)).toBool(); }
static QString path(const QVariantMap &m, const char *k) { return m.value(QLatin1String(k)).value<QDBusObjectPath>().path(); }
// wartość złożona: z magistrali jako QDBusArgument, z własnego kodu (i testów) wprost
template<typename T> static T cast(const QVariant &v) { return v.userType() == qMetaTypeId<QDBusArgument>() ? qdbus_cast<T>(v) : v.value<T>(); }

Network::Network(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<NmSettings>();
    qDBusRegisterMetaType<NmObjects>();
    qDBusRegisterMetaType<MapList>();
    qDBusRegisterMetaType<StringMap>();
    m_timer.setSingleShot(true);
    m_timer.setInterval(200);
    connect(&m_timer, &QTimer::timeout, this, &Network::refresh);
    m_limit.setSingleShot(true);
    m_limit.setInterval(90000);
    connect(&m_limit, &QTimer::timeout, this, [this] { cancel(); });
}

// ---------- odczyt stanu ----------

void Network::start()
{
    if (m_started) { refresh(); return; }
    m_started = true;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) { m_known = true; emit changed(); return; }
    bus.connect(kNm, QStringLiteral("/org/freedesktop"), kManager, QStringLiteral("InterfacesAdded"), this, SLOT(onSignal(QDBusMessage)));
    bus.connect(kNm, QStringLiteral("/org/freedesktop"), kManager, QStringLiteral("InterfacesRemoved"), this, SLOT(onSignal(QDBusMessage)));
    bus.connect(kNm, QString(), kProperties, QStringLiteral("PropertiesChanged"), this, SLOT(onSignal(QDBusMessage)));
    bus.connect(kNm, QString(), kConnection, QStringLiteral("Updated"), this, SLOT(onUpdated(QDBusMessage)));
    bus.connect(kNm, QString(), kActive, QStringLiteral("StateChanged"), this, SLOT(onActiveState(QDBusMessage)));
    bus.connect(kNm, QString(), kDevice, QStringLiteral("StateChanged"), this, SLOT(onDeviceState(QDBusMessage)));
    bus.connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("NameOwnerChanged"), { kNm }, QString(), this, SLOT(onOwnerChanged(QString, QString, QString)));
    call(kPath, kNm, QStringLiteral("GetPermissions"), {}, [this](const QDBusMessage &r) {
        const StringMap p = qdbus_cast<StringMap>(r.arguments().value(0));
        m_private = p.value(kNm + QStringLiteral(".settings.modify.system")) != QLatin1String("yes");
    });
    refresh();
}

void Network::onOwnerChanged(const QString &, const QString &, const QString &newOwner)
{
    ++m_service;                                // odpowiedzi poprzedniej usługi już się nie liczą
    m_refreshing = m_again = false;
    m_objects.clear(); m_connections.clear(); m_reading.clear(); m_stale.clear();
    if (!m_busy.isEmpty()) end(false, tl("Usługa sieci została zatrzymana."));
    if (newOwner.isEmpty()) { m_state = {}; emit changed(); }
    else m_timer.start();
}

void Network::onSignal(const QDBusMessage &) { if (!m_timer.isActive()) m_timer.start(); }
void Network::onUpdated(const QDBusMessage &m) { m_stale.insert(m.path()); onSignal(m); }

void Network::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kNm, path, iface, method);
    m.setArguments(args);
    m.setAutoStartService(false);
    m.setInteractiveAuthorizationAllowed(true);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, INT_MAX), this);    // może czekać na hasło administratora
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] { w->deleteLater(); if (done) done(w->reply()); });
}

void Network::refresh()
{
    if (m_refreshing) { m_again = true; return; }
    m_refreshing = true;
    call(QStringLiteral("/org/freedesktop"), kManager, QStringLiteral("GetManagedObjects"), {}, [this, service = m_service](const QDBusMessage &r) {
        if (service != m_service) return;
        m_objects = r.type() == QDBusMessage::ErrorMessage ? NmObjects() : qdbus_cast<NmObjects>(r.arguments().value(0));
        for (auto it = m_connections.begin(); it != m_connections.end();)
            it = m_objects.contains(QDBusObjectPath(it.key())) ? std::next(it) : m_connections.erase(it);
        m_reading.clear();
        for (auto it = m_objects.cbegin(); it != m_objects.cend(); ++it)
            if (it->contains(kConnection) && (!m_connections.contains(it.key().path()) || m_stale.contains(it.key().path()))) m_reading.insert(it.key().path());
        m_stale.clear();
        if (m_reading.isEmpty()) { publish(); return; }
        const QSet<QString> paths = m_reading;
        for (const QString &p : paths)
            call(p, kConnection, QStringLiteral("GetSettings"), {}, [this, p, service](const QDBusMessage &r) {
                if (service != m_service) return;
                if (r.type() != QDBusMessage::ErrorMessage) m_connections.insert(p, qdbus_cast<NmSettings>(r.arguments().value(0)));    // błąd: cudze połączenie
                if (m_reading.remove(p) && m_reading.isEmpty()) publish();
            });
    });
}

void Network::publish()
{
    m_refreshing = false;
    const State s = parse(m_objects, m_connections);
    const bool first = !m_known;
    m_known = true;
    if (first || !(s == m_state)) { m_state = s; emit changed(); }
    if (m_again) { m_again = false; m_timer.start(); }
}

static QString security(uint flags, uint wpa, uint rsn)
{
    const uint k = wpa | rsn;
    if (k & (0x200 | 0x2000)) return QStringLiteral("eap");
    if (k & 0x100) return QStringLiteral("psk");
    if (k & 0x400) return QStringLiteral("sae");
    if (k & (0x800 | 0x1000)) return QStringLiteral("owe");
    return flags & 1 ? QStringLiteral("wep") : QStringLiteral("open");
}

static QString security(const NmSettings &s)
{
    if (!s.contains(kWifiSec)) return QStringLiteral("open");
    const QString k = str(s.value(kWifiSec), "key-mgmt");
    if (k.startsWith(QLatin1String("wpa-eap")) || k == QLatin1String("ieee8021x")) return QStringLiteral("eap");
    return k == QLatin1String("wpa-psk") ? QStringLiteral("psk") : k == QLatin1String("sae") || k == QLatin1String("owe") ? k
         : k == QLatin1String("none") ? QStringLiteral("wep") : QStringLiteral("open");
}
// zapisane WPA2 pasuje też do sieci, która przeszła na WPA3, a „otwarta” do szyfrowanej bez hasła (OWE)
static QString family(const QString &sec)
{
    return sec == QLatin1String("sae") ? QStringLiteral("psk") : sec == QLatin1String("owe") ? QStringLiteral("open") : sec;
}

Network::State Network::parse(const NmObjects &objects, const QMap<QString, NmSettings> &connections)
{
    State s;
    const auto get = [&](const QString &p, const QString &iface) { return objects.value(QDBusObjectPath(p)).value(iface); };
    const QVariantMap nm = get(kPath, kNm);
    s.available = !nm.isEmpty();
    s.wifiEnabled = flag(nm, "WirelessEnabled");
    s.wifiBlocked = nm.contains(QStringLiteral("WirelessHardwareEnabled")) && !flag(nm, "WirelessHardwareEnabled");

    QMap<QString, uint> states;             // połączenie → 1 łączy, 2 działa
    for (const NmSettings &o : objects)
        if (o.contains(kActive)) {
            const uint st = num(o.value(kActive), "State");
            if (st == 1 || st == 2) states.insert(path(o.value(kActive), "Connection"), st);
        }
    const auto idOf = [&](const QVariantMap &device) { return path(get(path(device, "ActiveConnection"), kActive), "Connection"); };

    QVariantMap wifi;
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const QVariantMap d = it->value(kDevice);
        // stan 20 („niedostępna”) ma też karta wyłączona przełącznikiem
        if (it->contains(kWireless) && num(d, "State") >= 20 && (s.wifiDevice.isEmpty() || (num(d, "State") == 100 && num(get(s.wifiDevice, kDevice), "State") != 100))) {
            s.wifiDevice = it.key().path();
            wifi = it->value(kWireless);
        }
        if (it->contains(kWired) && num(d, "State") > 10) {
            const QString id = idOf(d);
            QString use = id;               // bez połączenia: profil przypisany do tej karty
            if (use.isEmpty())
                for (const QDBusObjectPath &p : cast<QList<QDBusObjectPath>>(d.value(QStringLiteral("AvailableConnections")))) { use = p.path(); break; }
            s.wired << QVariantMap{ { "device", str(d, "Interface") }, { "active", states.value(id) == 2 }, { "connecting", states.value(id) == 1 },
                                    { "cable", num(d, "State") > 20 }, { "id", use }, { "name", str(connections.value(use).value(kConn), "id") } };
        }
    }

    const QString activeAp = path(wifi, "ActiveAccessPoint");
    const QString wifiConnection = s.wifiDevice.isEmpty() ? QString() : idOf(get(s.wifiDevice, kDevice));
    struct Net { QByteArray ssid; QString sec; int signal = 0; bool current = false; };
    QMap<QString, Net> nets;
    for (const QDBusObjectPath &p : cast<QList<QDBusObjectPath>>(wifi.value(QStringLiteral("AccessPoints")))) {
        const QVariantMap ap = get(p.path(), kAp);
        const QByteArray ssid = ap.value(QStringLiteral("Ssid")).toByteArray();
        if (ssid.isEmpty() || ssid.count('\0') == ssid.size()) continue;        // ukryta
        const QString sec = security(num(ap, "Flags"), num(ap, "WpaFlags"), num(ap, "RsnFlags"));
        Net &n = nets[QString::fromLatin1(ssid.toHex()) + QLatin1Char(':') + family(sec)];
        const bool stronger = n.ssid.isEmpty() || int(num(ap, "Strength")) > n.signal;
        n.ssid = ssid;
        if (stronger) { n.signal = int(num(ap, "Strength")); n.sec = sec; }
        n.current |= p.path() == activeAp;
    }
    QMap<QString, QString> saved;           // klucz sieci → zapisane połączenie
    for (auto it = connections.begin(); it != connections.end(); ++it) {
        const QString type = str(it->value(kConn), "type"), name = str(it->value(kConn), "id");
        if (type == kWifi) {
            const QString mode = str(it->value(kWifi), "mode");
            if (mode == QLatin1String("ap") || mode == QLatin1String("adhoc") || mode == QLatin1String("mesh")) continue;
            const QString key = QString::fromLatin1(it->value(kWifi).value(QStringLiteral("ssid")).toByteArray().toHex()) + QLatin1Char(':') + family(security(it.value()));
            if (!nets.contains(key)) s.remembered << QVariantMap{ { "id", it.key() }, { "name", name } };
            else if (!saved.contains(key) || it.key() == wifiConnection) saved.insert(key, it.key());
        } else if (type == kVpn || type == kWg) {
            const QString service = str(it->value(kVpn), "service-type").section(QLatin1Char('.'), -1);
            const QString label = type == kWg ? QStringLiteral("WireGuard") : service == QLatin1String("openvpn") ? QStringLiteral("OpenVPN") : service;
            s.vpns << QVariantMap{ { "id", it.key() }, { "name", name }, { "type", label }, { "active", states.value(it.key()) == 2 }, { "connecting", states.value(it.key()) == 1 } };
        }
    }
    for (auto it = nets.begin(); it != nets.end(); ++it) {
        const QString id = saved.value(it.key());
        const uint st = it->current || (!id.isEmpty() && id == wifiConnection) ? states.value(wifiConnection) : 0;
        const QString ssid = QString::fromUtf8(it->ssid);
        if (st == 2) s.ssid = ssid;
        s.networks << QVariantMap{ { "key", it.key() }, { "ssid", ssid }, { "signal", it->signal }, { "security", it->sec },
                                   { "active", st == 2 }, { "connecting", st == 1 }, { "saved", id } };
    }
    if (s.ssid.isEmpty() && states.value(wifiConnection) == 2) s.ssid = str(connections.value(wifiConnection).value(kConn), "id");
    // sygnał tylko z grubsza: dokładna kolejność przestawiałaby wiersze pod kursorem przy każdym odczycie
    const auto rank = [](const QVariantMap &n) {
        const int sig = n.value(QStringLiteral("signal")).toInt();
        return flag(n, "active") || flag(n, "connecting") ? 0 : !str(n, "saved").isEmpty() ? 1 : sig >= 60 ? 2 : sig >= 30 ? 3 : 4; };
    std::stable_sort(s.networks.begin(), s.networks.end(), [&](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        return rank(x) != rank(y) ? rank(x) < rank(y) : str(x, "ssid").compare(str(y, "ssid"), Qt::CaseInsensitive) < 0; });
    const auto byName = [](const QVariant &a, const QVariant &b) { return str(a.toMap(), "name").compare(str(b.toMap(), "name"), Qt::CaseInsensitive) < 0; };
    std::stable_sort(s.remembered.begin(), s.remembered.end(), byName);
    std::stable_sort(s.vpns.begin(), s.vpns.end(), byName);
    return s;
}

// ---------- łączenie ----------

void Network::scan()
{
    if (wifiAvailable() && wifiEnabled()) call(m_state.wifiDevice, kWireless, QStringLiteral("RequestScan"), { QVariantMap() });
}

void Network::setWifiEnabled(bool on)
{
    m_state.wifiEnabled = on;               // przełącznik reaguje od razu
    emit changed();
    call(kPath, kProperties, QStringLiteral("Set"), { kNm, QStringLiteral("WirelessEnabled"), QVariant::fromValue(QDBusVariant(on)) }, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) emit finished(false, tl("Nie udało się przełączyć Wi-Fi: %1").arg(r.errorMessage()));
        m_timer.start();
    });
}

void Network::begin(const QString &busy, const QString &name, bool enterprise)
{
    m_busy = busy; m_busyName = name; m_enterprise = enterprise;
    m_active.clear(); m_created.clear(); m_activeStates.clear();
    m_deviceReason = 0; m_ending = false;
    m_limit.start();
    emit changed();
}

void Network::end(bool ok, const QString &message)
{
    m_limit.stop();
    m_busy.clear(); m_active.clear();
    if (!ok && !m_created.isEmpty()) call(m_created, kConnection, QStringLiteral("Delete"), {});      // nieudana nowa sieć nie zostaje w zapisanych
    m_created.clear();
    emit changed();
    emit finished(ok, message);
    m_timer.start();
}

void Network::track(const QDBusMessage &r, int pathIndex)
{
    if (m_busy.isEmpty()) return;
    if (r.type() == QDBusMessage::ErrorMessage) { end(false, tl("Nie udało się połączyć z „%1”: %2").arg(m_busyName, r.errorMessage())); return; }
    m_active = r.arguments().value(pathIndex).value<QDBusObjectPath>().path();
    check();
}

void Network::onActiveState(const QDBusMessage &m)
{
    if (!m_busy.isEmpty()) {
        m_activeStates.insert(m.path(), { m.arguments().value(0).toUInt(), m.arguments().value(1).toUInt() });
        check();
    }
    onSignal(m);
}

void Network::onDeviceState(const QDBusMessage &m)
{
    if (!m_busy.isEmpty() && m.arguments().value(0).toUInt() == 120) m_deviceReason = m.arguments().value(2).toUInt();
    onSignal(m);
}

void Network::check()
{
    if (m_active.isEmpty() || m_ending || !m_activeStates.contains(m_active)) return;
    const auto [state, reason] = m_activeStates.value(m_active);
    if (state == 2) { end(true, tl("Połączono z „%1”.").arg(m_busyName)); return; }
    if (state != 4) return;
    m_ending = true;
    QTimer::singleShot(200, this, [this, reason = reason] {         // powód z karty sieciowej może przyjść chwilę po rozłączeniu
        if (!m_ending || m_busy.isEmpty()) return;
        m_ending = false;
        bool secret = false;
        const QString text = failureText(reason, m_deviceReason, m_enterprise, &secret), busy = m_busy;
        end(false, tl("Nie udało się połączyć z „%1”. %2").arg(m_busyName, text));
        if (secret) emit passwordNeeded(busy);
    });
}

QString Network::failureText(uint active, uint device, bool enterprise, bool *needsSecret)
{
    *needsSecret = active == 9 || active == 10 || device == 7 || (enterprise && device >= 8 && device <= 11);
    if (*needsSecret)
        return enterprise ? tl("Serwer odrzucił dane logowania albo nie zgadza się jego certyfikat.") : tl("Hasło jest błędne albo go brakuje.");
    if (device == 53) return tl("Sieci nie ma w zasięgu.");
    if (device == 5 || (device >= 15 && device <= 17) || active == 5) return tl("Sieć nie przydzieliła adresu IP.");
    if (device >= 8 && device <= 11) return tl("Punkt dostępu odrzucił połączenie albo nie odpowiada.");
    if (active == 6 || active == 7) return tl("Serwer nie odpowiada.");
    if (active == 8 || active == 4) return tl("Usługa VPN zakończyła się błędem.");
    if (active == 2) return tl("Przerwano.");
    return {};
}

void Network::cancel()
{
    if (m_busy.isEmpty()) return;
    if (!m_active.isEmpty()) call(kPath, kNm, QStringLiteral("DeactivateConnection"), { QVariant::fromValue(QDBusObjectPath(m_active)) });
    end(false, m_limit.isActive() ? tl("Przerwano łączenie z „%1”.").arg(m_busyName) : tl("„%1” nie odpowiada.").arg(m_busyName));
}

QString Network::deviceFor(const QString &id) const
{
    const QString type = str(m_connections.value(id).value(kConn), "type");
    if (type == kWifi) return m_state.wifiDevice;
    if (type == kEthernet)
        for (auto it = m_objects.begin(); it != m_objects.end(); ++it)
            for (const QVariant &w : m_state.wired)
                if (it->contains(kWired) && str(w.toMap(), "id") == id && str(it->value(kDevice), "Interface") == str(w.toMap(), "device")) return it.key().path();
    return QStringLiteral("/");
}

QString Network::activeFor(const QString &id) const
{
    for (auto it = m_objects.begin(); it != m_objects.end(); ++it)
        if (it->contains(kActive) && path(it->value(kActive), "Connection") == id) return it.key().path();
    return {};
}

void Network::activatePath(const QString &id, const QString &object)
{
    call(kPath, kNm, QStringLiteral("ActivateConnection"),
         { QVariant::fromValue(QDBusObjectPath(id)), QVariant::fromValue(QDBusObjectPath(deviceFor(id))), QVariant::fromValue(QDBusObjectPath(object)) },
         [this](const QDBusMessage &r) { track(r, 0); });
}

void Network::activate(const QString &id)
{
    if (!m_busy.isEmpty() || !m_connections.contains(id)) return;
    const NmSettings s = m_connections.value(id);
    QString busy = id;
    for (const QVariant &n : m_state.networks) if (str(n.toMap(), "saved") == id) busy = str(n.toMap(), "key");
    begin(busy, str(s.value(kConn), "id"), s.contains(kEap));
    activatePath(id);
}

void Network::deactivate(const QString &id)
{
    const QString active = activeFor(id), device = deviceFor(id);
    // Wi-Fi i kabel: rozłączenie karty – samo zatrzymanie połączenia NetworkManager zaraz by cofnął (autołączenie)
    const bool viaDevice = device.size() > 1;
    if (active.isEmpty()) return;
    call(viaDevice ? device : kPath, viaDevice ? kDevice : kNm, viaDevice ? QStringLiteral("Disconnect") : QStringLiteral("DeactivateConnection"),
         viaDevice ? QVariantList() : QVariantList{ QVariant::fromValue(QDBusObjectPath(active)) }, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) emit finished(false, tl("Nie udało się rozłączyć: %1").arg(r.errorMessage()));
    });
}

void Network::forget(const QString &id)
{
    const QString name = str(m_connections.value(id).value(kConn), "id");
    call(id, kConnection, QStringLiteral("Delete"), {}, [this, name](const QDBusMessage &r) {
        const bool ok = r.type() != QDBusMessage::ErrorMessage;
        emit finished(ok, ok ? tl("Usunięto „%1”.").arg(name) : tl("Nie udało się usunąć „%1”: %2").arg(name, r.errorMessage()));
    });
}

// Bez prawa do połączeń wspólnych (konto bez uprawnień administratora) – połączenie tylko tego użytkownika, bez pytania o hasło
void Network::own(NmSettings *s) const
{
    const passwd *pw = getpwuid(getuid());
    if (m_private && pw) (*s)[kConn].insert(QStringLiteral("permissions"), QStringList{ QStringLiteral("user:%1:").arg(QString::fromLocal8Bit(pw->pw_name)) });
}

QString Network::connectWifi(const QVariantMap &form)
{
    if (!m_busy.isEmpty()) return tl("Trwa łączenie z inną siecią.");
    if (!wifiAvailable()) return tl("Brak karty Wi-Fi.");
    QVariantMap f = form, net;
    const QString key = str(form, "key");
    for (const QVariant &n : m_state.networks) if (!key.isEmpty() && str(n.toMap(), "key") == key) net = n.toMap();
    if (!key.isEmpty()) {
        if (net.isEmpty()) return tl("Sieci nie ma już w zasięgu.");
        f.insert(QStringLiteral("rawSsid"), QByteArray::fromHex(key.section(QLatin1Char(':'), 0, 0).toLatin1()));
        f.insert(QStringLiteral("ssid"), net.value(QStringLiteral("ssid")));
        f.insert(QStringLiteral("security"), net.value(QStringLiteral("security")));
    }
    NmSettings s;
    if (const QString error = wifiSettings(f, &s); !error.isEmpty()) return error;
    const QString name = str(f, "ssid"), saved = str(net, "saved");
    begin(key.isEmpty() ? QStringLiteral("hidden") : key, name, s.contains(kEap));
    if (!saved.isEmpty()) {                 // nowe hasło do zapisanej sieci – adresy i reszta ustawień zostają
        NmSettings old = m_connections.value(saved);
        old.remove(kEap); old.remove(kWifiSec);
        for (const QString &part : { kEap, kWifiSec }) if (s.contains(part)) old.insert(part, s.value(part));
        call(saved, kConnection, QStringLiteral("Update"), { QVariant::fromValue(old) }, [this, saved](const QDBusMessage &r) {
            if (m_busy.isEmpty()) return;
            if (r.type() == QDBusMessage::ErrorMessage) track(r, 0); else activatePath(saved);
        });
        return {};
    }
    own(&s);
    call(kPath, kNm, QStringLiteral("AddAndActivateConnection"),
         { QVariant::fromValue(s), QVariant::fromValue(QDBusObjectPath(m_state.wifiDevice)), QVariant::fromValue(QDBusObjectPath(QStringLiteral("/"))) }, [this](const QDBusMessage &r) {
        const QString created = r.arguments().value(0).value<QDBusObjectPath>().path();
        if (m_busy.isEmpty()) {             // przerwane, zanim przyszła odpowiedź
            if (r.type() != QDBusMessage::ErrorMessage) call(created, kConnection, QStringLiteral("Delete"), {});
            return;
        }
        if (r.type() != QDBusMessage::ErrorMessage) m_created = created;
        track(r, 1);
    });
    return {};
}

// ---------- ustawienia Wi-Fi ----------

// Certyfikat idzie do NetworkManagera w całości, nie jako ścieżka: plik można potem usunąć, a usługa nie musi czytać katalogu domowego
QByteArray Network::derCertificate(const QByteArray &file, QString *error)
{
    static const QRegularExpression pem(QStringLiteral("-----BEGIN (?:TRUSTED )?CERTIFICATE-----([A-Za-z0-9+/=\\s]+)-----END"));
    auto it = pem.globalMatch(QString::fromLatin1(file));
    if (it.hasNext()) {
        const QByteArray der = QByteArray::fromBase64(it.next().captured(1).toLatin1());
        if (it.hasNext()) { *error = tl("Plik zawiera kilka certyfikatów. Wskaż plik z jednym – głównym certyfikatem urzędu (CA)."); return {}; }
        if (der.startsWith('\x30')) return der;
    } else if (file.startsWith('\x30')) return file;
    *error = tl("To nie jest plik certyfikatu.");
    return {};
}

static QByteArray readFile(const QString &name, QString *error)
{
    QFile f(name);
    if (!f.open(QIODevice::ReadOnly)) { *error = tl("Nie można odczytać pliku: %1").arg(f.errorString()); return {}; }
    return f.read(1 << 20);
}

QString Network::wifiSettings(const QVariantMap &form, NmSettings *out)
{
    const QString ssid = str(form, "ssid"), sec = str(form, "security"), password = str(form, "password");
    const QByteArray raw = form.contains(QStringLiteral("rawSsid")) ? form.value(QStringLiteral("rawSsid")).toByteArray() : ssid.toUtf8();
    if (raw.isEmpty()) return tl("Wpisz nazwę sieci.");
    if (raw.size() > 32) return tl("Nazwa sieci jest za długa.");
    NmSettings s;
    s[kConn] = { { "id", ssid }, { "type", kWifi }, { "uuid", QUuid::createUuid().toString(QUuid::WithoutBraces) } };
    s[kWifi] = { { "ssid", raw }, { "mode", QStringLiteral("infrastructure") } };
    if (flag(form, "hidden")) s[kWifi].insert(QStringLiteral("hidden"), true);
    s[kIp4] = { { "method", QStringLiteral("auto") } };
    s[kIp6] = { { "method", QStringLiteral("auto") } };
    if (sec == QLatin1String("psk")) {
        static const QRegularExpression hex(QStringLiteral("^[0-9A-Fa-f]{64}$"));
        const qsizetype n = password.toUtf8().size();
        if ((n < 8 || n > 63) && !hex.match(password).hasMatch()) return tl("Hasło ma od 8 do 63 znaków.");
        s[kWifiSec] = { { "key-mgmt", QStringLiteral("wpa-psk") }, { "psk", password } };
    } else if (sec == QLatin1String("sae")) {
        if (password.isEmpty()) return tl("Wpisz hasło.");
        s[kWifiSec] = { { "key-mgmt", QStringLiteral("sae") }, { "psk", password } };
    } else if (sec == QLatin1String("owe")) {
        s[kWifiSec] = { { "key-mgmt", QStringLiteral("owe") } };
    } else if (sec == QLatin1String("wep")) {
        if (password.isEmpty()) return tl("Wpisz hasło.");
        s[kWifiSec] = { { "key-mgmt", QStringLiteral("none") }, { "wep-key0", password } };
    } else if (sec == QLatin1String("eap")) {
        const QVariantMap e = form.value(QStringLiteral("eap")).toMap();
        const QString method = str(e, "method"), identity = str(e, "identity").trimmed(), check = str(e, "check");
        QVariantMap x { { "eap", QStringList{ method } }, { "identity", identity } };
        if (identity.isEmpty()) return tl("Wpisz nazwę użytkownika.");
        QString error;
        if (method == QLatin1String("tls")) {
            if (str(e, "cert").isEmpty()) return tl("Wskaż plik swojego certyfikatu (.p12).");
            const QByteArray p12 = readFile(str(e, "cert"), &error);
            if (!error.isEmpty()) return error;
            if (!p12.startsWith('\x30')) return tl("Certyfikat użytkownika musi być plikiem PKCS#12 (.p12 albo .pfx).");
            x.insert(QStringLiteral("client-cert"), p12);       // PKCS#12: certyfikat i klucz to ten sam plik
            x.insert(QStringLiteral("private-key"), p12);
            x.insert(QStringLiteral("private-key-password"), password);
        } else {
            if (password.isEmpty()) return tl("Wpisz hasło.");
            x.insert(QStringLiteral("password"), password);
            x.insert(QStringLiteral("phase2-auth"), method == QLatin1String("ttls") ? str(e, "inner") : QStringLiteral("mschapv2"));
            if (const QString a = str(e, "anonymous").trimmed(); !a.isEmpty()) x.insert(QStringLiteral("anonymous-identity"), a);
        }
        const QString domain = str(e, "domain").trimmed();
        if (check == QLatin1String("system")) {
            // sam urząd nie wystarcza: publiczny certyfikat może mieć każdy, także fałszywy punkt dostępu
            if (domain.isEmpty()) return tl("Wpisz domenę serwera logowania – podaje ją administrator sieci.");
            x.insert(QStringLiteral("system-ca-certs"), true);
        } else if (check == QLatin1String("file")) {
            if (str(e, "ca").isEmpty()) return tl("Wskaż plik certyfikatu urzędu (CA).");
            const QByteArray file = readFile(str(e, "ca"), &error);
            const QByteArray der = error.isEmpty() ? derCertificate(file, &error) : QByteArray();
            if (!error.isEmpty()) return error;
            x.insert(QStringLiteral("ca-cert"), der);
        }
        if (check != QLatin1String("none") && !domain.isEmpty()) x.insert(QStringLiteral("domain-suffix-match"), domain);
        s[kWifiSec] = { { "key-mgmt", QStringLiteral("wpa-eap") } };
        s[kEap] = x;
    }
    *out = s;
    return {};
}

// ---------- adresy IP ----------

// QHostAddress przyjmuje też skróty („192.168.1” = 192.168.0.1) – tu to zawsze pomyłka
static bool parseAddress(const QString &text, bool v6, QHostAddress *address)
{
    return address->setAddress(text) && address->protocol() == (v6 ? QAbstractSocket::IPv6Protocol : QAbstractSocket::IPv4Protocol)
        && (v6 || text.count(QLatin1Char('.')) == 3);
}

static bool parseCidr(const QString &text, bool v6, QHostAddress *address, uint *prefix)
{
    const QString mask = text.section(QLatin1Char('/'), 1);
    if (mask.isEmpty() || !parseAddress(text.section(QLatin1Char('/'), 0, 0), v6, address)) return false;
    bool ok = false;
    *prefix = mask.toUInt(&ok);
    if (!ok && !v6) {                       // maska w zapisie 255.255.255.0
        const QHostAddress m(mask);
        const quint32 bits = m.toIPv4Address(&ok);
        *prefix = uint(qPopulationCount(bits));
        ok = ok && bits == (*prefix ? ~quint32(0) << (32 - *prefix) : 0);
    }
    return ok && *prefix <= (v6 ? 128u : 32u);
}

static QStringList split(const QString &text)
{
    static const QRegularExpression separators(QStringLiteral("[,;\\s]+"));
    return text.split(separators, Qt::SkipEmptyParts);
}

static QString canonical(const QHostAddress &a) { return a.toString(); }

static QVariantMap readIp(const QVariantMap &ip, bool v6)
{
    QStringList addresses, dns;
    for (const QVariantMap &a : cast<MapList>(ip.value(QStringLiteral("address-data"))))
        addresses << str(a, "address") + QLatin1Char('/') + QString::number(num(a, "prefix"));
    dns = ip.value(QStringLiteral("dns-data")).toStringList();
    if (dns.isEmpty() && !v6)
        for (uint n : cast<QList<uint>>(ip.value(QStringLiteral("dns")))) dns << QHostAddress(qFromBigEndian(n)).toString();
    if (dns.isEmpty() && v6)
        for (const QByteArray &b : cast<QList<QByteArray>>(ip.value(QStringLiteral("dns"))))
            if (b.size() == 16) dns << QHostAddress(reinterpret_cast<const quint8 *>(b.constData())).toString();
    const QString method = str(ip, "method");
    return { { "method", method.isEmpty() ? QStringLiteral("auto") : method }, { "addresses", addresses.join(QLatin1String(", ")) },
             { "gateway", str(ip, "gateway") }, { "dns", dns.join(QLatin1String(", ")) } };
}

static void setDns(QVariantMap *ip, const QList<QHostAddress> &servers, bool v6)
{
    // starszy zapis „dns” rozumie każda wersja NetworkManagera
    ip->remove(QStringLiteral("dns-data"));
    ip->remove(QStringLiteral("dns"));
    if (servers.isEmpty()) return;
    QList<uint> four; QList<QByteArray> six;
    for (const QHostAddress &a : servers) {
        if (!v6) { four << qToBigEndian(a.toIPv4Address()); continue; }
        const Q_IPV6ADDR b = a.toIPv6Address();
        six << QByteArray(reinterpret_cast<const char *>(b.c), 16);
    }
    ip->insert(QStringLiteral("dns"), v6 ? QVariant::fromValue(six) : QVariant::fromValue(four));
}

static QString applyIp(const QVariantMap &form, QVariantMap *ip, bool v6)
{
    if (form.isEmpty() || form == readIp(*ip, v6)) return {};       // niezmienione zostaje co do bajta (trasy, DNS przez TLS…)
    const QString name = v6 ? QStringLiteral("IPv6") : QStringLiteral("IPv4"), method = str(form, "method");
    QVariantMap n = *ip;
    n.insert(QStringLiteral("method"), method);
    // stare odpowiedniki address-data i route-data
    n.remove(QStringLiteral("addresses")); n.remove(QStringLiteral("routes"));
    n.remove(QStringLiteral("address-data")); n.remove(QStringLiteral("gateway"));
    if (method == QLatin1String("manual")) {
        MapList list;
        for (const QString &t : split(str(form, "addresses"))) {
            QHostAddress a; uint prefix = 0;
            if (!parseCidr(t, v6, &a, &prefix)) return tl("%1: „%2” to nie adres z długością maski, np. %3.").arg(name, t, v6 ? QStringLiteral("fd00::5/64") : QStringLiteral("192.168.1.5/24"));
            list << QVariantMap{ { "address", canonical(a) }, { "prefix", prefix } };
        }
        if (list.isEmpty()) return tl("%1: wpisz adres.").arg(name);
        n.insert(QStringLiteral("address-data"), QVariant::fromValue(list));
        if (const QString g = str(form, "gateway").trimmed(); !g.isEmpty()) {
            QHostAddress a;
            if (!parseAddress(g, v6, &a)) return tl("%1: „%2” to nie adres bramy.").arg(name, g);
            n.insert(QStringLiteral("gateway"), canonical(a));
        }
    }
    if (str(form, "dns") != str(readIp(*ip, v6), "dns")) {
        QList<QHostAddress> servers;
        for (const QString &t : split(str(form, "dns"))) {
            QHostAddress a;
            if (!parseAddress(t, v6, &a)) return tl("%1: „%2” to nie adres serwera DNS.").arg(name, t);
            servers << a;
        }
        setDns(&n, servers, v6);
    }
    if (method == QLatin1String("disabled") || method == QLatin1String("ignore")) setDns(&n, {}, v6);
    n.insert(QStringLiteral("ignore-auto-dns"), method == QLatin1String("auto") && !str(form, "dns").trimmed().isEmpty());      // własne DNS zamiast tych z sieci
    *ip = n;
    return {};
}

static bool vpnPassword(const NmSettings &s)
{
    const StringMap data = cast<StringMap>(s.value(kVpn).value(QStringLiteral("data")));
    return s.contains(kVpn) && (!str(s.value(kVpn), "service-type").endsWith(QLatin1String(".openvpn")) || data.value(QStringLiteral("connection-type")).contains(QLatin1String("password")));
}

static QString vpnUserKey(const NmSettings &s)
{
    const StringMap data = cast<StringMap>(s.value(kVpn).value(QStringLiteral("data")));
    return data.contains(QStringLiteral("user")) ? QStringLiteral("user") : QStringLiteral("username");
}

QVariantMap Network::readForm(const NmSettings &s)
{
    const QVariantMap c = s.value(kConn);
    const StringMap data = cast<StringMap>(s.value(kVpn).value(QStringLiteral("data")));
    return { { "name", str(c, "id") }, { "type", str(c, "type") }, { "autoconnect", c.value(QStringLiteral("autoconnect"), true).toBool() },
             { "ipv4", readIp(s.value(kIp4), false) }, { "ipv6", readIp(s.value(kIp6), true) },
             { "everything", !flag(s.value(kIp4), "never-default") },
             { "login", vpnPassword(s) }, { "user", s.contains(kVpn) ? data.value(vpnUserKey(s)) : QString() } };
}

QString Network::applyForm(const QVariantMap &form, NmSettings *out)
{
    NmSettings s = *out;
    if (form.contains(QStringLiteral("autoconnect"))) s[kConn].insert(QStringLiteral("autoconnect"), flag(form, "autoconnect"));
    if (const QString e = applyIp(form.value(QStringLiteral("ipv4")).toMap(), &s[kIp4], false); !e.isEmpty()) return e;
    if (const QString e = applyIp(form.value(QStringLiteral("ipv6")).toMap(), &s[kIp6], true); !e.isEmpty()) return e;
    if (s.contains(kVpn) && form.contains(QStringLiteral("everything")))          // wyłączone: przez VPN tylko adresy sieci firmowej
        for (const QString &ip : { kIp4, kIp6 }) s[ip].insert(QStringLiteral("never-default"), !flag(form, "everything"));
    if (vpnPassword(s) && form.contains(QStringLiteral("user"))) {
        StringMap data = cast<StringMap>(s[kVpn].value(QStringLiteral("data")));
        data.insert(vpnUserKey(s), str(form, "user").trimmed());
        if (const QString p = str(form, "password"); !p.isEmpty()) {
            data.insert(QStringLiteral("password-flags"), QStringLiteral("0"));         // zapisane w NetworkManagerze, nie w agencie haseł
            s[kVpn].insert(QStringLiteral("secrets"), QVariant::fromValue(StringMap{ { QStringLiteral("password"), p } }));
        }
        s[kVpn].insert(QStringLiteral("data"), QVariant::fromValue(data));
    }
    *out = s;
    return {};
}

QVariantMap Network::details(const QString &id) const
{
    if (!m_connections.contains(id)) return {};
    QVariantMap f = readForm(m_connections.value(id));
    const QVariantMap active = m_objects.value(QDBusObjectPath(activeFor(id))).value(kActive);
    QStringList ip, gateway, dns;
    for (const char *v : { "Ip4Config", "Ip6Config" }) {
        const QVariantMap c = m_objects.value(QDBusObjectPath(path(active, v))).value(kNm + (QLatin1String(v) == QLatin1String("Ip4Config") ? QStringLiteral(".IP4Config") : QStringLiteral(".IP6Config")));
        for (const QVariantMap &a : cast<MapList>(c.value(QStringLiteral("AddressData"))))
            if (!str(a, "address").startsWith(QLatin1String("fe80:"))) ip << str(a, "address");
        if (const QString g = str(c, "Gateway"); !g.isEmpty()) gateway << g;
        for (const QVariantMap &n : cast<MapList>(c.value(QStringLiteral("NameserverData")))) dns << str(n, "address");
        if (QLatin1String(v) == QLatin1String("Ip6Config") && !c.contains(QStringLiteral("NameserverData")))
            for (const QByteArray &b : cast<QList<QByteArray>>(c.value(QStringLiteral("Nameservers"))))
                if (b.size() == 16) dns << QHostAddress(reinterpret_cast<const quint8 *>(b.constData())).toString();
    }
    const auto devices = cast<QList<QDBusObjectPath>>(active.value(QStringLiteral("Devices")));
    f.insert(QStringLiteral("active"), num(active, "State") == 2);
    f.insert(QStringLiteral("ip"), ip.join(QLatin1String(", ")));
    f.insert(QStringLiteral("gateway"), gateway.join(QLatin1String(", ")));
    f.insert(QStringLiteral("dns"), dns.join(QLatin1String(", ")));
    f.insert(QStringLiteral("mac"), devices.isEmpty() || f.value(QStringLiteral("type")) == kWg ? QString() : str(m_objects.value(devices.first()).value(kDevice), "HwAddress"));
    return f;
}

QString Network::save(const QString &id, const QVariantMap &form)
{
    if (!m_connections.contains(id)) return tl("Tego połączenia już nie ma.");
    NmSettings s = m_connections.value(id);
    if (const QString error = applyForm(form, &s); !error.isEmpty()) return error;
    const QString name = str(s.value(kConn), "id"), active = activeFor(id);
    const bool plugin = s.contains(kVpn), connect = flag(form, "connect");
    const auto devices = cast<QList<QDBusObjectPath>>(m_objects.value(QDBusObjectPath(active)).value(kActive).value(QStringLiteral("Devices")));
    call(id, kConnection, QStringLiteral("Update"), { QVariant::fromValue(s) }, [this, name, id, plugin, connect, devices](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) { emit finished(false, tl("Nie udało się zapisać „%1”: %2").arg(name, r.errorMessage())); return; }
        if (connect && devices.isEmpty() && m_busy.isEmpty()) { activate(id); return; }
        if (devices.isEmpty() || plugin) { emit finished(true, tl("Zapisano „%1”.").arg(name)); return; }
        // działające połączenie dostaje nowe adresy bez rozłączania; gdy się nie da – łączy się od nowa
        call(devices.first().path(), kDevice, QStringLiteral("Reapply"), { QVariant::fromValue(NmSettings()), QVariant::fromValue(qulonglong(0)), uint(0) }, [this, name, id](const QDBusMessage &r) {
            if (r.type() != QDBusMessage::ErrorMessage) emit finished(true, tl("Zapisano „%1”.").arg(name));
            else if (m_busy.isEmpty()) activate(id);
        });
    });
    return {};
}

// ---------- VPN ----------

// Plik wg-quick → połączenie NetworkManagera. ignored: polecenia i opcje, których NetworkManager nie wykonuje
QString Network::wireguard(const QString &text, const QString &name, NmSettings *out, QStringList *ignored)
{
    const auto key = [](const QString &v) { return v.size() == 44 && QByteArray::fromBase64Encoding(v.toLatin1(), QByteArray::AbortOnBase64DecodingErrors).decoded.size() == 32; };
    const auto unsignedValue = [](const QString &v, uint max, uint *n) { bool ok; *n = v.toUInt(&ok); return ok && *n <= max; };
    QVariantMap wg, ip[2], peer;
    MapList peers, addresses[2];
    QList<QHostAddress> dns[2];
    QStringList search;
    bool everything = false;
    QString section;
    const auto flush = [&]() -> QString {
        if (section != QLatin1String("peer")) return {};
        if (!peer.contains(QStringLiteral("public-key"))) return tl("Sekcja [Peer] bez klucza PublicKey.");
        peers << peer; peer.clear();
        return {};
    };
    int line = 0;
    for (QString l : text.split(QLatin1Char('\n'))) {
        ++line;
        l = l.section(QLatin1Char('#'), 0, 0).trimmed();
        if (l.isEmpty()) continue;
        if (l.startsWith(QLatin1Char('['))) {
            if (const QString e = flush(); !e.isEmpty()) return e;
            section = l.mid(1, l.size() - 2).toLower();
            continue;
        }
        const QString k = l.section(QLatin1Char('='), 0, 0).trimmed().toLower(), v = l.section(QLatin1Char('='), 1).trimmed();
        const QString bad = tl("Błąd w wierszu %1: %2").arg(line).arg(l.section(QLatin1Char('='), 0, 0).trimmed());
        uint n = 0;
        if (section == QLatin1String("interface")) {
            if (k == QLatin1String("privatekey")) { if (!key(v)) return bad; wg.insert(QStringLiteral("private-key"), v); }
            else if (k == QLatin1String("listenport")) { if (!unsignedValue(v, 65535, &n)) return bad; wg.insert(QStringLiteral("listen-port"), n); }
            else if (k == QLatin1String("mtu")) { if (!unsignedValue(v, 65535, &n)) return bad; wg.insert(QStringLiteral("mtu"), n); }
            else if (k == QLatin1String("address"))
                for (QString a : split(v)) {
                    const bool v6 = a.contains(QLatin1Char(':'));
                    if (!a.contains(QLatin1Char('/'))) a += v6 ? QStringLiteral("/128") : QStringLiteral("/32");
                    QHostAddress h;
                    if (!parseCidr(a, v6, &h, &n)) return bad;
                    addresses[v6] << QVariantMap{ { "address", canonical(h) }, { "prefix", n } };
                }
            else if (k == QLatin1String("dns"))
                for (const QString &d : split(v)) {
                    const QHostAddress h(d);
                    if (h.isNull()) search << d; else dns[h.protocol() == QAbstractSocket::IPv6Protocol] << h;
                }
            else if (k == QLatin1String("table") && v == QLatin1String("off")) wg.insert(QStringLiteral("peer-routes"), false);
            else if (k != QLatin1String("table") || v != QLatin1String("auto")) *ignored << l.section(QLatin1Char('='), 0, 0).trimmed();
        } else if (section == QLatin1String("peer")) {
            if (k == QLatin1String("publickey")) { if (!key(v)) return bad; peer.insert(QStringLiteral("public-key"), v); }
            else if (k == QLatin1String("presharedkey")) { if (!key(v)) return bad; peer.insert(QStringLiteral("preshared-key"), v); peer.insert(QStringLiteral("preshared-key-flags"), 0u); }      // bez flagi NetworkManager klucz odrzuca
            else if (k == QLatin1String("endpoint")) { if (!v.contains(QLatin1Char(':'))) return bad; peer.insert(QStringLiteral("endpoint"), v); }
            else if (k == QLatin1String("persistentkeepalive")) { if (v == QLatin1String("off")) continue; if (!unsignedValue(v, 65535, &n)) return bad; peer.insert(QStringLiteral("persistent-keepalive"), n); }
            else if (k == QLatin1String("allowedips")) {
                QStringList list = peer.value(QStringLiteral("allowed-ips")).toStringList();
                for (QString a : split(v)) {
                    const bool v6 = a.contains(QLatin1Char(':'));
                    if (!a.contains(QLatin1Char('/'))) a += v6 ? QStringLiteral("/128") : QStringLiteral("/32");
                    QHostAddress h;
                    if (!parseCidr(a, v6, &h, &n)) return bad;
                    everything |= n == 0;
                    list << canonical(h) + QLatin1Char('/') + QString::number(n);
                }
                peer.insert(QStringLiteral("allowed-ips"), list);
            } else *ignored << l.section(QLatin1Char('='), 0, 0).trimmed();
        } else return tl("To nie jest plik WireGuard.");
    }
    if (const QString e = flush(); !e.isEmpty()) return e;
    if (!wg.contains(QStringLiteral("private-key"))) return section.isEmpty() ? tl("To nie jest plik WireGuard.") : tl("Brak klucza PrivateKey.");
    if (peers.isEmpty()) return tl("Brak sekcji [Peer] z serwerem.");
    wg.insert(QStringLiteral("peers"), QVariant::fromValue(peers));
    for (int v6 : { 0, 1 }) {
        ip[v6].insert(QStringLiteral("method"), addresses[v6].isEmpty() ? QStringLiteral("disabled") : QStringLiteral("manual"));
        if (addresses[v6].isEmpty()) { if (!dns[v6].isEmpty()) *ignored << QStringLiteral("DNS (%1)").arg(v6 ? QStringLiteral("IPv6") : QStringLiteral("IPv4")); continue; }
        ip[v6].insert(QStringLiteral("address-data"), QVariant::fromValue(addresses[v6]));
        setDns(&ip[v6], dns[v6], v6);
        // cały ruch przez tunel: zapytania DNS też, inaczej wyciekają do zwykłej sieci (jak w wg-quick)
        if (!dns[v6].isEmpty()) ip[v6].insert(QStringLiteral("dns-search"), search + (everything ? QStringList{ QStringLiteral("~") } : QStringList()));
        if (!dns[v6].isEmpty() && everything) ip[v6].insert(QStringLiteral("dns-priority"), -50);
    }
    // nazwa interfejsu: do 15 znaków, bez spacji i ukośników
    static const QRegularExpression notAllowed(QStringLiteral("[^A-Za-z0-9_.-]"));
    QString iface = QString(name).remove(notAllowed).left(15);
    if (iface.isEmpty() || iface == QLatin1String(".") || iface == QLatin1String("..")) iface = QStringLiteral("wg-kafel");
    NmSettings s;
    s[kConn] = { { "id", name }, { "type", kWg }, { "uuid", QUuid::createUuid().toString(QUuid::WithoutBraces) }, { "interface-name", iface }, { "autoconnect", false } };
    s[kWg] = wg; s[kIp4] = ip[0]; s[kIp6] = ip[1];
    *out = s;
    ignored->removeDuplicates();
    return {};
}

void Network::add(NmSettings s, const QString &success)
{
    own(&s);
    call(kSettingsPath, kSettings, QStringLiteral("AddConnection"), { QVariant::fromValue(s) }, [this, success](const QDBusMessage &r) {
        const bool ok = r.type() != QDBusMessage::ErrorMessage;
        emit finished(ok, ok ? success : tl("Nie udało się dodać VPN: %1").arg(r.errorMessage()));
    });
}

QString Network::importVpn(const QString &file)
{
    const QFileInfo info(file);
    const QString name = info.completeBaseName();
    for (const QVariant &v : m_state.vpns)
        if (str(v.toMap(), "name") == name) return tl("VPN „%1” już jest. Usuń go albo zmień nazwę pliku.").arg(name);
    if (info.suffix().toLower() == QLatin1String("ovpn")) {
        if (!QFile::exists(QStringLiteral("/usr/lib/NetworkManager/VPN/nm-openvpn-service.name")) && !QFile::exists(QStringLiteral("/etc/NetworkManager/VPN/nm-openvpn-service.name")))
            return tl("Brak obsługi OpenVPN w systemie. Instalacja: %1").arg(Distro::installCommand({ QStringLiteral("nm-openvpn") }));
        // plik .ovpn umie przetłumaczyć tylko wtyczka NetworkManagera, a dostęp do niej daje nmcli
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) { p->deleteLater(); emit finished(false, tl("Do dodania OpenVPN potrzebny jest program nmcli.")); } });
        connect(p, &QProcess::finished, this, [this, p, name](int code) {
            const QString out = QString::fromUtf8(p->readAll()).trimmed();
            p->deleteLater();
            emit finished(code == 0, code == 0 ? tl("Dodano VPN „%1”.").arg(name) : tl("Nie udało się dodać VPN: %1").arg(out.section(QLatin1Char('\n'), -1)));
            m_timer.start();
        });
        p->start(QStringLiteral("nmcli"), { QStringLiteral("connection"), QStringLiteral("import"), QStringLiteral("type"), QStringLiteral("openvpn"), QStringLiteral("file"), file });
        return {};
    }
    QString error;
    const QByteArray data = readFile(file, &error);
    if (!error.isEmpty()) return error;
    NmSettings s; QStringList ignored;
    if (error = wireguard(QString::fromUtf8(data), name, &s, &ignored); !error.isEmpty()) return error;
    add(s, ignored.isEmpty() ? tl("Dodano VPN „%1”.").arg(name) : tl("Dodano VPN „%1”. Pominięte ustawienia z pliku: %2.").arg(name, ignored.join(QLatin1String(", "))));
    return {};
}
