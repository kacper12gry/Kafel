// Autostart: lista wpisów i wyłączanie tylko w Kaflu (NotShowIn=Kafel), na katalogach tymczasowych
#include "../src/autostart.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestAutostart : public QObject
{
    Q_OBJECT
    QTemporaryDir m_tmp;
    QString sys() const { return m_tmp.path() + QStringLiteral("/etc/autostart"); }
    QString user() const { return m_tmp.path() + QStringLiteral("/home/autostart"); }

    void write(const QString &path, const QByteArray &content)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(content);
    }
    QByteArray read(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    Autostart::Entry find(const QString &file)
    {
        for (const Autostart::Entry &e : Autostart::entries())
            if (e.file == file) return e;
        return {};
    }

private slots:
    void init()
    {
        QDir(m_tmp.path()).removeRecursively();
        QDir().mkpath(m_tmp.path());
        qputenv("XDG_CONFIG_HOME", (m_tmp.path() + QStringLiteral("/home")).toUtf8());
        qputenv("XDG_CONFIG_DIRS", (m_tmp.path() + QStringLiteral("/etc")).toUtf8());
        QLocale::setDefault(QLocale(QStringLiteral("pl_PL")));
        write(sys() + "/zegar.desktop",
              "[Desktop Entry]\nType=Application\nName=Clock daemon\nName[pl]=Usługa zegara\nExec=/bin/true --daemon %U\n"
              "Icon=clock\nNotShowIn=GNOME;\n");
        write(sys() + "/gnome-only.desktop", "[Desktop Entry]\nType=Application\nName=G\nExec=/bin/true\nOnlyShowIn=GNOME;\n");
        write(sys() + "/brak.desktop", "[Desktop Entry]\nType=Application\nName=Brak\nExec=/nie/ma/takiego\n");
        write(sys() + "/tryexec.desktop", "[Desktop Entry]\nType=Application\nName=T\nTryExec=nie-ma-takiego-programu\nExec=/bin/true\n");
        write(m_tmp.path() + "/bin/xwaylandvideobridge", "#!/bin/sh\n");
        QFile::setPermissions(m_tmp.path() + "/bin/xwaylandvideobridge", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        write(sys() + "/mostek.desktop", "[Desktop Entry]\nType=Application\nName=Mostek\nExec=" + m_tmp.path().toUtf8() + "/bin/xwaylandvideobridge\n");
    }

    void listsOnlyRelevant()
    {
        QStringList files;
        for (const Autostart::Entry &e : Autostart::entries()) files << e.file;
        QCOMPARE(files, QStringList { "zegar.desktop" });     // bez GNOME-only, niezainstalowanych i mostka KDE
        const Autostart::Entry e = find("zegar.desktop");
        QCOMPARE(e.name, QStringLiteral("Usługa zegara"));
        QCOMPARE(e.exec, QStringLiteral("/bin/true --daemon"));
        QVERIFY(e.enabled);
        QVERIFY(!e.userEntry);
    }

    void disableOnlyInKafel()
    {
        const QByteArray before = read(sys() + "/zegar.desktop");
        QVERIFY(Autostart::setEnabled("zegar.desktop", false));
        QCOMPARE(read(sys() + "/zegar.desktop"), before);          // plik systemowy nietknięty
        const QByteArray copy = read(user() + "/zegar.desktop");
        QVERIFY(copy.contains("NotShowIn=GNOME;Kafel;"));
        QVERIFY(!copy.contains("Hidden"));                          // inne pulpity dalej go uruchamiają
        QVERIFY(!find("zegar.desktop").enabled);
        QVERIFY(Autostart::setEnabled("zegar.desktop", true));
        QVERIFY(!QFile::exists(user() + "/zegar.desktop"));         // kopia taka jak systemowa – usunięta
        QVERIFY(find("zegar.desktop").enabled);
    }

    void userEntryKeepsOtherKeys()
    {
        write(user() + "/moj.desktop", "[Desktop Entry]\nType=Application\nName=Mój\nExec=/bin/true\nX-Moje=1\n\n[Desktop Action a]\nName=A\n");
        QVERIFY(find("moj.desktop").userEntry);
        QVERIFY(Autostart::setEnabled("moj.desktop", false));
        QByteArray c = read(user() + "/moj.desktop");
        QVERIFY(c.contains("NotShowIn=Kafel;"));
        QVERIFY(c.indexOf("NotShowIn") < c.indexOf("[Desktop Action a]"));   // klucz w sekcji [Desktop Entry]
        QVERIFY(c.contains("X-Moje=1"));
        QVERIFY(Autostart::setEnabled("moj.desktop", true));
        c = read(user() + "/moj.desktop");                         // własny wpis zostaje (bez pliku systemowego)
        QVERIFY(!c.contains("NotShowIn"));
        QVERIFY(find("moj.desktop").enabled);
    }

    void hiddenEverywhereEnabledOnlyForKafel()
    {
        write(user() + "/zegar.desktop", read(sys() + "/zegar.desktop") + "Hidden=true\n");   // wyłączony np. w Plasmie
        Autostart::Entry e = find("zegar.desktop");
        QVERIFY(e.hiddenEverywhere);
        QVERIFY(!e.enabled);
        QVERIFY(Autostart::setEnabled("zegar.desktop", true));
        const QByteArray c = read(user() + "/zegar.desktop");
        QVERIFY(!c.contains("Hidden"));
        QVERIFY(c.contains("OnlyShowIn=Kafel;"));                   // w Plasmie dalej wyłączony
        e = find("zegar.desktop");
        QVERIFY(e.enabled);
        QVERIFY(!e.hiddenEverywhere);
    }

    void systemdStartsIt()
    {
        const QString etc = m_tmp.path() + "/u-etc", usr = m_tmp.path() + "/u-usr";
        qputenv("KAFEL_UNIT_DIRS", (etc + ":" + usr).toUtf8());
        const auto link = [&](const QString &dir, const QString &unit) { QDir().mkpath(dir); QVERIFY(QFile::link("../" + unit, dir + "/" + unit)); };
        write(usr + "/push.service", "[Service]\nExecStart=-/usr/bin/true --x\n");
        write(usr + "/inna.service", "[Service]\nExecStart=/bin/false\n");             // nikt jej nie włącza w Kaflu
        link(usr + "/graphical-session.target.wants", "push.service");
        write(sys() + "/push.desktop", "[Desktop Entry]\nType=Application\nName=P\nExec=true\nX-systemd-skip=true\n");
        write(sys() + "/inna.desktop", "[Desktop Entry]\nType=Application\nName=I\nExec=/bin/false\nX-systemd-skip=true\n");
        QVERIFY(find("push.desktop").systemd);
        QVERIFY(!find("inna.desktop").systemd && find("inna.desktop").enabled);
        QVERIFY(!find("zegar.desktop").systemd);                    // ten sam program, ale wpis bez X-systemd-skip
        QDir().mkpath(etc);
        QVERIFY(QFile::link("/dev/null", etc + "/push.service"));  // zamaskowana: systemd jej nie uruchomi
        QVERIFY(!find("push.desktop").systemd);
        qunsetenv("KAFEL_UNIT_DIRS");
    }

    // polecenie do uruchomienia: cudzysłowy, %% i nazwa jak w specyfikacji (wcześniej ginęły odstępy w cudzysłowach)
    void commandWords()
    {
        write(sys() + "/slowa.desktop", "[Desktop Entry]\nType=Application\nName=Moje słowa\nExec=/bin/sh -c \"echo  'a  b' 5%%\" %c %U\n");
        const Autostart::Entry e = find("slowa.desktop");
        QCOMPARE(e.command, QStringList({ "/bin/sh", "-c", "echo  'a  b' 5%", "Moje słowa" }));
        write(sys() + "/slowa.desktop", "[Desktop Entry]\nType=Application\nName=W\nExec=\"/bin/true\" x\n");
        QCOMPARE(find("slowa.desktop").command.value(0), QStringLiteral("/bin/true"));
    }

    void rejectsBadNames()
    {
        QVERIFY(!Autostart::setEnabled("../zegar.desktop", false));
        QVERIFY(!Autostart::setEnabled("nie-ma.desktop", false));
    }
};

QTEST_GUILESS_MAIN(TestAutostart)
#include "tst_autostart.moc"
