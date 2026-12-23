// Zapis otwartych okien między logowaniami: prawa pliku, jednorazowy odczyt, uszkodzony plik; ustawienie w system.json
#include "../src/sessionstore.h"
#include "../src/sysconfig.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestSessionStore : public QObject
{
    Q_OBJECT
    QTemporaryDir m_tmp;

private slots:
    void initTestCase()
    {
        qputenv("HOME", m_tmp.path().toUtf8());
        qputenv("XDG_STATE_HOME", (m_tmp.path() + "/state").toUtf8());
        qputenv("XDG_CONFIG_HOME", (m_tmp.path() + "/config").toUtf8());
    }
    void savedOnceForOwner()
    {
        SessionStore s;
        QVERIFY(s.take().isEmpty());
        const QVariantMap state { { "workspace", 1 }, { "windows", QVariantList { QVariantMap { { "app", "foot" }, { "order", 0 } } } } };
        QVERIFY(s.save(state));
        QVERIFY(SessionStore::path().startsWith(m_tmp.path()));
        QVERIFY(!(QFile::permissions(SessionStore::path()) & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther)));
        const QVariantMap back = s.take();
        QCOMPARE(back.value("workspace").toInt(), 1);
        QCOMPARE(back.value("windows").toList().value(0).toMap().value("app").toString(), QString("foot"));
        QVERIFY(!QFile::exists(SessionStore::path()));      // awaria w trakcie przywracania nie powtórzy się przy następnym logowaniu
        QVERIFY(s.take().isEmpty());
    }
    void brokenFile()
    {
        SessionStore s;
        QFile f(SessionStore::path());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"windows\": [");
        f.close();
        QVERIFY(s.take().isEmpty());
        QVERIFY(s.save({ { "workspace", 0 } }));
        s.clear();
        QVERIFY(!QFile::exists(SessionStore::path()));
    }
    void setting()
    {
        SystemConfig a;
        QVERIFY(!a.restoreWindows());
        QSignalSpy spy(&a, &SystemConfig::restoreWindowsChanged);
        SystemConfig b;                                      // Ustawienia to osobny proces: Kafel dowiaduje się z pliku
        b.setRestoreWindows(true);
        QTRY_VERIFY(a.restoreWindows());
        QCOMPARE(spy.count(), 1);
    }
};
QTEST_GUILESS_MAIN(TestSessionStore)
#include "tst_sessionstore.moc"
