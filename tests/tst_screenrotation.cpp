// Decyzja o obrocie ekranu (src/screenrotation.*): zapisany obrót, czujnik (atrapa net.hadess.SensorProxy na osobnej
// magistrali), tryb tabletu, blokada.
#include "../src/screenrotation.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QProcess>
#include <QTest>

class Sensor : public QDBusVirtualObject
{
public:
    QString orientation = QStringLiteral("normal");
    int claims = 0;
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &m, const QDBusConnection &bus) override
    {
        if (m.member() == QLatin1String("Get")) {
            const QVariant v = m.arguments().at(1).toString() == QLatin1String("HasAccelerometer") ? QVariant(true) : QVariant(orientation);
            return bus.send(m.createReply(QVariant::fromValue(QDBusVariant(v))));
        }
        if (m.member() == QLatin1String("ClaimAccelerometer")) ++claims;
        else if (m.member() == QLatin1String("ReleaseAccelerometer")) --claims;
        else return false;
        return bus.send(m.createReply());
    }
    void turn(const QString &o)
    {
        orientation = o;
        QDBusMessage s = QDBusMessage::createSignal(QStringLiteral("/net/hadess/SensorProxy"), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
        s << QStringLiteral("net.hadess.SensorProxy") << QVariantMap { { QStringLiteral("AccelerometerOrientation"), o } } << QStringList();
        QDBusConnection(QStringLiteral("sensor")).send(s);
    }
};

class TestRotation : public QObject
{
    Q_OBJECT
    QProcess m_bus;
    Sensor m_sensor;
private slots:
    void initTestCase()
    {
        m_bus.start(QStringLiteral("dbus-daemon"), { QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address") });
        QVERIFY(m_bus.waitForReadyRead(5000));
        const QByteArray address = m_bus.readLine().trimmed();
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", address);
        auto bus = QDBusConnection::connectToBus(QString::fromUtf8(address), QStringLiteral("sensor"));
        QVERIFY(bus.registerVirtualObject(QStringLiteral("/net/hadess/SensorProxy"), &m_sensor));
        QVERIFY(bus.registerService(QStringLiteral("net.hadess.SensorProxy")));
    }
    void cleanupTestCase() { m_bus.kill(); m_bus.waitForFinished(2000); }

    void values()
    {
        QCOMPARE(ScreenRotation::fromSensor(QStringLiteral("normal")), 0);
        QCOMPARE(ScreenRotation::fromSensor(QStringLiteral("right-up")), 90);
        QCOMPARE(ScreenRotation::fromSensor(QStringLiteral("left-up")), 270);
        QCOMPARE(ScreenRotation::fromSensor(QStringLiteral("undefined")), -1);
        QCOMPARE(ScreenRotation::normalized(-90), 270);
        QCOMPARE(ScreenRotation::normalized(450), 90);
        QCOMPARE(ScreenRotation::normalized(33), 0);
    }

    void decisions()
    {
        QMap<QString, int> now;
        int calls = 0;
        ScreenRotation r;
        r.setSaved({ { QStringLiteral("HDMI1"), 90 } }, QStringLiteral("tablet"));
        r.start(QStringLiteral("eDP1"), [&](const QMap<QString, int> &m) { now = m; ++calls; });
        QTRY_VERIFY(r.available());
        // laptop otwarty: czujnik nie działa i o niczym nie decyduje
        QVERIFY(!r.automatic());
        QCOMPARE(m_sensor.claims, 0);
        m_sensor.turn(QStringLiteral("left-up"));
        QTest::qWait(500);
        QCOMPARE(r.rotationOf(QStringLiteral("eDP1")), 0);
        // złożony: położenie zastane od razu, potem każde nowe; leżenie płasko niczego nie zmienia
        r.setTablet(true);
        QTRY_COMPARE(now.value(QStringLiteral("eDP1")), 270);
        QCOMPARE(m_sensor.claims, 1);
        QCOMPARE(now.value(QStringLiteral("HDMI1")), 90);
        m_sensor.turn(QStringLiteral("undefined"));
        QTest::qWait(500);
        QCOMPARE(now.value(QStringLiteral("eDP1")), 270);
        // przelotne położenia po drodze nie obracają
        const int before = calls;
        m_sensor.turn(QStringLiteral("normal"));
        m_sensor.turn(QStringLiteral("right-up"));
        QTRY_COMPARE(now.value(QStringLiteral("eDP1")), 90);
        QCOMPARE(calls, before + 1);
        // blokada trzyma, po zdjęciu – aktualne położenie
        r.setLocked(true);
        m_sensor.turn(QStringLiteral("bottom-up"));
        QTest::qWait(500);
        QCOMPARE(now.value(QStringLiteral("eDP1")), 90);
        r.setLocked(false);
        QTRY_COMPARE(now.value(QStringLiteral("eDP1")), 180);
        // otwarty z powrotem: obrót z Ustawień, czujnik zwolniony, blokada nie zostaje
        r.setLocked(true);
        r.setTablet(false);
        QCOMPARE(now.value(QStringLiteral("eDP1")), 0);
        QVERIFY(!r.locked());
        QTRY_COMPARE(m_sensor.claims, 0);
        // zawsze / nigdy
        r.setSaved({}, QStringLiteral("always"));
        QCOMPARE(now.value(QStringLiteral("HDMI1")), 0);
        QTRY_COMPARE(now.value(QStringLiteral("eDP1")), 180);
        r.setTablet(true);
        r.setSaved({}, QStringLiteral("off"));
        QCOMPARE(now.value(QStringLiteral("eDP1")), 0);
    }
};
QTEST_GUILESS_MAIN(TestRotation)
#include "tst_screenrotation.moc"
