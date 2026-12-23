// Data i czas: format zegara z ustawień, lista stref, sprawdzanie wpisanego czasu, wykrywanie skoku zegara
#include "../src/sysconfig.h"
#include "../src/timedate.h"

#include <QtTest>

class TestTimeDate : public QObject
{
    Q_OBJECT
private slots:
    void clockDefaults()
    {
        const QVariantMap c = SystemConfig::normalizeClock({});
        QCOMPARE(c.value("hours24").toBool(), true);
        QCOMPARE(c.value("seconds").toBool(), false);
        QCOMPARE(c.value("date").toString(), QStringLiteral("numeric"));
        QCOMPARE(c.value("weekStart").toInt(), 1);
        QCOMPARE(SystemConfig::normalizeClock({ { "date", "x" }, { "weekStart", 3 }, { "obce", 1 } }), c);
    }
    void formats()
    {
        const QTime t(15, 4, 5);
        const QLocale pl(QLocale::Polish, QLocale::Poland);
        QCOMPARE(pl.toString(t, SystemConfig::timeFormatFor(true, false)), QStringLiteral("15:04"));
        QCOMPARE(pl.toString(t, SystemConfig::timeFormatFor(true, true)), QStringLiteral("15:04:05"));
        QCOMPARE(t.toString(SystemConfig::timeFormatFor(false, false)), QStringLiteral("3:04 PM"));
        QCOMPARE(t.toString(SystemConfig::timeFormatFor(false, true)), QStringLiteral("3:04:05 PM"));
        const QDate d(2026, 12, 2);
        QCOMPARE(pl.toString(d, SystemConfig::dateFormatFor("numeric")), QStringLiteral("02.12.2026"));
        QCOMPARE(pl.toString(d, SystemConfig::dateFormatFor("iso")), QStringLiteral("2026-12-02"));
        QVERIFY(pl.toString(d, SystemConfig::dateFormatFor("text")).contains(QStringLiteral("2 gru")));
    }
    void zoneTab()
    {
        QCOMPARE(TimeDate::parseZoneTab("# uwaga\nPL\t+5215+02100\tEurope/Warsaw\nUS\t+404251-0740023\tAmerica/New_York\tEastern\n\nzły wiersz\n"),
                 QStringList({ "Europe/Warsaw", "America/New_York" }));
    }
    void zones()
    {
        QElapsedTimer e; e.start();
        const QVariantList all = TimeDate::timezones();
        qInfo("strefy: %d w %lld ms", int(all.size()), e.elapsed());
        QVERIFY(all.size() > 300);
        QVariantMap waw;
        for (const QVariant &z : all) if (z.toMap().value("id") == QLatin1String("Europe/Warsaw")) waw = z.toMap();
        qInfo() << waw;
        QCOMPARE(waw.value("label").toString(), QStringLiteral("Warszawa (Europa)"));
        QVERIFY(waw.value("detail").toString().startsWith(QStringLiteral("UTC+0")));
        QVERIFY(waw.value("key").toString().contains(QStringLiteral("warsaw")));
    }
    void folding() { QCOMPARE(TimeDate::fold(QStringLiteral("Bratysława Kijów New_York")), QStringLiteral("bratyslawa kijow new york")); }
    void typedTime()
    {
        QVERIFY(TimeDate::validTime("22.12.2026", "9:05"));
        QVERIFY(TimeDate::validTime(" 1.2.2027 ", "23:59"));
        QVERIFY(!TimeDate::validTime("31.02.2026", "10:00"));
        QVERIFY(!TimeDate::validTime("22.12.2026", "24:00"));
        QVERIFY(!TimeDate::validTime("22.12.1970", "10:00"));
        QVERIFY(!TimeDate::validTime("", ""));
    }
    void quietClock()       // bez skoku zegara nie ma fałszywych sygnałów
    {
        TimeDate t;
        QSignalSpy s(&t, &TimeDate::clockChanged);
        QTest::qWait(300);
        QCOMPARE(s.count(), 0);
    }
};

// nazwy stref i miast sprawdzane po polsku, niezależnie od języka komputera
static const bool polish = [] { QLocale::setDefault(QLocale(QLocale::Polish, QLocale::Poland)); return true; }();
QTEST_GUILESS_MAIN(TestTimeDate)
#include "tst_timedate.moc"
