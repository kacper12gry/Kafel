// Które klawisze bierze czytnik ekranu (src/readerkeys.*): modyfikator, podwójne naciśnięcie, pojedyncze skróty, hasło.
#include "../src/readerkeys.h"
#include <QtTest>

namespace { constexpr uint Caps = 0xffe5, Shift = 0xffe1, Up = 0xff52; }

class TestReaderKeys : public QObject
{
    Q_OBJECT
    ReaderKeys k;
    QStringList sent;
    qint64 now = 10000;
    bool press(uint sym, uint state = 0, bool repeat = false) { return k.key({ sym & 0xff, sym, state, sym < 0x100 ? sym : 0, true, repeat }, now); }
    bool release(uint sym) { return k.key({ sym & 0xff, sym, 0, 0, false, false }, now); }
    QStringList take() { return std::exchange(sent, {}); }
private slots:
    void init()
    {
        k = ReaderKeys();
        k.send = [this](const QString &c, const ReaderKeys::Event &e) { sent << c + (e.pressed ? '+' : '-') + QString::number(e.sym, 16); };
        k.client("a").modifiers = { Caps };
        sent.clear(); now += 10000;
    }
    void nobody() { k.remove("a"); QVERIFY(!press('a')); QVERIFY(take().isEmpty()); QVERIFY(k.idle()); }
    void command()
    {
        QVERIFY(press(Caps)); QVERIFY(press('h')); QVERIFY(press('h', 0, true));        // powtarzanie też jest czytnika
        QVERIFY(release(Caps)); QVERIFY(release('h'));                                  // litera puszczona po modyfikatorze
        QCOMPARE(take(), QStringList({ "a+ffe5", "a+68", "a+68", "a-ffe5", "a-68" }));
        QVERIFY(!press('h')); QVERIFY(!release('h'));
        QVERIFY(take().isEmpty());                                                     // bez WatchKeyboard zwykłych nie widzi
    }
    void doublePress()
    {
        QVERIFY(press(Caps)); QVERIFY(release(Caps)); now += 200;
        QVERIFY(!press(Caps)); QVERIFY(!release(Caps)); now += 200;
        QVERIFY(press(Caps)); QVERIFY(release(Caps)); now += 1000;                      // trzecie to znów pierwsze
        QVERIFY(press(Caps)); release(Caps);
    }
    void quickCommands()                     // dwa polecenia pod rząd to nie podwójne naciśnięcie
    {
        press(Caps); press('h'); release('h'); release(Caps); now += 100;
        QVERIFY(press(Caps)); QVERIFY(press('t'));
    }
    void strokes()
    {
        k.client("a").strokes = { { Up, 4 } };
        QVERIFY(!press(Up)); QVERIFY(!release(Up)); QVERIFY(press(Up, 4)); QVERIFY(release(Up));
        k.client("a").grabAll = true;
        QVERIFY(press('x')); QVERIFY(release('x'));
    }
    void watch()
    {
        k.client("a").watchAll = true; k.client("b");
        QVERIFY(!press('x')); QVERIFY(!release('x'));
        QCOMPARE(take(), QStringList({ "a+78", "a-78" }));
    }
    void password()
    {
        auto &c = k.client("a"); c.watchAll = true; c.grabAll = true; c.strokes = { { 'x', 0 } };
        k.setSecret(true);
        for (uint s : { uint('x'), uint('1'), uint(0xff08), uint(0xff0d) }) { QVERIFY(!press(s)); QVERIFY(!release(s)); }
        QVERIFY(take().isEmpty());
        QVERIFY(!press(Shift)); QVERIFY(!release(Shift));
        QVERIFY(press(Caps)); QVERIFY(press('t')); release('t'); release(Caps);          // polecenia działają
        QCOMPARE(take(), QStringList({ "a+ffe1", "a-ffe1", "a+ffe5", "a+74", "a-74", "a-ffe5" }));
        k.setSecret(false);
        QVERIFY(press('x'));
    }
    void clientGone()
    {
        press(Caps); k.remove("a");
        QVERIFY(!press('h')); QVERIFY(!release(Caps));
    }
};
QTEST_GUILESS_MAIN(TestReaderKeys)
#include "tst_readerkeys.moc"
