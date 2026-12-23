#include "bluetooth.h"
#include "translator.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>

#include <algorithm>
#include <climits>
#include <fcntl.h>
#include <unistd.h>

static const QString kBluez = QStringLiteral("org.bluez");
static const QString kAdapter = QStringLiteral("org.bluez.Adapter1");
static const QString kDevice = QStringLiteral("org.bluez.Device1");
static const QString kBattery = QStringLiteral("org.bluez.Battery1");
static const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");
static const QString kManager = QStringLiteral("org.freedesktop.DBus.ObjectManager");
static const QString kAgentPath = QStringLiteral("/org/kafel/BluetoothAgent");

static QString str(const QVariantMap &m, const char *k) { return m.value(QLatin1String(k)).toString(); }
static bool flag(const QVariantMap &m, const char *k) { return m.value(QLatin1String(k)).toBool(); }

static void watchOwner(QObject *receiver)
{
    QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
                                         QStringLiteral("NameOwnerChanged"), { kBluez }, QString(), receiver, SLOT(onOwnerChanged(QString, QString, QString)));
}

// ---------- Ustawienia ----------

Bluetooth::Bluetooth(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<BluezInterfaces>();
    qDBusRegisterMetaType<BluezObjects>();
    m_timer.setSingleShot(true);
    m_timer.setInterval(200);
    connect(&m_timer, &QTimer::timeout, this, &Bluetooth::refresh);
    m_scanEnd.setSingleShot(true);
    m_scanEnd.setInterval(30000);
    connect(&m_scanEnd, &QTimer::timeout, this, &Bluetooth::stopScan);
}

void Bluetooth::start()
{
    if (m_started) { refresh(); return; }
    m_started = true;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) { m_known = true; emit changed(); return; }
    bus.connect(kBluez, QStringLiteral("/"), kManager, QStringLiteral("InterfacesAdded"), this, SLOT(onSignal(QDBusMessage)));
    bus.connect(kBluez, QStringLiteral("/"), kManager, QStringLiteral("InterfacesRemoved"), this, SLOT(onSignal(QDBusMessage)));
    bus.connect(kBluez, QString(), kProperties, QStringLiteral("PropertiesChanged"), this, SLOT(onSignal(QDBusMessage)));
    watchOwner(this);
    refresh();
}

void Bluetooth::onOwnerChanged(const QString &, const QString &, const QString &newOwner)
{
    m_scanning = false;
    if (newOwner.isEmpty()) { m_state = {}; emit changed(); }
    else m_timer.start();
}

// w trakcie szukania sygnały (siła sygnału) lecą bez przerwy – odczyt najwyżej co 200 ms, bez odkładania w nieskończoność
void Bluetooth::onSignal(const QDBusMessage &) { if (!m_timer.isActive()) m_timer.start(); }

void Bluetooth::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kBluez, path, iface, method);
    m.setArguments(args);
    m.setAutoStartService(!m_known);    // usługę uruchamia najwyżej pierwszy odczyt – zatrzymanej później nie wskrzeszamy
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, INT_MAX), this);    // parowanie czeka na użytkownika
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] { w->deleteLater(); if (done) done(w->reply()); });
}

void Bluetooth::setProperty(const QString &path, const QString &iface, const QString &name, const QVariant &value, Done done)
{
    call(path, kProperties, QStringLiteral("Set"), { iface, name, QVariant::fromValue(QDBusVariant(value)) }, std::move(done));
}

void Bluetooth::refresh()
{
    call(QStringLiteral("/"), kManager, QStringLiteral("GetManagedObjects"), {}, [this](const QDBusMessage &r) {
        m_known = true;
        m_state = r.type() == QDBusMessage::ErrorMessage ? State() : parse(qdbus_cast<BluezObjects>(r.arguments().value(0)));
        if (!m_state.powered) m_scanning = false;
        emit changed();
    });
}

Bluetooth::State Bluetooth::parse(const BluezObjects &objects)
{
    State s;
    for (auto it = objects.begin(); it != objects.end(); ++it) {        // pierwszy włączony adapter, inaczej pierwszy
        if (!it->contains(kAdapter)) continue;
        const QVariantMap a = it->value(kAdapter);
        if (!s.adapter.isEmpty() && (s.powered || !flag(a, "Powered"))) continue;
        s.adapter = it.key().path();
        s.name = str(a, "Alias");
        s.powered = flag(a, "Powered");
        s.blocked = str(a, "PowerState") == QLatin1String("off-blocked");
        s.discoverable = flag(a, "Discoverable");
    }
    struct Row { int order; QString name; QVariantMap map; };
    QList<Row> rows;
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        if (!it->contains(kDevice) || !it.key().path().startsWith(s.adapter + QLatin1Char('/'))) continue;
        const QVariantMap d = it->value(kDevice);
        const bool paired = flag(d, "Paired"), connected = flag(d, "Connected");
        // bez nazwy: BlueZ wpisuje w Alias adres; takich są dziesiątki (nadajniki, cudze telefony) i nie ma czego wybrać
        if (!paired && !connected && str(d, "Name").isEmpty()) continue;
        const int battery = it->contains(kBattery) ? it->value(kBattery).value(QStringLiteral("Percentage")).toInt() : -1;
        const QString type = str(d, "Icon");
        const QString icon = type.startsWith(QLatin1String("audio")) ? QStringLiteral("sound") : type == QLatin1String("input-keyboard") ? QStringLiteral("keyboard")
            : type == QLatin1String("input-mouse") ? QStringLiteral("mouse") : type == QLatin1String("phone") ? QStringLiteral("tablet")
            : type == QLatin1String("computer") ? QStringLiteral("display") : QStringLiteral("bluetooth");
        const QString detail = connected ? (battery >= 0 ? tl("Połączone, bateria %1%").arg(battery) : tl("Połączone")) : paired ? tl("Sparowane") : tl("Dostępne");
        const QString name = str(d, "Alias");
        rows << Row{ connected ? 0 : paired ? 1 : 2, name,
                     { { "id", it.key().path() }, { "name", name }, { "icon", icon }, { "paired", paired }, { "connected", connected },
                       { "battery", battery }, { "detail", detail } } };
    }
    // nowe w stałej kolejności (nazwa) – sortowanie po sile sygnału przestawiałoby wiersze pod kursorem
    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        return a.order != b.order ? a.order < b.order : a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    for (const Row &r : rows) s.devices << r.map;
    return s;
}

QString Bluetooth::errorText(const QString &name, const QString &message)
{
    const QString e = name.section(QLatin1Char('.'), -1);
    if (e == QLatin1String("AuthenticationCanceled")) return tl("Parowanie anulowane.");
    if (e == QLatin1String("AuthenticationRejected")) return tl("Parowanie odrzucone.");
    if (e == QLatin1String("AuthenticationFailed")) return tl("Kod się nie zgadza albo parowanie zostało odrzucone.");
    if (e == QLatin1String("AuthenticationTimeout")) return tl("Urządzenie nie odpowiedziało na czas. Sprawdź, czy jest w trybie parowania.");
    if (e == QLatin1String("ConnectionAttemptFailed") || message.contains(QLatin1String("page-timeout")) || message.contains(QLatin1String("Host is down")))
        return tl("Urządzenie nie odpowiada. Sprawdź, czy jest włączone i w pobliżu.");
    if (e == QLatin1String("InProgress")) return tl("Poprzednia operacja jeszcze trwa.");
    if (e == QLatin1String("NotReady")) return tl("Bluetooth jest wyłączony.");
    if (message.contains(QLatin1String("profile-unavailable")) || e == QLatin1String("NotAvailable"))
        return tl("Urządzenie nie udostępnia usługi, z której ten komputer umie skorzystać.");
    return message;
}

void Bluetooth::setPowered(bool on)
{
    if (!available()) return;
    const QString adapter = m_state.adapter;
    const auto apply = [this, adapter, on] {
        setProperty(adapter, kAdapter, QStringLiteral("Powered"), on, [this](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage)
                emit finished(false, m_state.blocked ? tl("Bluetooth jest zablokowany: tryb samolotowy albo przełącznik w komputerze.") : errorText(r.errorName(), r.errorMessage()));
            refresh();
        });
    };
    if (on && m_state.blocked) {
        // blokada programowa (rfkill): zdejmujemy ją dla wszystkich adapterów Bluetooth – struct rfkill_event
        const unsigned char ev[8] = { 0, 0, 0, 0, 2 /* RFKILL_TYPE_BLUETOOTH */, 3 /* RFKILL_OP_CHANGE_ALL */, 0, 0 };
        const int fd = ::open("/dev/rfkill", O_WRONLY | O_CLOEXEC);
        if (fd >= 0) {
            if (::write(fd, ev, sizeof ev) != ssize_t(sizeof ev)) qWarning("kafel: rfkill: nie udało się odblokować Bluetooth");
            ::close(fd);
        }
        QTimer::singleShot(700, this, apply);
    } else {
        apply();
    }
    m_state.powered = on;               // przełącznik reaguje od razu
    emit changed();
}

void Bluetooth::setDiscoverable(bool on)
{
    if (!powered()) return;
    m_state.discoverable = on;
    emit changed();
    setProperty(m_state.adapter, kAdapter, QStringLiteral("Discoverable"), on, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) emit finished(false, errorText(r.errorName(), r.errorMessage()));
        refresh();
    });
}

void Bluetooth::scan()
{
    if (!powered() || m_scanning) return;
    m_scanning = true;
    m_scanEnd.start();
    emit changed();
    call(m_state.adapter, kAdapter, QStringLiteral("StartDiscovery"), {}, [this](const QDBusMessage &r) {
        if (r.type() != QDBusMessage::ErrorMessage) return;
        m_scanning = false;
        emit changed();
        emit finished(false, errorText(r.errorName(), r.errorMessage()));
    });
}

void Bluetooth::stopScan()
{
    if (!m_scanning) return;
    m_scanning = false;
    m_scanEnd.stop();
    emit changed();
    call(m_state.adapter, kAdapter, QStringLiteral("StopDiscovery"), {});
}

QString Bluetooth::deviceName(const QString &device) const
{
    for (const QVariant &v : m_state.devices) if (v.toMap().value(QStringLiteral("id")) == device) return v.toMap().value(QStringLiteral("name")).toString();
    return {};
}

void Bluetooth::pair(const QString &device)
{
    const QString name = deviceName(device);
    if (m_busy || name.isEmpty()) return;
    stopScan();                         // szukanie zajmuje radio i potrafi zerwać parowanie
    m_busy = true;
    m_pairing = device;
    emit changed();
    call(device, kDevice, QStringLiteral("Pair"), {}, [this, device, name](const QDBusMessage &r) {
        m_pairing.clear();
        const bool failed = r.type() == QDBusMessage::ErrorMessage && !r.errorName().endsWith(QLatin1String(".AlreadyExists"));
        if (failed) {
            m_busy = false;
            refresh();
            emit finished(false, errorText(r.errorName(), r.errorMessage()));
            return;
        }
        emit changed();
        setProperty(device, kDevice, QStringLiteral("Trusted"), true);      // łączy się potem samo, bez pytania
        call(device, kDevice, QStringLiteral("Connect"), {}, [this, name](const QDBusMessage &c) {
            m_busy = false;
            refresh();
            // sparowane, ale bez usługi do połączenia (np. telefon) – to też sukces
            emit finished(true, c.type() == QDBusMessage::ErrorMessage ? tl("Sparowano z „%1”.").arg(name) : tl("Sparowano i połączono z „%1”.").arg(name));
        });
    });
}

void Bluetooth::cancelPairing()
{
    if (!m_pairing.isEmpty()) call(m_pairing, kDevice, QStringLiteral("CancelPairing"), {});
}

void Bluetooth::operation(const QString &device, const QString &method, const QString &success)
{
    if (m_busy) return;
    m_busy = true;
    emit changed();
    const bool remove = method == QLatin1String("RemoveDevice");
    call(remove ? m_state.adapter : device, remove ? kAdapter : kDevice, method, remove ? QVariantList{ QVariant::fromValue(QDBusObjectPath(device)) } : QVariantList(),
         [this, success](const QDBusMessage &r) {
        m_busy = false;
        refresh();
        const bool ok = r.type() != QDBusMessage::ErrorMessage;
        emit finished(ok, ok ? success : errorText(r.errorName(), r.errorMessage()));
    });
}

void Bluetooth::connectDevice(const QString &device) { stopScan(); operation(device, QStringLiteral("Connect"), tl("Połączono z „%1”.").arg(deviceName(device))); }
void Bluetooth::disconnectDevice(const QString &device) { operation(device, QStringLiteral("Disconnect"), tl("Rozłączono „%1”.").arg(deviceName(device))); }
void Bluetooth::remove(const QString &device) { operation(device, QStringLiteral("RemoveDevice"), tl("Usunięto „%1”.").arg(deviceName(device))); }

// ---------- agent sesji ----------

BluetoothAgent::BluetoothAgent(QObject *parent) : QObject(parent) {}

void BluetoothAgent::registerAgent()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || m_watching) return;
    m_watching = true;
    bus.registerObject(kAgentPath, new BluetoothAgentObject(this), QDBusConnection::ExportAllSlots);
    bus.connect(kBluez, QString(), kProperties, QStringLiteral("PropertiesChanged"), this, SLOT(onProperties(QDBusMessage)));
    watchOwner(this);
    m_owner = bus.interface()->serviceOwner(kBluez).value();
    if (!m_owner.isEmpty()) registerNow();      // bez BlueZ czekamy, aż się pojawi – sami go nie uruchamiamy
}

void BluetoothAgent::onOwnerChanged(const QString &, const QString &, const QString &newOwner)
{
    m_owner = newOwner;
    m_accepted.clear();
    m_waiting = false;
    clear();
    if (!m_owner.isEmpty()) registerNow();
}

void BluetoothAgent::registerNow()
{
    const auto manager = [this](const QString &method, const QVariantList &args, std::function<void()> next) {
        QDBusMessage m = QDBusMessage::createMethodCall(m_owner, QStringLiteral("/org/bluez"), QStringLiteral("org.bluez.AgentManager1"), method);
        m.setArguments(args);
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [w, next, method] {
            w->deleteLater();
            const QDBusMessage r = w->reply();
            if (r.type() == QDBusMessage::ErrorMessage && !r.errorName().endsWith(QLatin1String(".AlreadyExists")))
                qWarning("kafel: agent Bluetooth, %s: %s", qPrintable(method), qPrintable(r.errorMessage()));
            else next();
        });
    };
    const QVariant path = QVariant::fromValue(QDBusObjectPath(kAgentPath));
    manager(QStringLiteral("RegisterAgent"), { path, QStringLiteral("KeyboardDisplay") }, [manager, path] {
        manager(QStringLiteral("RequestDefaultAgent"), { path }, [] { qInfo("kafel: agent Bluetooth – własny"); });
    });
}

void BluetoothAgent::ask(const QString &kind, const QString &path, const QString &code, const QDBusMessage &request)
{
    if (m_waiting) answer(m_request.createErrorReply(QStringLiteral("org.bluez.Error.Canceled"), QStringLiteral("Replaced")));
    m_kind = kind; m_path = path; m_code = code; m_entered = -1;
    m_request = request;
    m_waiting = true;
    readName();
    emit changed();
}

void BluetoothAgent::show(const QString &path, const QString &code, int entered)
{
    const bool same = m_kind == QLatin1String("show") && m_path == path && m_code == code;
    if (!same && m_waiting) answer(m_request.createErrorReply(QStringLiteral("org.bluez.Error.Canceled"), QStringLiteral("Replaced")));
    m_kind = QStringLiteral("show"); m_path = path; m_code = code; m_entered = entered;
    if (!same) readName();
    emit changed();
}

void BluetoothAgent::readName()
{
    // do odczytu nazwy: adres ze ścieżki …/dev_00_11_22_33_44_55
    m_name = m_path.section(QStringLiteral("/dev_"), 1).replace(QLatin1Char('_'), QLatin1Char(':'));
    QDBusMessage m = QDBusMessage::createMethodCall(m_owner, m_path, kProperties, QStringLiteral("Get"));
    m << kDevice << QStringLiteral("Alias");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, path = m_path] {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        const QString n = r.arguments().value(0).value<QDBusVariant>().variant().toString();
        if (r.type() == QDBusMessage::ErrorMessage || path != m_path || n.isEmpty()) return;
        m_name = n;
        emit changed();
    });
}

bool BluetoothAgent::validCode(const QString &kind, const QString &text)
{
    if (kind == QLatin1String("pin")) return !text.isEmpty() && text.toUtf8().size() <= 16;
    if (kind != QLatin1String("passkey")) return true;
    return !text.isEmpty() && text.size() <= 6 && std::all_of(text.begin(), text.end(), [](QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); });
}

void BluetoothAgent::answer(const QDBusMessage &reply)
{
    m_waiting = false;
    QDBusConnection::systemBus().send(reply);
}

void BluetoothAgent::accept(const QString &text)
{
    if (!m_waiting || !validCode(m_kind, text)) return;
    if (m_kind == QLatin1String("pin")) answer(m_request.createReply(text));
    else if (m_kind == QLatin1String("passkey")) answer(m_request.createReply(QVariant::fromValue(text.toUInt())));
    else answer(m_request.createReply());
    // zgoda użytkownika obejmuje późniejsze połączenia – inaczej BlueZ pytałby osobno o każdą usługę
    if (m_kind == QLatin1String("service")) trust(m_path);
    else m_accepted.insert(m_path, m_name);
    clear();
}

void BluetoothAgent::reject()
{
    if (m_kind == QLatin1String("show")) {
        QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall(m_owner, m_path, kDevice, QStringLiteral("CancelPairing")));
    } else if (m_waiting) {
        const bool typing = m_kind == QLatin1String("pin") || m_kind == QLatin1String("passkey");
        answer(m_request.createErrorReply(typing ? QStringLiteral("org.bluez.Error.Canceled") : QStringLiteral("org.bluez.Error.Rejected"), QStringLiteral("Rejected by user")));
    }
    clear();
}

// bluetoothd: prośba nieaktualna (urządzenie przerwało, minął czas) – na nią się już nie odpowiada
void BluetoothAgent::cancel()
{
    m_waiting = false;
    m_accepted.clear();
    clear();
}

void BluetoothAgent::clear()
{
    if (m_kind.isEmpty()) return;
    m_kind.clear(); m_code.clear(); m_entered = -1;
    emit changed();
}

void BluetoothAgent::trust(const QString &path)
{
    QDBusMessage m = QDBusMessage::createMethodCall(m_owner, path, kProperties, QStringLiteral("Set"));
    m << kDevice << QStringLiteral("Trusted") << QVariant::fromValue(QDBusVariant(true));
    QDBusConnection::systemBus().asyncCall(m);
}

// koniec parowania nie ma osobnego sygnału: udane widać po Paired, przerwane po rozłączeniu
void BluetoothAgent::onProperties(const QDBusMessage &m)
{
    const QString path = m.path();
    const bool shown = path == m_path && m_kind == QLatin1String("show");
    if ((!shown && !m_accepted.contains(path)) || m.arguments().value(0).toString() != kDevice) return;
    const QVariantMap p = qdbus_cast<QVariantMap>(m.arguments().value(1));
    if (p.value(QStringLiteral("Paired")).toBool()) {
        const QString name = shown ? m_name : m_accepted.value(path);
        trust(path);
        m_accepted.remove(path);
        if (shown) clear();
        emit paired(name);
    } else if (shown && p.contains(QStringLiteral("Connected")) && !p.value(QStringLiteral("Connected")).toBool()) {
        clear();
    }
}

// ---------- D-Bus ----------

bool BluetoothAgentObject::allowed(bool question)
{
    if (message().service() != m_agent->m_owner) {
        sendErrorReply(QDBusError::AccessDenied, QStringLiteral("Only bluetoothd may call this"));
        return false;
    }
    if (question && m_agent->m_locked) {        // nikt nie paruje się z zablokowanym komputerem
        sendErrorReply(QStringLiteral("org.bluez.Error.Rejected"), QStringLiteral("Screen is locked"));
        return false;
    }
    return true;
}

void BluetoothAgentObject::ask(const char *kind, const QDBusObjectPath &device, const QString &code)
{
    if (!allowed(true)) return;
    setDelayedReply(true);
    m_agent->ask(QLatin1String(kind), device.path(), code, message());
}

static QString sixDigits(uint n) { return QStringLiteral("%1").arg(n, 6, 10, QLatin1Char('0')); }

void BluetoothAgentObject::Release() { if (allowed(false)) m_agent->cancel(); }
void BluetoothAgentObject::Cancel() { if (allowed(false)) m_agent->cancel(); }
QString BluetoothAgentObject::RequestPinCode(const QDBusObjectPath &d) { ask("pin", d); return {}; }
uint BluetoothAgentObject::RequestPasskey(const QDBusObjectPath &d) { ask("passkey", d); return 0; }
void BluetoothAgentObject::RequestConfirmation(const QDBusObjectPath &d, uint passkey) { ask("confirm", d, sixDigits(passkey)); }
void BluetoothAgentObject::RequestAuthorization(const QDBusObjectPath &d) { ask("authorize", d); }
void BluetoothAgentObject::AuthorizeService(const QDBusObjectPath &d, const QString &) { ask("service", d); }
void BluetoothAgentObject::DisplayPinCode(const QDBusObjectPath &d, const QString &pin) { if (allowed(true)) m_agent->show(d.path(), pin, -1); }
void BluetoothAgentObject::DisplayPasskey(const QDBusObjectPath &d, uint passkey, ushort entered) { if (allowed(true)) m_agent->show(d.path(), sixDigits(passkey), entered); }
