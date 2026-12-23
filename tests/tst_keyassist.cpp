#include "../src/keyassist.h"

#include <QtTest>
#include <linux/input-event-codes.h>

class TestKeyAssist : public QObject
{
    Q_OBJECT
    QStringList log;
    QPointF moved;
    bool numLock = false;
    std::unique_ptr<KeyAssist> a;
    void tap(uint c) { a->key(c, true); a->key(c, false); }
    QStringList take() { return std::exchange(log, {}); }
    QStringList keys(std::initializer_list<int> l) { QStringList o; for (int k : l) o << QString::number(k); return o; }     // ujemne = puszczenie
private slots:
    void init()
    {
        a = std::make_unique<KeyAssist>();
        log.clear(); moved = {}; numLock = false;
        a->setOutput({ [this](uint c, bool p) { log << QString::number(p ? int(c) : -int(c)); }, [this](const QPointF &d) { moved += d; },
                       [this](Qt::MouseButton b, bool p) { log << QStringLiteral("m%1%2").arg(int(b)).arg(p ? '+' : '-'); },
                       [this](int n) { log << QStringLiteral("s%1").arg(n); }, [this] { return numLock; } });
        a->configure({ { "stickyKeys", true }, { "mouseKeys", true }, { "mouseKeysSpeed", 800 } });
    }
    void oneShot()
    {
        tap(KEY_LEFTSHIFT);
        QCOMPARE(take(), keys({ 42 }));                      // nadal wciśnięty dla programów
        QCOMPARE(a->held().size(), 1);
        tap(KEY_A);
        QCOMPARE(take(), keys({ 30, -30, -42 }));
        QVERIFY(a->held().isEmpty());
        tap(KEY_A);
        QCOMPARE(take(), keys({ 30, -30 }));
    }
    void several()
    {
        tap(KEY_LEFTCTRL); tap(KEY_LEFTSHIFT);
        tap(KEY_T);
        QStringList l = take();
        QCOMPARE(l.mid(0, 4), keys({ 29, 42, 20, -20 }));
        QStringList rest = l.mid(4); rest.sort();
        QCOMPARE(rest, QStringList({ "-29", "-42" }));
    }
    void locked()
    {
        tap(KEY_LEFTSHIFT); tap(KEY_LEFTSHIFT);
        QVERIFY(a->held().first().toMap().value("locked").toBool());
        tap(KEY_A); tap(KEY_B);
        QCOMPARE(take(), keys({ 42, 30, -30, 48, -48 }));
        tap(KEY_LEFTSHIFT);
        QCOMPARE(take(), keys({ -42 }));
        QVERIFY(a->held().isEmpty());
    }
    void ordinaryHold()
    {
        a->key(KEY_LEFTCTRL, true); tap(KEY_C); a->key(KEY_LEFTCTRL, false);
        QCOMPARE(take(), keys({ 29, 46, -46, -29 }));
        QVERIFY(a->held().isEmpty());
        // dwa modyfikatory naraz (zmiana układu Alt+Shift): żaden nie zostaje
        a->key(KEY_LEFTALT, true); a->key(KEY_LEFTSHIFT, true); a->key(KEY_LEFTSHIFT, false); a->key(KEY_LEFTALT, false);
        QCOMPARE(take(), keys({ 56, 42, -42, -56 }));
        // szybkie pisanie: Shift puszczony przed literą
        a->key(KEY_LEFTSHIFT, true); a->key(KEY_A, true); a->key(KEY_LEFTSHIFT, false); a->key(KEY_A, false);
        QCOMPARE(take(), keys({ 42, 30, -42, -30 }));
        QVERIFY(a->held().isEmpty());
    }
    void superTwice()
    {
        tap(KEY_LEFTMETA); tap(KEY_LEFTMETA);
        QCOMPARE(take(), keys({ 125, -125 }));               // jak zwykłe naciśnięcie: ekran Start
        tap(KEY_LEFTMETA); tap(KEY_D);
        QCOMPARE(take(), keys({ 125, 32, -32, -125 }));
    }
    void clickSpends()
    {
        tap(KEY_LEFTCTRL);
        a->mouseButton(true);
        QCOMPARE(a->held().size(), 1);
        a->mouseButton(false);
        QCOMPARE(take(), keys({ 29, -29 }));
    }
    void turningOff()
    {
        tap(KEY_LEFTSHIFT); tap(KEY_LEFTSHIFT); take();
        a->configure({});
        QCOMPARE(take(), keys({ -42 }));
        tap(KEY_LEFTSHIFT);
        QCOMPARE(take(), keys({ 42, -42 }));
        a->key(KEY_LEFTSHIFT, true);                         // włączone w trakcie trzymania
        a->configure({ { "stickyKeys", true } });
        a->key(KEY_LEFTSHIFT, false);
        QVERIFY(take().size() >= 1);
        tap(KEY_A); take();
        QVERIFY(a->held().isEmpty());
    }
    void numpad()
    {
        a->key(KEY_KP6, true);
        QCOMPARE(moved, QPointF(2, 0));
        QTest::qWait(500);
        a->key(KEY_KP6, false);
        const QPointF at = moved;
        QVERIFY2(at.x() > 10 && at.y() == 0, qPrintable(QString::number(at.x())));
        QTest::qWait(60);
        QCOMPARE(moved, at);
        tap(KEY_KP5);
        tap(KEY_KPMINUS); tap(KEY_KP5);
        tap(KEY_KPSLASH); tap(KEY_KPPLUS);
        QCOMPARE(take(), QStringList({ "m1+", "m1-", "m2+", "m2-", "m1+", "m1-", "m1+", "m1-" }));
        tap(KEY_KP0);
        QCOMPARE(take(), QStringList({ "m1+" }));
        tap(KEY_KPDOT);
        QCOMPARE(take(), QStringList({ "m1-" }));
        numLock = true;
        tap(KEY_KP6);
        QCOMPARE(take(), keys({ 77, -77 }));
    }
    void numLockWhileHeld()
    {
        a->key(KEY_KP6, true);
        numLock = true;
        a->key(KEY_KP6, false);                              // puszczenie należy do myszy
        QVERIFY(take().isEmpty());
        const QPointF at = moved;
        QTest::qWait(250);
        QCOMPARE(moved, at);
    }
    void pointerMode()
    {
        tap(KEY_LEFT);
        QCOMPARE(take(), keys({ 105, -105 }));
        a->setPointerMode(true);
        tap(KEY_LEFT);
        QVERIFY(take().isEmpty());
        QCOMPARE(moved, QPointF(-2, 0));
        tap(KEY_ENTER); tap(KEY_DELETE); tap(KEY_PAGEDOWN); tap(KEY_A);
        QCOMPARE(take(), QStringList({ "m1+", "m1-", "m2+", "m2-", "s-3", "30", "-30" }));
        a->key(KEY_LEFTMETA, true); tap(KEY_LEFT); a->key(KEY_LEFTMETA, false);          // skrót Kafla działa dalej
        QCOMPARE(take(), keys({ 125, 105, -105, -125 }));
        tap(KEY_LEFTCTRL); tap(KEY_ENTER);                   // Ctrl+klik
        QCOMPARE(take(), QStringList({ "29", "m1+", "m1-", "-29" }));
        tap(KEY_SPACE);
        tap(KEY_ESC);                                        // koniec trybu puszcza przeciągane
        QCOMPARE(take(), QStringList({ "m1+", "m1-" }));
        QVERIFY(!a->pointerMode());
        tap(KEY_ESC);
        QCOMPARE(take(), keys({ 1, -1 }));
    }
    void speed()
    {
        QCOMPARE(KeyAssist::speedAt(0.1, 800), 0.0);
        QVERIFY(KeyAssist::speedAt(0.5, 800) < KeyAssist::speedAt(1, 800));
        QCOMPARE(KeyAssist::speedAt(5, 800), 800.0);
    }
};
QTEST_GUILESS_MAIN(TestKeyAssist)
#include "tst_keyassist.moc"
