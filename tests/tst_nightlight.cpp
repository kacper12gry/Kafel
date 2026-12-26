// Światło nocne: harmonogram (przez północ, płynne przejścia) i barwa dla temperatury
#include "../src/nightlight.h"
#include "../src/quiethours.h"

#include <QtTest>

class TestNightLight : public QObject
{
    Q_OBJECT
    static double f(const char *now, const char *from = "21:00", const char *to = "07:00")
    {
        return NightLight::scheduleFactor(QTime::fromString(QString::fromLatin1(now), QStringLiteral("HH:mm")),
                                          QTime::fromString(QString::fromLatin1(from), QStringLiteral("HH:mm")),
                                          QTime::fromString(QString::fromLatin1(to), QStringLiteral("HH:mm")));
    }

private slots:
    void scheduleOverMidnight()
    {
        QCOMPARE(f("12:00"), 0.0);
        QCOMPARE(f("20:59"), 0.0);
        QCOMPARE(f("21:00"), 0.0);              // początek przejścia
        QCOMPARE(f("21:10"), 0.5);              // połowa 20-minutowego przejścia
        QCOMPARE(f("21:20"), 1.0);
        QCOMPARE(f("23:59"), 1.0);
        QCOMPARE(f("00:00"), 1.0);
        QCOMPARE(f("03:00"), 1.0);
        QCOMPARE(f("06:40"), 1.0);              // koniec: przejście w ostatnich 20 minutach
        QCOMPARE(f("06:50"), 0.5);
        QCOMPARE(f("07:00"), 0.0);
        QCOMPARE(f("08:00"), 0.0);
    }

    void scheduleSameDay()
    {
        QCOMPARE(f("13:00", "12:00", "18:00"), 1.0);
        QCOMPARE(f("11:59", "12:00", "18:00"), 0.0);
        QCOMPARE(f("18:30", "12:00", "18:00"), 0.0);
    }

    void shortWindowRampFits()
    {
        // okno 10 minut: przejście skrócone do połowy okna, w środku pełne
        QCOMPARE(f("12:05", "12:00", "12:10"), 1.0);
        QVERIFY(f("12:02", "12:00", "12:10") > 0.0);
        QCOMPARE(f("12:00", "12:00", "12:00"), 0.0);   // puste okno
    }

    void quietHours()
    {
        const auto in = [](int h, int m, QTime from, QTime to) { return QuietHours::inside(QTime(h, m), from, to); };
        const QTime ten(22, 0), seven(7, 0);
        QVERIFY(!in(21, 59, ten, seven) && in(22, 0, ten, seven) && in(0, 0, ten, seven) && in(6, 59, ten, seven) && !in(7, 0, ten, seven));
        QVERIFY(in(12, 0, seven, ten) && !in(23, 0, seven, ten) && !in(6, 0, seven, ten));
        QVERIFY(!in(7, 0, seven, seven));
        QVERIFY(!QuietHours::inside(QTime(8, 0), QTime(), ten));
    }

    void whitePoint()
    {
        double r, g, b;
        NightLight::whitePoint(6500, &r, &g, &b);
        QCOMPARE(r, 1.0); QCOMPARE(g, 1.0); QCOMPARE(b, 1.0);
        NightLight::whitePoint(3500, &r, &g, &b);
        QCOMPARE(r, 1.0);
        QVERIFY(g < 1.0 && g > 0.7);
        QVERIFY(b < g && b > 0.4);                       // najmniej niebieskiego
        double r2, g2, b2;
        NightLight::whitePoint(2500, &r2, &g2, &b2);
        QVERIFY(b2 < b && g2 < g);                       // cieplej = mniej niebieskiego i zielonego
        NightLight::whitePoint(9000, &r2, &g2, &b2);     // ponad neutralną: jak 6500 K
        QCOMPARE(b2, 1.0);
    }

    void toggleAnimatesAndApplies()
    {
        NightLight nl(nullptr);                          // bez ustawień: harmonogram wyłączony, barwa 3500 K
        QList<double> blues;
        bool hardware = true;
        nl.setApplier([&](double, double, double b) { blues << b; return hardware; });
        QVERIFY(nl.available());
        QVERIFY(!nl.wanted());
        QCOMPARE(nl.temperature(), 6500);
        nl.toggle();
        QVERIFY(nl.wanted());
        QTRY_COMPARE_WITH_TIMEOUT(nl.temperature(), 3500, 4000);
        QVERIFY(blues.size() > 5);                       // płynne przejście, nie skok
        for (int i = 1; i < blues.size(); ++i) QVERIFY(blues.at(i) <= blues.at(i - 1) + 1e-9);
        nl.toggle();
        QVERIFY(!nl.wanted());
        QTRY_COMPARE_WITH_TIMEOUT(nl.temperature(), 6500, 4000);
        QCOMPARE(blues.last(), 1.0);
        hardware = false;                                // np. inna konsola ma kartę
        nl.reapply();
        QVERIFY(!nl.available());
    }
};

QTEST_GUILESS_MAIN(TestNightLight)
#include "tst_nightlight.moc"
