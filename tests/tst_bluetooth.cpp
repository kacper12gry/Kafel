// Bluetooth: wybór adaptera, lista urządzeń z obiektów BlueZ, sprawdzanie kodów, komunikaty błędów
#include "../src/bluetooth.h"

#include <QtTest>

class TestBluetooth : public QObject
{
    Q_OBJECT
    BluezObjects o;
    void adapter(const QString &p, QVariantMap m) { o[QDBusObjectPath(p)]["org.bluez.Adapter1"] = m; }
    void device(const QString &p, QVariantMap m) { if (!m.contains("Alias")) m["Alias"] = m.value("Name", "AA-BB"); o[QDBusObjectPath(p)]["org.bluez.Device1"] = m; }
private slots:
    void init() { o.clear(); }
    void noAdapter()
    {
        QVERIFY(Bluetooth::parse(o).adapter.isEmpty());
    }
    void devices()
    {
        adapter("/b/hci0", { { "Powered", false } });
        adapter("/b/hci1", { { "Powered", true }, { "Alias", "laptop" }, { "Discoverable", true } });
        device("/b/hci0/dev_1", { { "Name", "z drugiego adaptera" } });
        device("/b/hci1/dev_2", { { "Name", "Nowe" }, { "RSSI", -40 } });
        device("/b/hci1/dev_3", { { "RSSI", -30 } });                                       // bez nazwy
        device("/b/hci1/dev_4", { { "Name", "Mysz" }, { "Paired", true }, { "Icon", "input-mouse" } });
        device("/b/hci1/dev_5", { { "Name", "WH-1000" }, { "Paired", true }, { "Connected", true }, { "Icon", "audio-headset" } });
        o[QDBusObjectPath("/b/hci1/dev_5")]["org.bluez.Battery1"] = { { "Percentage", 80 } };
        const auto s = Bluetooth::parse(o);
        QCOMPARE(s.adapter, QStringLiteral("/b/hci1"));
        QVERIFY(s.powered && s.discoverable);
        QStringList names, details, icons;
        for (const QVariant &v : s.devices) { names << v.toMap()["name"].toString(); details << v.toMap()["detail"].toString(); icons << v.toMap()["icon"].toString(); }
        QCOMPARE(names, QStringList({ "WH-1000", "Mysz", "Nowe" }));
        QCOMPARE(details, QStringList({ "Połączone, bateria 80%", "Sparowane", "Dostępne" }));
        QCOMPARE(icons, QStringList({ "sound", "mouse", "bluetooth" }));
    }
    void blocked()
    {
        adapter("/b/hci0", { { "Powered", false }, { "PowerState", "off-blocked" } });
        QVERIFY(Bluetooth::parse(o).blocked);
    }
    void codes()
    {
        QVERIFY(BluetoothAgent::validCode("passkey", "000123"));
        QVERIFY(!BluetoothAgent::validCode("passkey", "1234567"));
        QVERIFY(!BluetoothAgent::validCode("passkey", "12a"));
        QVERIFY(!BluetoothAgent::validCode("passkey", ""));
        QVERIFY(BluetoothAgent::validCode("pin", "0000"));
        QVERIFY(!BluetoothAgent::validCode("pin", ""));
        QVERIFY(!BluetoothAgent::validCode("pin", QString(17, '1')));
        QVERIFY(BluetoothAgent::validCode("confirm", ""));
    }
    void errors()
    {
        QCOMPARE(Bluetooth::errorText("org.bluez.Error.AuthenticationCanceled", "x"), QStringLiteral("Parowanie anulowane."));
        QVERIFY(Bluetooth::errorText("org.bluez.Error.Failed", "br-connection-page-timeout").contains("nie odpowiada"));
        QCOMPARE(Bluetooth::errorText("org.bluez.Error.Failed", "coś"), QStringLiteral("coś"));
    }
};

QTEST_GUILESS_MAIN(TestBluetooth)
#include "tst_bluetooth.moc"
