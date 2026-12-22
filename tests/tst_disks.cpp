// Nośniki: co z obiektów UDisks2 trafia na listę, jak kończy się wysuwanie, kto trzyma pliki
#include "../src/disks.h"

#include <QtTest>
#include <unistd.h>

static const QString S = QStringLiteral("org.freedesktop.UDisks2.");
static const QString R = QStringLiteral("/org/freedesktop/UDisks2/");
static QVariant obj(const QString &p) { return QVariant::fromValue(QDBusObjectPath(p)); }

class TestDisks : public QObject
{
    Q_OBJECT
    DiskObjects o;
    void drive(const QString &id, QVariantMap p)
    {
        p.insert(QStringLiteral("CanPowerOff"), p.value(QStringLiteral("CanPowerOff"), true));
        o[QDBusObjectPath(R + "drives/" + id)][S + "Drive"] = p;
    }
    void block(const QString &id, const QString &drv, QVariantMap p, const QByteArrayList *mounts)
    {
        p.insert(QStringLiteral("Drive"), obj(drv.isEmpty() ? QStringLiteral("/") : R + "drives/" + drv));
        if (!p.contains("CryptoBackingDevice")) p.insert(QStringLiteral("CryptoBackingDevice"), obj(QStringLiteral("/")));
        DiskInterfaces &i = o[QDBusObjectPath(R + "block_devices/" + id)];
        i[S + "Block"] = p;
        if (mounts) i[S + "Filesystem"] = { { "MountPoints", QVariant::fromValue(*mounts) } };
    }
private slots:
    void init() { o.clear(); }
    void pendrive()
    {
        const QByteArrayList none, at { QByteArray("/run/media/u/Zdj\xc4\x99" "cia\0", 23) };
        drive("k", { { "Vendor", "Kingston" }, { "Model", "DataTraveler" }, { "MediaRemovable", true }, { "Ejectable", true }, { "ConnectionBus", "usb" } });
        block("sda", "k", { { "Size", 64000000000ull } }, nullptr);         // tablica partycji
        block("sda1", "k", { { "IdLabel", "Zdjęcia" }, { "Size", 63000000000ull } }, &at);
        block("sda2", "k", { { "Size", 500000000ull } }, &none);
        block("sda3", "k", { { "HintIgnore", true } }, &none);
        const auto l = Disks::parse(o);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].name, QStringLiteral("Kingston DataTraveler"));
        QCOMPARE(l[0].kind, QStringLiteral("usb"));
        QCOMPARE(l[0].finish, QStringLiteral("PowerOff"));
        QCOMPARE(l[0].volumes.size(), 2);
        QCOMPARE(l[0].volumes[0].label, QStringLiteral("Zdjęcia"));
        QCOMPARE(l[0].volumes[0].mounts, QStringList(QStringLiteral("/run/media/u/Zdjęcia")));
        QCOMPARE(l[0].volumes[1].label, QStringLiteral("Pendrive 500 MB"));
        QCOMPARE(l[0].mounted, QStringList(R + "block_devices/sda1"));
    }
    void builtInIsHidden()
    {
        const QByteArrayList none;
        drive("nvme", { { "Model", "WD" } });
        block("nvme0n1p1", "nvme", { { "HintSystem", true } }, &none);
        block("loop0", "", {}, &none);
        QVERIFY(Disks::parse(o).isEmpty());
    }
    void encrypted()
    {
        const QByteArrayList at { "/run/media/u/Tajne" };
        drive("k", { { "MediaRemovable", true } });
        const QString sdb = R + "block_devices/sdb";
        block("sdb", "k", { { "Size", 1000ull } }, nullptr);
        o[QDBusObjectPath(sdb)][S + "Encrypted"] = { { "CleartextDevice", obj("/") } };
        auto l = Disks::parse(o);
        QCOMPARE(l.size(), 1);
        QVERIFY(l[0].volumes[0].locked);
        QVERIFY(l[0].unlocked.isEmpty());
        // po odblokowaniu: zamiast zamkniętego – zawartość (HintSystem, bez Drive), a przy wysuwaniu trzeba go zamknąć
        o[QDBusObjectPath(sdb)][S + "Encrypted"] = { { "CleartextDevice", obj(R + "block_devices/dm_2d0") } };
        block("dm_2d0", "", { { "HintSystem", true }, { "IdLabel", "Tajne" }, { "CryptoBackingDevice", obj(sdb) } }, &at);
        l = Disks::parse(o);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].volumes.size(), 1);
        QCOMPARE(l[0].volumes[0].label, QStringLiteral("Tajne"));
        QVERIFY(!l[0].volumes[0].locked);
        QCOMPARE(l[0].unlocked, QStringList(sdb));
        QCOMPARE(l[0].mounted, QStringList(R + "block_devices/dm_2d0"));
    }
    void finishStep()
    {
        const QByteArrayList none;
        drive("cd", { { "Optical", true }, { "Ejectable", true } }); block("sr0", "cd", {}, &none);
        drive("sd", { { "ConnectionBus", "sdio" } }); block("mmcblk0", "sd", {}, &none);
        // czytnik z dwoma gniazdami: wyłączenie zabrałoby też drugą kartę
        drive("r1", { { "SiblingId", "/usb1" }, { "MediaRemovable", true }, { "Ejectable", true } }); block("sdc", "r1", {}, &none);
        drive("r2", { { "SiblingId", "/usb1" }, { "MediaRemovable", true }, { "Ejectable", true } });
        drive("hdd", { { "ConnectionBus", "usb" } }); block("sde", "hdd", {}, &none);
        QMap<QString, QString> f, k;
        for (const auto &d : Disks::parse(o)) { f[d.id.section('/', -1)] = d.finish; k[d.id.section('/', -1)] = d.kind; }
        QCOMPARE(f, (QMap<QString, QString>{ { "cd", "Eject" }, { "sd", "" }, { "r1", "Eject" }, { "hdd", "PowerOff" } }));
        QCOMPARE(k, (QMap<QString, QString>{ { "cd", "optical" }, { "sd", "card" }, { "r1", "usb" }, { "hdd", "disk" } }));
    }
    void sizes()
    {
        QCOMPARE(Disks::sizeText(0), QStringLiteral("0 B"));
        QCOMPARE(Disks::sizeText(999600), QStringLiteral("1 MB"));
        QCOMPARE(Disks::sizeText(4500000000ull), QStringLiteral("4,5 GB"));
        QCOMPARE(Disks::sizeText(64000000000ull), QStringLiteral("64 GB"));
    }
    void users()
    {
        QTemporaryDir proc;
        const auto process = [&](const QString &pid, const QString &name, const QByteArray &cwd, const QByteArray &fd) {
            QDir(proc.path()).mkpath(pid + "/fd");
            const QByteArray d = QFile::encodeName(proc.filePath(pid));
            QVERIFY(::symlink(cwd.constData(), (d + "/cwd").constData()) == 0);
            QVERIFY(::symlink(fd.constData(), (d + "/fd/3").constData()) == 0);
            QFile f(proc.filePath(pid + "/comm")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(name.toUtf8() + "\n");
        };
        process("10", "dolphin", "/m/USB", "/dev/null");
        process("11", "mpv", "/home", "/m/USB/film.mkv");
        process("12", "obcy", "/m/USB2", "/m/USB2/x");
        QStringList u = Disks::usersOf("/m/USB", proc.path());
        u.sort();
        QCOMPARE(u, QStringList({ "dolphin", "mpv" }));
    }
};

QTEST_GUILESS_MAIN(TestDisks)
#include "tst_disks.moc"
