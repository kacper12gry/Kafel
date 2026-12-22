// Portfel haseł: środowisko dla portfela uruchomionego przez PAM i rozpoznawanie programów Chromium/Electron.
#include "../src/wallet.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

class TestWallet : public QObject
{
    Q_OBJECT
    static void touch(const QString &path)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
private slots:
    void block()
    {
        const QByteArray b = Wallet::environmentBlock({ "HOME=/h", "WAYLAND_DISPLAY=stary", "KAFEL_KMS=1", "ZLE=a\nLD_PRELOAD=x", "PAM_KWALLET5_LOGIN=/s", "PUSTE=" },
                                                      { "WAYLAND_DISPLAY=kafel-0" });
        QCOMPARE(b, QByteArray("HOME=/h\nPUSTE=\nWAYLAND_DISPLAY=kafel-0\n"));
    }
    void send()
    {
        qunsetenv("PAM_KWALLET5_LOGIN");
        QVERIFY(!Wallet::sendEnvironment({}));                          // bez modułu PAM
        QTemporaryDir dir;
        const QByteArray path = QFile::encodeName(dir.filePath(QStringLiteral("s")));
        qputenv("PAM_KWALLET5_LOGIN", path);
        QVERIFY(!Wallet::sendEnvironment({}));                          // nikt nie słucha
        const int s = socket(AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un a {};
        a.sun_family = AF_UNIX;
        qstrncpy(a.sun_path, path.constData(), sizeof a.sun_path);
        QCOMPARE(bind(s, reinterpret_cast<sockaddr *>(&a), sizeof a), 0);
        QCOMPARE(listen(s, 1), 0);
        QByteArray got;
        QThread *t = QThread::create([&] {
            const int c = accept(s, nullptr, nullptr);
            char buffer[4096];
            for (ssize_t n; (n = read(c, buffer, sizeof buffer)) > 0;) got.append(buffer, n);
            close(c);
        });
        t->start();
        QVERIFY(Wallet::sendEnvironment({ QStringLiteral("QT_QPA_PLATFORM=wayland") }));
        QVERIFY(t->wait(3000));                                         // koniec danych: połączenie zamknięte
        delete t;
        close(s);
        QVERIFY(got.endsWith("QT_QPA_PLATFORM=wayland\n"));
        QVERIFY(!got.contains("PAM_KWALLET5_LOGIN"));
    }
    void chromium()
    {
        QTemporaryDir dir;
        const auto p = [&dir](const char *s) { return dir.filePath(QLatin1String(s)); };
        for (const char *f : { "chrome/chrome", "chrome/icudtl.dat", "chrome/resources.pak", "code/bin/code", "code/icudtl.dat", "code/chrome_100_percent.pak", "inny/bin/x", "inny/bin/icudtl.dat" }) touch(p(f));
        QFile::link(p("chrome/chrome"), p("przegladarka"));
        QVERIFY(Wallet::isChromium(p("chrome/chrome")));
        QVERIFY(Wallet::isChromium(p("przegladarka")));
        QVERIFY(Wallet::isChromium(p("code/bin/code")));
        QVERIFY(!Wallet::isChromium(p("inny/bin/x")));
        QVERIFY(!Wallet::isChromium(QStringLiteral("nie-ma-takiego")));
        QVERIFY(!Wallet::isChromium(QStringLiteral("sh")));
        // argument tylko, gdy jest KWallet
        qputenv("XDG_DATA_DIRS", QFile::encodeName(p("share")));
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(p("config")));
        QCOMPARE(Wallet::passwordStoreArgument(p("chrome/chrome"), {}), QString());
        touch(p("share/dbus-1/services/org.kde.kwalletd6.service"));
        QCOMPARE(Wallet::passwordStoreArgument(p("chrome/chrome"), {}), QStringLiteral("--password-store=kwallet6"));
        QCOMPARE(Wallet::passwordStoreArgument(p("chrome/chrome"), { QStringLiteral("--password-store=basic") }), QString());
        QCOMPARE(Wallet::passwordStoreArgument(p("inny/bin/x"), {}), QString());
        qputenv("KAFEL_PRIVATE_BUS", "1");
        QCOMPARE(Wallet::passwordStoreArgument(p("chrome/chrome"), {}), QString());
        qunsetenv("KAFEL_PRIVATE_BUS");
        QDir().mkpath(p("config"));
        QFile rc(p("config/kwalletrc"));
        QVERIFY(rc.open(QIODevice::WriteOnly));
        rc.write("[Wallet]\nEnabled=false\n");
        rc.close();
        QCOMPARE(Wallet::passwordStoreArgument(p("chrome/chrome"), {}), QString());
    }
};

QTEST_GUILESS_MAIN(TestWallet)
#include "tst_wallet.moc"
