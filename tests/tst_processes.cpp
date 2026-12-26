// Menedżer zadań: odczyt /proc, procesy jednego programu, sortowanie i kończenie prawdziwego procesu
#include "../src/processes.h"

#include <QProcess>
#include <QSignalSpy>
#include <QTest>

class TestProcesses : public QObject
{
    Q_OBJECT
    using P = Processes;
    static int find(P &m, int pid)
    {
        for (int i = 0; i < m.rowCount(); ++i) if (m.data(m.index(i), P::PidRole).toInt() == pid) return i;
        return -1;
    }

private slots:
    void stat()
    {
        P::Process p;
        QVERIFY(P::parseStat("77 (a) b (c d) S 5 77 77 0 -1 4194304 1 2 3 4 100 23 0 0 20 0 9 0 4242 1 2 3\n", &p));
        QCOMPARE(p.pid, 77); QCOMPARE(p.name, QStringLiteral("a) b (c d")); QCOMPARE(p.parent, 5);
        QCOMPARE(p.ticks, 123u); QCOMPARE(p.threads, 9); QCOMPARE(p.start, 4242u);
        for (const char *bad : { "", "77", "77 (x", "77 (x) S 1", ") 77 (" }) QVERIFY(!P::parseStat(bad, &p));
    }
    void totals()
    {
        P::Counters c;
        P::parseCpu("cpu  10 1 4 100 5 2 3 0 9 0\ncpu0 1 1 1 1 1 1 1 1 1 1\n", &c);
        QCOMPARE(c.busy, 20u); QCOMPARE(c.all, 125u);
        P::parseDisks("   8 0 sda 1 0 10 0 1 0 20 0 0 0 0\n   8 1 sda1 1 0 10 0 1 0 20 0 0 0 0\n   7 0 loop0 1 0 99 0 1 0 99 0 0 0 0\nzle\n", { "sda" }, &c);
        QCOMPARE(c.read, 5120u); QCOMPARE(c.written, 10240u);
        P::parseNetwork("Inter-| x\n face |b\n    lo: 9 0 0 0 0 0 0 0 9 0\nwlp1s0:700 1 0 0 0 0 0 0 30 1 0\n", { "wlp1s0" }, &c);
        QCOMPARE(c.down, 700u); QCOMPARE(c.up, 30u);
        P::Sample s;
        P::parseMemory("MemTotal: 1000 kB\nMemFree: 1 kB\nMemAvailable: 400 kB\nSwapTotal: 50 kB\nSwapFree: 20 kB\n", &s);
        QCOMPARE(s.memory, 600 * 1024); QCOMPARE(s.swap, 30 * 1024);
    }
    void programs()
    {
        QCOMPARE(P::groupOf("0::/user.slice/u.service/app.slice/app-Kafel-org.x.Y-12.scope/tab\n"), QStringLiteral("app-Kafel-org.x.Y-12.scope"));
        QCOMPARE(P::groupOf("0::/user.slice/session-2.scope\n"), QString());
        QHash<int, P::Process> l;
        const auto add = [&l](int pid, int parent, const char *group) { P::Process p; p.pid = pid; p.parent = parent; p.group = QLatin1String(group); l.insert(pid, p); };
        add(10, 1, ""); add(11, 10, ""); add(12, 11, ""); add(13, 1, "app-a.scope"); add(14, 1, "app-a.scope"); add(15, 14, ""); add(20, 20, "");
        QCOMPARE(P::family(l, 10), (QSet<int> { 10, 11, 12 }));
        QCOMPARE(P::family(l, 13), (QSet<int> { 13, 14 }));
        QCOMPARE(P::family(l, 20), (QSet<int> { 20 }));
        QVERIFY(P::family(l, 99).isEmpty());
    }
    void live()
    {
        P m;
        QProcess busy, stubborn;
        busy.start(QStringLiteral("sh"), { "-c", "while :; do :; done" });
        stubborn.start(QStringLiteral("sh"), { "-c", "trap '' TERM; echo gotowe; while :; do sleep 0.2; done" });
        QVERIFY(busy.waitForStarted() && stubborn.waitForReadyRead());
        QSignalSpy sampled(&m, &P::sampled);
        m.setActive(true);
        QTRY_VERIFY_WITH_TIMEOUT(sampled.size() >= 3, 8000);
        const int row = find(m, int(busy.processId()));
        QVERIFY(row >= 0);
        QVERIFY(m.data(m.index(row), P::CpuRole).toDouble() > 0.3 / QThread::idealThreadCount());
        QVERIFY(m.data(m.index(row), P::OwnRole).toBool());
        QVERIFY(m.totals()["cpu"].toDouble() > 0 && m.totals()["memory"].toDouble() > 1e7);
        QVERIFY(!m.history()["cpu"].toList().isEmpty());
        QVERIFY(m.usage(int(QCoreApplication::applicationPid()))["count"].toInt() >= 3);
        for (int i = 1; i < m.rowCount(); ++i) QVERIFY(m.data(m.index(i - 1), P::CpuRole).toDouble() >= m.data(m.index(i), P::CpuRole).toDouble());
        m.sortBy(QStringLiteral("pid"));
        for (int i = 1; i < m.rowCount(); ++i) QVERIFY(m.data(m.index(i - 1), P::PidRole).toInt() < m.data(m.index(i), P::PidRole).toInt());
        m.sortBy(QStringLiteral("pid"));
        QVERIFY(m.data(m.index(0), P::PidRole).toInt() > m.data(m.index(1), P::PidRole).toInt());
        m.setFilter(QStringLiteral("while :"));
        QVERIFY(m.rowCount() >= 2 && find(m, int(busy.processId())) >= 0);
        m.setFilter(QStringLiteral("nie ma takiego procesu"));
        QCOMPARE(m.rowCount(), 0);
        m.setFilter({});

        const int pid = int(busy.processId()), hard = int(stubborn.processId());
        const double start = m.data(m.index(find(m, pid)), P::StartRole).toDouble(), hardStart = m.data(m.index(find(m, hard)), P::StartRole).toDouble();
        QVERIFY(!m.end(pid, start + 1, true));                      // ten numer ma już inny proces
        QVERIFY(!m.end(int(QCoreApplication::applicationPid()), 0, true) && !m.end(1, 0, true));
        QVERIFY(m.alive(pid, start));
        QVERIFY(m.end(pid, start, false) && busy.waitForFinished(3000));
        QVERIFY(!m.alive(pid, start));
        QVERIFY(m.end(hard, hardStart, false) && !stubborn.waitForFinished(600));
        QVERIFY(m.end(hard, hardStart, true) && stubborn.waitForFinished(3000));
        QTRY_VERIFY_WITH_TIMEOUT(find(m, pid) < 0, 5000);
        m.setActive(false);
        QCOMPARE(m.rowCount(), 0);
        QVERIFY(m.totals().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestProcesses)
#include "tst_processes.moc"
