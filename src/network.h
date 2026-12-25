#pragma once

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <functional>

using NmSettings = QMap<QString, QVariantMap>;                          // a{sa{sv}}: połączenie albo interfejsy obiektu
using NmObjects = QMap<QDBusObjectPath, NmSettings>;

// Sieć: NetworkManager przez D-Bus. Wi-Fi (także ukryte i firmowe 802.1X), kabel, adresy IP, VPN. Hasła zapisuje
// NetworkManager w swoich plikach (tylko root), więc połączenia działają bez agenta haseł.
class Network : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)            // NetworkManager działa
    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY changed)
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY changed)
    Q_PROPERTY(bool wifiBlocked READ wifiBlocked NOTIFY changed)        // wyłącznik sprzętowy
    Q_PROPERTY(QString ssid READ ssid NOTIFY changed)                   // sieć, z którą jest połączenie
    Q_PROPERTY(QVariantList networks READ networks NOTIFY changed)      // [{ key, ssid, signal, security, active, connecting, saved }]
    Q_PROPERTY(QVariantList remembered READ remembered NOTIFY changed)  // zapisane Wi-Fi poza zasięgiem [{ id, name }]
    Q_PROPERTY(QVariantList wired READ wired NOTIFY changed)            // [{ device, active, connecting, cable, id, name }]
    Q_PROPERTY(QVariantList vpns READ vpns NOTIFY changed)              // [{ id, name, type, active, connecting }]
    Q_PROPERTY(QString busy READ busy NOTIFY changed)                   // key sieci albo id połączenia, na które czekamy
public:
    struct State {
        bool available = false, wifiEnabled = false, wifiBlocked = false;
        QString wifiDevice, ssid;
        QVariantList networks, remembered, wired, vpns;
        bool operator==(const State &o) const
        {
            return available == o.available && wifiEnabled == o.wifiEnabled && wifiBlocked == o.wifiBlocked && wifiDevice == o.wifiDevice && ssid == o.ssid
                && networks == o.networks && remembered == o.remembered && wired == o.wired && vpns == o.vpns;
        }
    };
    explicit Network(QObject *parent = nullptr);

    bool known() const { return m_known; }
    bool available() const { return m_state.available; }
    bool wifiAvailable() const { return !m_state.wifiDevice.isEmpty(); }
    bool wifiEnabled() const { return m_state.wifiEnabled; }
    bool wifiBlocked() const { return m_state.wifiBlocked; }
    QString ssid() const { return m_state.ssid; }
    QVariantList networks() const { return m_state.networks; }
    QVariantList remembered() const { return m_state.remembered; }
    QVariantList wired() const { return m_state.wired; }
    QVariantList vpns() const { return m_state.vpns; }
    QString busy() const { return m_busy; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void scan();
    Q_INVOKABLE void setWifiEnabled(bool on);
    // form: { key } albo { ssid, hidden } + { security: open|psk|sae|wep|eap, password, eap: {…} }; wynik: błąd w formularzu
    Q_INVOKABLE QString connectWifi(const QVariantMap &form);
    Q_INVOKABLE void activate(const QString &id);                       // zapisane połączenie (kabel, VPN, Wi-Fi)
    Q_INVOKABLE void deactivate(const QString &id);
    Q_INVOKABLE void cancel();                                          // przerywa łączenie
    Q_INVOKABLE void forget(const QString &id);
    Q_INVOKABLE QVariantMap details(const QString &id) const;           // ustawienia i bieżące adresy
    Q_INVOKABLE QString save(const QString &id, const QVariantMap &form);     // connect: po zapisie od razu łączy
    Q_INVOKABLE QString importVpn(const QString &file);                 // .conf (WireGuard) albo .ovpn (OpenVPN)

    static State parse(const NmObjects &objects, const QMap<QString, NmSettings> &connections);
    static QString wifiSettings(const QVariantMap &form, NmSettings *out);
    static QVariantMap readForm(const NmSettings &s);
    static QString applyForm(const QVariantMap &form, NmSettings *s);
    static QString wireguard(const QString &text, const QString &name, NmSettings *out, QStringList *ignored);
    static QByteArray derCertificate(const QByteArray &file, QString *error);
    static QString failureText(uint activeReason, uint deviceReason, bool enterprise, bool *needsSecret);

signals:
    void changed();
    void finished(bool ok, const QString &message);
    void passwordNeeded(const QString &busy);                           // hasło złe albo go brak

private slots:
    void onSignal(const QDBusMessage &m);
    void onUpdated(const QDBusMessage &m);
    void onActiveState(const QDBusMessage &m);
    void onDeviceState(const QDBusMessage &m);
    void onOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);

private:
    using Done = std::function<void(const QDBusMessage &)>;
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done = {});
    void refresh();
    void publish();
    void begin(const QString &busy, const QString &name, bool enterprise = false);
    void track(const QDBusMessage &reply, int pathIndex);               // czeka na wynik łączenia
    void check();
    void end(bool ok, const QString &message);
    void activatePath(const QString &id, const QString &object = QStringLiteral("/"));
    void add(NmSettings s, const QString &success);
    void own(NmSettings *s) const;
    QString deviceFor(const QString &id) const;
    QString activeFor(const QString &id) const;

    State m_state;
    NmObjects m_objects;
    QMap<QString, NmSettings> m_connections;
    int m_service = 0;                                                  // które z kolei uruchomienie NetworkManagera
    QSet<QString> m_reading;                                            // połączenia, których ustawień jeszcze nie ma
    QSet<QString> m_stale;                                              // zmienione od ostatniego odczytu
    QTimer m_timer, m_limit;
    QString m_busy, m_busyName, m_active, m_created;
    QMap<QString, QPair<uint, uint>> m_activeStates;                    // stany z czasu łączenia (sygnał bywa przed odpowiedzią)
    uint m_deviceReason = 0;
    bool m_known = false, m_started = false, m_enterprise = false, m_refreshing = false, m_again = false, m_private = false, m_ending = false;
};
