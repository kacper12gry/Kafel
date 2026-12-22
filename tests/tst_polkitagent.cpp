// Agent polkit bez polkitd: rozmowa z podstawionym pomocnikiem (skrypt), kolejka próśb, próby, anulowanie, wybór konta
#include "../src/polkitagent.h"

#include <QtTest>
#include <unistd.h>

class TestPolkitAgent : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    PolkitIdentityList m_me { { "unix-user", { { "uid", uint(getuid()) } } } };

    void helper(const QByteArray &body)
    {
        const QString p = m_dir.filePath("helper");
        QFile::remove(p);
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\nread cookie\necho \"$1 $cookie\" >> " + QFile::encodeName(m_dir.filePath("log")) + "\n" + body);
        f.close();
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        PolkitHelper::programPath = p;
    }
    static constexpr const char *kPassword = "echo 'PAM_PROMPT_ECHO_OFF Password: '\nread p\n[ \"$p\" = 'tajne hasło' ] && echo SUCCESS || echo FAILURE\n";

private slots:
    void initTestCase() { PolkitHelper::socketPath = m_dir.filePath("brak.socket"); }
    void unescape()
    {
        QCOMPARE(PolkitHelper::unescape("Has\\305\\202o: \\\"a\\\"\\n\\\\"), QStringLiteral("Hasło: \"a\"\n\\"));
        QCOMPARE(PolkitHelper::unescape("koniec\\"), QStringLiteral("koniec\\"));
    }
    void goodPassword()
    {
        helper(kPassword);
        PolkitAgent a;
        int done = 0; bool cancelled = true;
        a.begin("org.test", "Wiadomość", { { "polkit.subject-pid", QString::number(getpid()) }, { "command_line", "/bin/id" } }, "ciastko-1", m_me,
                [&](bool c) { ++done; cancelled = c; });
        QVERIFY(a.active());
        QVERIFY(a.program().startsWith("tst_polkitagent"));
        QCOMPARE(a.command(), QStringLiteral("/bin/id"));
        QTRY_COMPARE(a.prompt(), QStringLiteral("Hasło"));
        QVERIFY(!a.echo());
        a.submit(QStringLiteral("tajne hasło"));
        QVERIFY(a.busy());
        QTRY_COMPARE(done, 1);
        QVERIFY(!cancelled);
        QVERIFY(!a.active());
        QFile log(m_dir.filePath("log"));
        QVERIFY(log.open(QIODevice::ReadOnly));
        QVERIFY(log.readAll().endsWith(" ciastko-1\n"));
    }
    void threeAttempts()
    {
        helper(kPassword);
        PolkitAgent a;
        QSignalSpy bad(&a, &PolkitAgent::rejected);
        int done = 0;
        a.begin("org.test", "x", {}, "c", m_me, [&](bool c) { ++done; QVERIFY(!c); });
        for (int i = 1; i <= 3; ++i) {
            QTRY_COMPARE(a.prompt(), QStringLiteral("Hasło"));
            QCOMPARE(a.error(), i == 1 ? QString() : QStringLiteral("Nieprawidłowe hasło"));
            a.submit("zle");
            QTRY_COMPARE(bad.count(), i);
        }
        QCOMPARE(done, 1);
        QVERIFY(!a.active());
    }
    void failureWithoutPrompt()          // konto zablokowane: bez pętli, ponawia użytkownik
    {
        helper("echo 'PAM_ERROR_MSG Account locked'\necho FAILURE\n");
        PolkitAgent a;
        a.begin("org.test", "x", {}, "c", m_me, [](bool) {});
        QTRY_VERIFY(a.canRetry());
        QCOMPARE(a.error(), QStringLiteral("Account locked"));
        helper(kPassword);
        a.retry();
        QTRY_COMPARE(a.prompt(), QStringLiteral("Hasło"));
        a.cancel();
    }
    void fingerprintSucceedsAlone()      // sukces bez hasła
    {
        helper("echo 'PAM_TEXT_INFO Swipe finger'\nsleep 0.3\necho SUCCESS\n");
        PolkitAgent a;
        int done = 0;
        a.begin("org.test", "x", {}, "c", m_me, [&](bool c) { done += c ? 10 : 1; });
        QTRY_COMPARE(a.info(), QStringLiteral("Swipe finger"));
        QTRY_COMPARE(done, 1);
    }
    void helperDies()
    {
        helper("exit 1\n");
        PolkitAgent a;
        a.begin("org.test", "x", {}, "c", m_me, [](bool) {});
        QTRY_VERIFY(a.canRetry());
        a.cancel();
    }
    void queueAndCancel()
    {
        helper(kPassword);
        PolkitAgent a;
        QStringList order;
        for (const char *c : { "1", "2", "3" })
            a.begin(QStringLiteral("akcja") + c, "x", {}, c, m_me, [&order, c](bool x) { order << QString(c) + (x ? "-" : "+"); });
        QCOMPARE(a.actionId(), QStringLiteral("akcja1"));
        QVERIFY(a.cancelCookie("2"));
        QVERIFY(!a.cancelCookie("nieznane"));
        a.cancel();
        QCOMPARE(a.actionId(), QStringLiteral("akcja3"));
        QTRY_COMPARE(a.prompt(), QStringLiteral("Hasło"));
        a.submit(QStringLiteral("tajne hasło"));
        QTRY_VERIFY(!a.active());
        QCOMPARE(order, QStringList({ "2-", "1-", "3+" }));
    }
    void newlineInPassword()             // jeden wiersz odpowiedzi, nie dwa
    {
        helper(kPassword);
        PolkitAgent a;
        int done = 0;
        a.begin("org.test", "x", {}, "c", m_me, [&](bool) { ++done; });
        QTRY_COMPARE(a.prompt(), QStringLiteral("Hasło"));
        a.submit(QStringLiteral("tajne\n hasło"));
        QTRY_COMPARE(done, 1);
    }
    void users()
    {
        const PolkitIdentityList l { { "unix-user", { { "uid", 0u } } }, { "unix-user", { { "uid", uint(getuid()) } } }, { "unix-user", { { "uid", 0u } } },
                                     { "unix-user", { { "uid", 4000000u } } }, { "obce", {} } };
        const QVariantList u = PolkitAgent::usersFor(l, getuid());
        QCOMPARE(u.size(), getuid() == 0 ? 1 : 2);
        QCOMPARE(u.first().toMap().value("id").toInt(), int(getuid()));
        QVERIFY(PolkitAgent::usersFor({}, 1).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPolkitAgent)
#include "tst_polkitagent.moc"
