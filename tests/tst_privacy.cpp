// Prywatność: pliki uprawnień Flatpaka (metadata + overrides), zapis zgód portalu, kto trzyma kamerę. Na żywo: scripts/test-vm.sh privacy.
#include "../src/camerawatch.h"
#include "../src/flatpakaccess.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <unistd.h>

class TestPrivacy : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QString user() const { return m_dir.path() + "/user"; }
    QString system() const { return m_dir.path() + "/system"; }
    static void put(const QString &path, const QByteArray &text)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write(text);
    }
    static QByteArray get(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(brak)"); }
    static bool on(const FlatpakAccess &a, const QString &id, const QString &key, const char *what = "on")
    {
        for (const QVariant &v : a.permissions(id)) if (v.toMap().value("key") == key) return v.toMap().value(what).toBool();
        return false;
    }
private slots:
    void initTestCase()
    {
        qputenv("FLATPAK_USER_DIR", user().toUtf8()); qputenv("FLATPAK_SYSTEM_DIR", system().toUtf8());
        const QByteArray meta = "[Application]\nname=org.a.A\n\n[Context]\nshared=ipc;network;\nsockets=x11;pulseaudio;\ndevices=all;\nfilesystems=host:ro;xdg-download;!xdg-music;\n";
        put(system() + "/app/org.a.A/current/active/metadata", meta);
        put(user() + "/app/org.b.B/current/active/metadata", "[Context]\nshared=ipc;\n");
        QDir().mkpath(system() + "/app/org.gone.Gone");
    }
    void cleanup() { QDir(user() + "/overrides").removeRecursively(); QDir(system() + "/overrides").removeRecursively(); }

    void lists()
    {
        FlatpakAccess a;
        a.refresh();
        QCOMPARE(a.apps().size(), 2);                                   // bez pustego katalogu po odinstalowanym
        QCOMPARE(a.apps().at(0).toMap().value("summary").toString(), QString("Sieć, dźwięk i mikrofon, kamera i inne urządzenia, wszystkie pliki"));
        QCOMPARE(a.apps().at(1).toMap().value("summary").toString(), QString("Bez stałych uprawnień"));
        QCOMPARE(a.folders("org.a.A"), QStringList{ "xdg-download" });
        QVERIFY(a.permissions("../org.a.A").isEmpty());
        QVERIFY(!a.set("org.nie.ma", "network", true));
    }

    void switches()
    {
        FlatpakAccess a;
        const QString f = user() + "/overrides/org.a.A";
        QVERIFY(on(a, "org.a.A", "network") && !on(a, "org.a.A", "network", "changed"));
        QVERIFY(a.set("org.a.A", "network", false));
        QCOMPARE(get(f), QByteArray("[Context]\nshared=!network;\n"));
        QVERIFY(!on(a, "org.a.A", "network") && on(a, "org.a.A", "network", "changed"));
        QVERIFY(a.set("org.a.A", "files", false) && !on(a, "org.a.A", "files"));
        QVERIFY(a.set("org.a.A", "network", true));                     // jak u wydawcy – wpis znika
        QCOMPARE(get(f), QByteArray("[Context]\nfilesystems=!host;\n"));
        QVERIFY(a.set("org.a.A", "files", true));
        QVERIFY(!QFile::exists(f));
        QVERIFY(a.set("org.b.B", "devices", true) && on(a, "org.b.B", "devices"));
    }

    void foreign()      // wpisy Flatseala i użytkownika zostają nietknięte
    {
        FlatpakAccess a;
        const QString f = user() + "/overrides/org.a.A";
        const QByteArray mine = "# moje\n[Context]\nfilesystems=~/.themes;!host:reset;\nsockets=!x11;\n\n[Environment]\nGTK_THEME=x;y\n";
        put(f, mine);
        QVERIFY(!on(a, "org.a.A", "files"));
        QVERIFY(a.set("org.a.A", "sound", false));
        QCOMPARE(get(f), QByteArray(mine).replace("sockets=!x11;", "sockets=!x11;!pulseaudio;"));
        QVERIFY(a.set("org.a.A", "home", true));
        QVERIFY(on(a, "org.a.A", "home"));
        QVERIFY(a.reset("org.a.A"));
        QCOMPARE(get(f), QByteArray(mine).replace("!host:reset;", ""));
    }

    void layers()       // zmiana dla wszystkich programów i administratora też się liczy
    {
        FlatpakAccess a;
        put(system() + "/overrides/org.a.A", "[Context]\nshared=!network;\n");
        QVERIFY(!on(a, "org.a.A", "network") && !on(a, "org.a.A", "network", "changed"));
        put(user() + "/overrides/global", "[Context]\nshared=network;\n");
        QVERIFY(on(a, "org.a.A", "network") && on(a, "org.b.B", "network"));
        QVERIFY(a.set("org.b.B", "network", false) && !on(a, "org.b.B", "network"));
        QCOMPARE(get(user() + "/overrides/global"), QByteArray("[Context]\nshared=network;\n"));
    }

    void consents()
    {
        QCOMPARE(FlatpakAccess::consentState("camera", {}), QString("ask"));
        QCOMPARE(FlatpakAccess::consentState("camera", { "yes" }), QString("allow"));
        QCOMPARE(FlatpakAccess::consentState("camera", { "no" }), QString("deny"));
        QCOMPARE(FlatpakAccess::consentState("location", { "NONE", "0" }), QString("deny"));
        QCOMPARE(FlatpakAccess::consentState("location", { "CITY", "17" }), QString("allow"));
    }

    void cameraHolders()
    {
        const QString proc = m_dir.path() + "/proc";
        const auto process = [&](const QString &pid, const char *comm, const char *cgroup, const char *target) {
            put(proc + "/" + pid + "/comm", QByteArray(comm) + "\n"); put(proc + "/" + pid + "/cgroup", cgroup);
            QDir().mkpath(proc + "/" + pid + "/fd");
            QCOMPARE(::symlink(target, QFile::encodeName(proc + "/" + pid + "/fd/7").constData()), 0);
        };
        process("10", "chrome", "0::/user.slice/app.slice/app-flatpak-com.google.Chrome-4711.scope\n", "/dev/video0");
        process("11", "pipewire", "0::/user.slice/session.slice/pipewire.service\n", "/dev/video0");
        process("12", "ffmpeg", "0::/user.slice/session-2.scope\n", "/dev/video2");
        process("13", "mpv", "0::/user.slice/app.slice/app-mpv-1.scope\n", "/dev/null");
        process("14", "guvcview", "0::/user.slice/app.slice/app-org.kde.konsole-55.scope\n", "/dev/video0");
        QCOMPARE(CameraWatch::holders(proc), (QStringList{ "com.google.Chrome", "ffmpeg", "guvcview" }));
        QCOMPARE(CameraWatch::appFromCgroup("0::/a/app-KDE-org.kde.kamoso@12ab.service\n"), QString("org.kde.kamoso"));
        QCOMPARE(CameraWatch::appFromCgroup("0::/a/app-gnome-org.gnome.Snapshot-99.scope\n"), QString("org.gnome.Snapshot"));
        QCOMPARE(CameraWatch::appFromCgroup("0::/a/app-Kafel-moj\\x2dprogram-77.scope\n"), QString("moj-program"));
        QCOMPARE(CameraWatch::appFromCgroup("0::/user.slice/session-2.scope\n"), QString());
    }
};
QTEST_GUILESS_MAIN(TestPrivacy)
#include "tst_privacy.moc"
