#include "../src/network.h"

#include <QDBusConnection>
#include <QDBusVirtualObject>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

using MapList = QList<QVariantMap>;
static const QString kRoot = QStringLiteral("/org/freedesktop/NetworkManager");
static const QString kKey = QStringLiteral("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=");

static QVariant object(const QString &p) { return QVariant::fromValue(QDBusObjectPath(p)); }
static NmSettings wifiConnection(const char *ssid, const char *keyMgmt)
{
    NmSettings s { { "connection", { { "id", ssid }, { "type", "802-11-wireless" } } }, { "802-11-wireless", { { "ssid", QByteArray(ssid) } } } };
    if (*keyMgmt) s["802-11-wireless-security"] = { { "key-mgmt", keyMgmt } };
    return s;
}

// Udawany NetworkManager z jednym zapisanym Wi-Fi; silent – nie odpowiada na GetSettings (kończy się w trakcie odczytu)
class FakeNm : public QDBusVirtualObject
{
public:
    explicit FakeNm(bool silent_) : silent(silent_), bus(QDBusConnection::connectToBus(QDBusConnection::SystemBus, silent_ ? "nm1" : "nm2"))
    {
        bus.registerVirtualObject("/", this, QDBusConnection::SubPath);
        bus.registerService("org.freedesktop.NetworkManager");
    }
    ~FakeNm() override { const QString name = bus.name(); bus = QDBusConnection("brak"); QDBusConnection::disconnectFromBus(name); }
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &m, const QDBusConnection &c) override
    {
        if (m.member() == "GetManagedObjects") {
            NmObjects o;
            o[QDBusObjectPath(kRoot)]["org.freedesktop.NetworkManager"] = { { "WirelessEnabled", true } };
            o[QDBusObjectPath(kRoot + "/Settings/1")]["org.freedesktop.NetworkManager.Settings.Connection"] = { { "Unsaved", false } };
            c.send(m.createReply(QVariant::fromValue(o)));
        } else if (m.member() == "GetSettings") {
            ++asked;
            if (!silent) c.send(m.createReply(QVariant::fromValue(wifiConnection("Dom", "wpa-psk"))));
        } else return false;
        return true;
    }
    const bool silent;
    int asked = 0;
    QDBusConnection bus;
};

class TestNetwork : public QObject
{
    Q_OBJECT
private slots:
    void parsesNetworks()
    {
        NmObjects o;
        const auto ap = [&](int n, const char *ssid, int strength, uint flags, uint rsn) {
            o[QDBusObjectPath(kRoot + "/AccessPoint/" + QString::number(n))]["org.freedesktop.NetworkManager.AccessPoint"] =
                { { "Ssid", QByteArray(ssid) }, { "Strength", strength }, { "Flags", flags }, { "WpaFlags", 0u }, { "RsnFlags", rsn } };
        };
        ap(1, "Dom", 40, 1, 0x100); ap(2, "Dom", 80, 1, 0x500); ap(3, "Firma", 70, 1, 0x200); ap(4, "Kawiarnia", 20, 0, 0); ap(5, "", 90, 1, 0x100); ap(6, "Nowa", 65, 1, 0x400);
        QList<QDBusObjectPath> aps;
        for (int i = 1; i <= 6; ++i) aps << QDBusObjectPath(kRoot + "/AccessPoint/" + QString::number(i));
        o[QDBusObjectPath(kRoot)]["org.freedesktop.NetworkManager"] = { { "WirelessEnabled", true }, { "WirelessHardwareEnabled", true } };
        auto &dev = o[QDBusObjectPath(kRoot + "/Devices/3")];
        dev["org.freedesktop.NetworkManager.Device"] = { { "State", 100u }, { "ActiveConnection", object(kRoot + "/ActiveConnection/1") } };
        dev["org.freedesktop.NetworkManager.Device.Wireless"] = { { "AccessPoints", QVariant::fromValue(aps) }, { "ActiveAccessPoint", object(aps[1].path()) } };
        o[QDBusObjectPath(kRoot + "/ActiveConnection/1")]["org.freedesktop.NetworkManager.Connection.Active"] = { { "State", 2u }, { "Connection", object("/s/1") } };
        QMap<QString, NmSettings> c { { "/s/1", wifiConnection("Dom", "wpa-psk") }, { "/s/2", wifiConnection("Hotel", "") },
                                      { "/s/3", { { "connection", { { "id", "praca" }, { "type", "wireguard" } } } } } };
        const auto s = Network::parse(o, c);
        QCOMPARE(s.ssid, QStringLiteral("Dom"));
        QStringList names;
        for (const QVariant &n : s.networks) names << n.toMap()["ssid"].toString() + "/" + n.toMap()["security"].toString();
        QCOMPARE(names, (QStringList{ "Dom/psk", "Firma/eap", "Nowa/sae", "Kawiarnia/open" }));       // jedna „Dom”, ukryta pominięta
        QCOMPARE(s.networks[0].toMap()["signal"].toInt(), 80);
        QCOMPARE(s.networks[0].toMap()["saved"].toString(), QStringLiteral("/s/1"));
        QCOMPARE(s.remembered.size(), 1);
        QCOMPARE(s.vpns[0].toMap()["type"].toString(), QStringLiteral("WireGuard"));
        QVERIFY(!Network::parse({}, {}).available);
    }

    void wifiForms()
    {
        NmSettings s;
        QVERIFY(!Network::wifiSettings({ { "ssid", "Dom" }, { "security", "psk" }, { "password", "krotkie" } }, &s).isEmpty());
        QVERIFY(!Network::wifiSettings({ { "ssid", "" }, { "security", "open" } }, &s).isEmpty());
        QCOMPARE(Network::wifiSettings({ { "ssid", "Dom" }, { "hidden", true }, { "security", "psk" }, { "password", "dlugie-haslo" } }, &s), QString());
        QVERIFY(s["802-11-wireless"]["hidden"].toBool());
        QCOMPARE(s["802-11-wireless-security"]["psk"].toString(), QStringLiteral("dlugie-haslo"));
        QVariantMap eap { { "method", "peap" }, { "identity", "jan" }, { "check", "system" } };
        QVariantMap f { { "ssid", "Firma" }, { "security", "eap" }, { "password", "x" }, { "eap", eap } };
        QVERIFY(!Network::wifiSettings(f, &s).isEmpty());                    // certyfikaty systemowe bez domeny niczego nie chronią
        eap["domain"] = "radius.firma.pl"; f["eap"] = eap;
        QCOMPARE(Network::wifiSettings(f, &s), QString());
        QVERIFY(s["802-1x"]["system-ca-certs"].toBool());
        QCOMPARE(s["802-1x"]["phase2-auth"].toString(), QStringLiteral("mschapv2"));
        QCOMPARE(s["802-1x"]["domain-suffix-match"].toString(), QStringLiteral("radius.firma.pl"));
    }

    void certificates()
    {
        QString error;
        const QByteArray der("\x30\x03\x02\x01\x05", 5), pem = "-----BEGIN CERTIFICATE-----\n" + der.toBase64() + "\n-----END CERTIFICATE-----\n";
        QCOMPARE(Network::derCertificate(der, &error), der);
        QCOMPARE(Network::derCertificate("komentarz\n" + pem, &error), der);
        QVERIFY(error.isEmpty());
        QVERIFY(Network::derCertificate(pem + pem, &error).isEmpty() && !error.isEmpty());
        error.clear();
        QVERIFY(Network::derCertificate("tekst", &error).isEmpty() && !error.isEmpty());
    }

    void addresses()
    {
        NmSettings s { { "connection", { { "id", "Kabel" }, { "type", "802-3-ethernet" } } },
                       { "ipv4", { { "method", "auto" }, { "route-data", QVariant::fromValue(MapList{ { { "dest", "10.0.0.0" } } }) }, { "dns-data", QStringList{ "1.1.1.1#dot" } } } } };
        const NmSettings before = s;
        QVariantMap f = Network::readForm(s);
        QVERIFY(f["autoconnect"].toBool());
        QCOMPARE(Network::applyForm(f, &s), QString());
        QCOMPARE(s["ipv4"], before["ipv4"]);                                 // bez zmian w formularzu – bez zmian w połączeniu
        f["ipv4"] = QVariantMap{ { "method", "manual" }, { "addresses", "192.168.1.5/255.255.255.0, 10.1.0.2/16" }, { "gateway", "192.168.1.1" }, { "dns", "9.9.9.9" } };
        QCOMPARE(Network::applyForm(f, &s), QString());
        const auto list = s["ipv4"]["address-data"].value<MapList>();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[0]["prefix"].toUInt(), 24u);
        QCOMPARE(s["ipv4"]["dns"].value<QList<uint>>(), QList<uint>{ qToBigEndian(0x09090909u) });
        QVERIFY(!s["ipv4"].contains("dns-data") && s["ipv4"].contains("route-data"));
        QCOMPARE(Network::readForm(s)["ipv4"].toMap()["addresses"].toString(), QStringLiteral("192.168.1.5/24, 10.1.0.2/16"));
        for (const char *bad : { "192.168.1.5", "192.168.1/24", "1.2.3.4/33", "1.2.3.4/255.0.255.0", "fd00::1/64", "" }) {
            f["ipv4"] = QVariantMap{ { "method", "manual" }, { "addresses", bad } };
            QVERIFY2(!Network::applyForm(f, &s).isEmpty(), bad);
        }
        f["ipv4"] = QVariantMap{ { "method", "auto" }, { "dns", "8.8.8.8" } };
        f["ipv6"] = QVariantMap{ { "method", "manual" }, { "addresses", "fd00::5/64" }, { "gateway", "fd00::1" }, { "dns", "fd00::53" } };
        QCOMPARE(Network::applyForm(f, &s), QString());
        QVERIFY(s["ipv4"]["ignore-auto-dns"].toBool() && !s["ipv4"].contains("address-data") && !s["ipv4"].contains("gateway"));
        QCOMPARE(Network::readForm(s)["ipv6"].toMap()["dns"].toString(), QStringLiteral("fd00::53"));
    }

    void wireguard()
    {
        NmSettings s; QStringList ignored;
        const QString text = "[Interface]\nPrivateKey = " + kKey + "\nAddress = 10.9.0.2/24, fd00::2\nDNS = 10.9.0.1, firma.local\nPostUp = rm -rf /\n\n[Peer] \n# serwer\nPublicKey=" + kKey
            + "\nPresharedKey = " + kKey + "\nEndpoint = vpn.firma.pl:51820\nAllowedIPs = 0.0.0.0/0, ::/0\nPersistentKeepalive = 25\n";
        QCOMPARE(Network::wireguard(text, "Praca w domu/ż", &s, &ignored), QString());
        QCOMPARE(ignored, QStringList{ "PostUp" });
        QCOMPARE(s["connection"]["interface-name"].toString(), QStringLiteral("Pracawdomu"));
        QCOMPARE(s["ipv4"]["dns-search"].toStringList(), (QStringList{ "firma.local", "~" }));
        QCOMPARE(s["ipv6"]["address-data"].value<MapList>()[0]["prefix"].toUInt(), 128u);
        const auto peer = s["wireguard"]["peers"].value<MapList>().value(0);
        QCOMPARE(peer["allowed-ips"].toStringList(), (QStringList{ "0.0.0.0/0", "::/0" }));
        QCOMPARE(peer["preshared-key"].toString(), kKey);
        QVERIFY(peer.contains("preshared-key-flags"));
        QCOMPARE(peer["persistent-keepalive"].toUInt(), 25u);
        for (const QString &bad : { QString("cokolwiek"), QString(), QString("[Interface]\nPrivateKey = abc"), "[Interface]\nPrivateKey = " + kKey, QString(text).replace("10.9.0.2/24", "10.9.0/24") })
            QVERIFY2(!Network::wireguard(bad, "x", &s, &ignored).isEmpty(), qPrintable(bad));
    }

    void vpnLogin()
    {
        using Strings = QMap<QString, QString>;
        NmSettings s { { "connection", { { "id", "biuro" }, { "type", "vpn" } } }, { "ipv4", { { "method", "auto" } } },
                       { "vpn", { { "service-type", "org.freedesktop.NetworkManager.openvpn" }, { "data", QVariant::fromValue(Strings{ { "connection-type", "password" }, { "remote", "vpn" } }) } } } };
        QVariantMap f = Network::readForm(s);
        QVERIFY(f["login"].toBool() && f["everything"].toBool());
        f["user"] = "anna"; f["password"] = "sekret"; f["everything"] = false;
        QCOMPARE(Network::applyForm(f, &s), QString());
        const auto data = s["vpn"]["data"].value<Strings>();
        QCOMPARE(data["username"], QStringLiteral("anna"));
        QCOMPARE(data["remote"], QStringLiteral("vpn"));
        QCOMPARE(data["password-flags"], QStringLiteral("0"));
        QCOMPARE(s["vpn"]["secrets"].value<Strings>()["password"], QStringLiteral("sekret"));
        QVERIFY(s["ipv4"]["never-default"].toBool() && s["ipv6"]["never-default"].toBool());
    }

    // NetworkManager uruchomiony ponownie, gdy Kafel czytał ustawienia połączeń: lista ma się odświeżyć (wcześniej stała do wylogowania)
    void restartedService()
    {
        if (QStandardPaths::findExecutable("dbus-daemon").isEmpty()) QSKIP("brak dbus-daemon");
        QProcess daemon;
        daemon.start("dbus-daemon", { "--session", "--nofork", "--print-address=1" });
        QVERIFY(daemon.waitForReadyRead(5000));
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", daemon.readLine().trimmed());            // przed pierwszym systemBus()
        Network n;
        {
            FakeNm first(true);
            n.start();
            QTRY_COMPARE(first.asked, 1);
        }
        FakeNm second(false);
        QTRY_VERIFY(n.available() && !n.remembered().isEmpty());
        QCOMPARE(n.remembered().value(0).toMap().value("name").toString(), QStringLiteral("Dom"));
        QDBusConnection::disconnectFromBus("qt_default_system_bus");
        daemon.terminate();
        daemon.waitForFinished(3000);
    }

    void failures()
    {
        bool secret;
        Network::failureText(9, 0, false, &secret); QVERIFY(secret);
        Network::failureText(3, 7, false, &secret); QVERIFY(secret);
        Network::failureText(3, 53, false, &secret); QVERIFY(!secret);
        Network::failureText(3, 8, true, &secret); QVERIFY(secret);
    }
};
QTEST_GUILESS_MAIN(TestNetwork)
#include "tst_network.moc"
