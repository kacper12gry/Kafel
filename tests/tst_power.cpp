#include "../src/powercontrol.h"
#include "../src/sysconfig.h"

#include <QtTest>

class TestPower : public QObject
{
    Q_OBJECT
private slots:
    void answers()
    {
        for (const char *yes : { "yes", "challenge", "inhibited" }) QVERIFY2(PowerControl::possible(yes), yes);
        for (const char *no : { "", "na", "no" }) QVERIFY2(!PowerControl::possible(no), no);
        QVERIFY(PowerControl::holdsIdleSleep("shutdown:sleep") && PowerControl::holdsIdleSleep("idle"));
        QVERIFY(!PowerControl::holdsIdleSleep("") && !PowerControl::holdsIdleSleep("shutdown:handle-suspend-key:handle-lid-switch"));
        QVERIFY(PowerControl::internalOutput("eDP1") && PowerControl::internalOutput("Virtual1") && !PowerControl::internalOutput("HDMI1") && !PowerControl::internalOutput("DP2"));
    }
    void whyNoHibernation()
    {
        const QByteArray head = "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n", zram = "/dev/zram0  partition\t8388604\t\t0\t\t100\n";
        const auto why = [&](const char *lock, const char *state, const QByteArray &swaps) { return PowerControl::explain(lock, state, head + swaps, 16 << 20); };
        QVERIFY(why("none [integrity] confidentiality", "freeze mem disk", "").contains("Secure Boot"));
        QVERIFY(why("[none] integrity", "freeze mem", "").contains("nie obsługuje"));
        QVERIFY(why("[none] integrity", "freeze mem disk", zram).contains("nie ma tam"));
        QVERIFY(why("", "freeze mem disk", zram + "/dev/sda3 partition 4194304 0 -2").contains("4.0 GB"));
        QVERIFY(why("", "freeze mem disk", "/swapfile file 33554432 0 -2").contains("wznawiania"));
    }
    void config()
    {
        const auto n = [](const QVariantMap &m) { return SystemConfig::normalizePower(m); };
        QCOMPARE(n({}).value("powerButton"), "ask");
        QCOMPARE(n({}).value("lidAction"), "suspend");
        QCOMPARE(n({}).value("sleepAc").toInt(), 0);
        QCOMPARE(n({}).value("criticalAction"), "suspend");
        QCOMPARE(n({ { "criticalSleep", false } }).value("criticalAction"), "nothing");         // plik z 0.4.0
        QCOMPARE(n({ { "criticalSleep", false }, { "criticalAction", "hibernate" } }).value("criticalAction"), "hibernate");
        QCOMPARE(n({ { "lidAction", "poweroff" }, { "sleepBattery", -5 } }).value("lidAction"), "suspend");
        QCOMPARE(n({ { "sleepBattery", -5 } }).value("sleepBattery").toInt(), 0);
        QCOMPARE(n(n({ { "powerButton", "nothing" } })), n({ { "powerButton", "nothing" } }));
    }
};
QTEST_GUILESS_MAIN(TestPower)
#include "tst_power.moc"
