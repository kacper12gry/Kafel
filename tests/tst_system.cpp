// Miejsce na dysku, aktualizacje, kursory i migawka wspólnych ustawień. Prawdziwy PackageKit i kursor sprzętowy: scripts/test-vm.sh system.
#include "../src/cursortheme.h"
#include "../src/sharedconfig.h"
#include "../src/storageusage.h"
#include "../src/sysinfo.h"
#include "../src/updatewatch.h"

#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>
#include <unistd.h>

class TestSystem : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    static void put(const QString &path, const QByteArray &data)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write(data); f.flush(); ::fsync(f.handle());
    }
    static QByteArray get(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(brak)"); }
    static QByteArray random(int kib) { QByteArray b(kib * 1024, 0); quint32 x = 7; for (char &c : b) { x = x * 1664525 + 1013904223; c = char(x >> 24); } return b; }
    static quint64 size(const QList<StorageUsage::Place> &l, const QString &name) { for (const auto &p : l) if (p.name == name) return p.size; return 0; }
    static QByteArray xcursor(const QList<int> &sizes)
    {
        QByteArray out;
        QDataStream s(&out, QIODevice::WriteOnly);
        s.setByteOrder(QDataStream::LittleEndian);
        out = "";
        s.writeRawData("Xcur", 4); s << quint32(16) << quint32(0x10000) << quint32(sizes.size());
        quint32 pos = 16 + 12 * quint32(sizes.size());
        for (int n : sizes) { s << quint32(0xfffd0002) << quint32(n) << pos; pos += 36 + quint32(n * n * 4); }
        for (int n : sizes) { s << quint32(36) << quint32(0xfffd0002) << quint32(n) << quint32(1) << quint32(n) << quint32(n) << quint32(1) << quint32(2) << quint32(0); for (int i = 0; i < n * n; ++i) s << quint32(0xff112233); }
        return out;
    }
private slots:
    void initTestCase()
    {
        for (const char *v : { "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME", "HOME" }) qputenv(v, QFile::encodeName(m_dir.path() + "/" + QString::fromLatin1(v).toLower()));
        qputenv("XDG_DATA_DIRS", QFile::encodeName(m_dir.path() + "/share"));
        qputenv("PATH", "/nie/ma");             // bez gsettings i narzędzi KDE: test nie może ruszyć prawdziwych ustawień
        qunsetenv("XCURSOR_THEME"); qunsetenv("XCURSOR_SIZE");
    }

    void home()
    {
        const QString h = m_dir.path() + "/dom";
        put(h + "/Dokumenty/a", random(300)); put(h + "/Projekt/b", random(200)); put(h + "/.config/c", random(100)); put(h + "/.local/share/Trash/files/d", random(400)); put(h + "/luz", random(50));
        QCOMPARE(::link(QFile::encodeName(h + "/Projekt/b").constData(), QFile::encodeName(h + "/Projekt/b2").constData()), 0);
        QCOMPARE(::symlink("/usr", QFile::encodeName(h + "/Projekt/usr").constData()), 0);
        auto stop = std::make_shared<std::atomic_bool>(false);
        const auto l = StorageUsage::measureHome(h, { { "folder", "Dokumenty", h + "/Dokumenty" }, { "trash", "Kosz", h + "/.local/share/Trash" } }, stop);
        const auto near = [&](const QString &name, int kib) { const quint64 s = size(l, name); return s >= quint64(kib) * 1024 && s < quint64(kib + 40) * 1024; };
        QVERIFY2(near("Dokumenty", 300), qPrintable(QString::number(size(l, "Dokumenty"))));
        QVERIFY(near("Kosz", 400));
        QVERIFY(near("Projekt", 200));          // twarde dowiązanie raz, dowiązanie symboliczne nie prowadzi dalej
        QVERIFY(near("Ustawienia i dane pozostałych programów", 100));
        QVERIFY(near("Pliki bezpośrednio w katalogu domowym", 50));
        const QVariantList items = StorageUsage::measureFolder(h, stop);
        QCOMPARE(items.at(0).toMap().value("name").toString(), QString(".local"));
        *stop = true;
        QCOMPARE(size(StorageUsage::measureHome(h, {}, stop), "Projekt"), quint64(0));
    }

    void trash()
    {
        const QString t = m_dir.path() + "/kosz/Trash", outside = m_dir.path() + "/kosz/wazne";
        put(outside + "/plik", "x"); put(t + "/files/a b", "1"); put(t + "/info/a b.trashinfo", "2"); put(t + "/files/kat/gleboko/c", "3");
        QCOMPARE(::symlink(QFile::encodeName(outside).constData(), QFile::encodeName(t + "/files/link").constData()), 0);
        QCOMPARE(::chmod(QFile::encodeName(t + "/files/kat/gleboko").constData(), 0555), 0);
        QVERIFY(StorageUsage::clearTrash(t));
        QVERIFY(QDir(t + "/files").isEmpty(QDir::AllEntries | QDir::System | QDir::Hidden | QDir::NoDotAndDotDot) && QDir(t + "/info").isEmpty());
        QCOMPARE(get(outside + "/plik"), QByteArray("x"));
        // kosz podmieniony na dowiązanie: nic nie usuwamy
        QCOMPARE(::symlink(QFile::encodeName(m_dir.path() + "/kosz").constData(), QFile::encodeName(m_dir.path() + "/zly").constData()), 0);
        put(m_dir.path() + "/kosz/files/z", "z");
        QVERIFY(StorageUsage::clearTrash(m_dir.path() + "/zly"));
        QCOMPARE(get(m_dir.path() + "/kosz/files/z"), QByteArray("z"));
    }

    void updates()
    {
        const QVariantMap p = Updates::parsePackage(8, "openssl;1:3.5.1-2.fc44;x86_64;updates", "Biblioteka");
        QCOMPARE(p.value("name").toString(), QString("openssl"));
        QCOMPARE(p.value("version").toString(), QString("3.5.1-2.fc44"));
        QVERIFY(p.value("security").toBool());
        QVERIFY(Updates::parsePackage(9, "a;1;x;r", "").isEmpty() && Updates::parsePackage(5, "zepsute", "").isEmpty());
        const QVariantList a = Updates::parseApps("Discord\tcom.discordapp.Discord\t0.0.99\nMesa\torg.freedesktop.Platform.GL.default\t\n\n");
        QCOMPARE(a.size(), 2);
        QCOMPARE(a.at(0).toMap().value("version").toString(), QString("0.0.99"));
    }

    void updateNotice()
    {
        const auto pkg = [](const char *id, bool security) { return QVariant(QVariantMap{ { "id", id }, { "security", security } }); };
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const QVariantList plain{ pkg("a", false) }, urgent{ pkg("a", false), pkg("b", true) };
        QVERIFY(!UpdateWatch::worthTelling({}, {}, {}, now));
        QVERIFY(UpdateWatch::worthTelling(plain, {}, {}, now));                                      // pierwszy raz
        QVERIFY(!UpdateWatch::worthTelling(plain, {}, { now.addDays(-2), {} }, now));
        QVERIFY(UpdateWatch::worthTelling(plain, {}, { now.addDays(-7), {} }, now));
        QVERIFY(UpdateWatch::worthTelling(urgent, {}, { now.addDays(-1), {} }, now));                // nowa poprawka bezpieczeństwa
        QVERIFY(!UpdateWatch::worthTelling(urgent, {}, { now.addDays(-1), { "b" } }, now));
        QVERIFY(UpdateWatch::worthTelling({}, plain, { now.addDays(3), {} }, now));                  // zegar cofnięty
    }

    void cursors()
    {
        put(m_dir.path() + "/share/icons/Duzy/cursors/left_ptr", xcursor({ 24, 48, 96 }));
        put(m_dir.path() + "/share/icons/Duzy/index.theme", "[Icon Theme]\nName=Duży kursor\n");
        put(m_dir.path() + "/share/icons/Adwaita/cursors/default", xcursor({ 24 }));
        put(m_dir.path() + "/share/icons/Same ikony/index.theme", "[Icon Theme]\nName=x\n");
        QCOMPARE(CursorTheme::installed(), (QStringList{ "Adwaita", "Duzy" }));
        QCOMPARE(CursorTheme::title("Duzy"), QString("Duży kursor"));
        QCOMPARE(CursorTheme::name(), QString("Adwaita"));
        QVERIFY(CursorTheme::set("Duzy", 64) && CursorTheme::name() == "Duzy" && CursorTheme::baseSize() == 64);
        QVERIFY(!CursorTheme::set("Duzy", 64));
        QImage img; QPoint hot;
        QVERIFY(CursorTheme::load(Qt::ArrowCursor, 64, &img, &hot) && img.width() == 48 && hot == QPoint(1, 2));    // 96 px się nie zmieści
        CursorTheme::set("Nie ma takiego", 24);
        QCOMPARE(CursorTheme::name(), QString("Adwaita"));
    }

    // wybór tapety: ~/Obrazy z jednym poziomem podkatalogów, od najnowszego; wiele zrzutów ekranu nie wypycha nowego obrazu
    void images()
    {
        const QString d = QDir::homePath() + "/Obrazy/";
        const auto add = [&d](const QString &name, int minutesAgo) {
            put(d + name, "x");
            QFile f(d + name);
            QVERIFY(f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime::currentDateTime().addSecs(-60 * minutesAgo), QFileDevice::FileModificationTime));
        };
        for (int i = 0; i < 130; ++i) add(QString("Zrzuty/%1.png").arg(i), 100 + i);
        add("Nowa.JPG", 1); add("a/b/za gleboko.png", 0); add("stara.webp", 5000); add("notatka.txt", 0);
        QStringList own;
        for (const QVariant &v : SysInfo().images())
            if (const QString p = v.toMap().value("path").toString(); p.startsWith(d)) own << p.mid(d.size());
        QCOMPARE(own.size(), 100);
        QCOMPARE(own.first(2), (QStringList{ "Nowa.JPG", "Zrzuty/0.png" }));
        QCOMPARE(own.last(), QString("Zrzuty/98.png"));
    }

    void snapshot()
    {
        const QString c = m_dir.path() + "/xdg_config_home";
        const QByteArray kde = "[General]\nColorScheme=X\nfont=Noto Sans,10,-1,5,50,0,0,0,0,0\n\n[KDE]\na=1\n", gtk = "[Settings]\ngtk-font-name=Noto Sans,  10\n";
        put(c + "/kdeglobals", kde); put(c + "/gtk-3.0/settings.ini", gtk);
        QVERIFY(SharedConfig::begin());
        const auto change = [&] {
            for (const char *k : { "font", "menuFont" }) SharedConfig::iniSet(c + "/kdeglobals", "General", k, "Cantarell,12");
            SharedConfig::iniSet(c + "/gtk-3.0/settings.ini", "Settings", "gtk-font-name", "Cantarell 12");
            SharedConfig::iniSet(c + "/kcminputrc", "Mouse", "cursorTheme", "Duzy");
        };
        change();
        SharedConfig::revert({}, c + "/kdeglobals", "General", { "font", "menuFont" }, { "gtk-font-name" });    // „jak w systemie”
        QCOMPARE(get(c + "/kdeglobals"), kde);
        QCOMPARE(get(c + "/gtk-3.0/settings.ini"), gtk);
        change();
        QVERIFY(SharedConfig::restore());                                                                      // wylogowanie
        QCOMPARE(get(c + "/kdeglobals"), kde);
        QCOMPARE(get(c + "/gtk-3.0/settings.ini"), gtk);
        QVERIFY(!QFile::exists(c + "/kcminputrc"));
    }
};
QTEST_GUILESS_MAIN(TestSystem)
#include "tst_system.moc"
