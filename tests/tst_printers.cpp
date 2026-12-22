// Drukarki: IPP w obie strony, HTTP z gniazda, wyniki lpinfo, nazwy kolejek i adresy. Prawdziwy CUPS: scripts/test-vm.sh printers.
#include "../src/printers.h"

#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

using namespace Ipp;

class TestPrinters : public QObject
{
    Q_OBJECT
    // odpowiedź serwera: zapytanie z innymi grupami ma ten sam zapis
    static QByteArray group(quint8 tag, const std::function<void(Request &)> &fill)
    {
        Request r(0), empty(0);
        fill(r);
        return char(tag) + r.data().mid(empty.data().size() - 1).chopped(1);
    }
    static QByteArray reply(quint16 status, const QByteArray &groups)
    {
        QByteArray d = Request(0).data().chopped(1);
        d[2] = char(status >> 8); d[3] = char(status);
        return d + groups + char(End);
    }
    static QByteArray printer(const QString &name, int state, const QStringList &reasons, bool accepting = true)
    {
        return group(Printer, [&](Request &r) {
            r.add(Name, "printer-name", name).add(Text, "printer-info", QStringLiteral("Biuro ") + name).add(Enum, "printer-state", state)
             .add(Keyword, "printer-state-reasons", reasons).add(Boolean, "printer-is-accepting-jobs", accepting)
             .add(Name, "marker-names", QStringList { "Czarny", "Żółty" }).add(Integer, "marker-levels", 40);
        });
    }
private slots:
    void roundTrip()
    {
        Reply r;
        QVERIFY(parse(reply(0, printer("a", 3, { "none" }) + printer("b", 5, { "media-empty-error", "paused" })), &r));
        r.http = 200;
        QVERIFY(r.ok());
        QCOMPARE(r.all(Printer).size(), 2);
        QCOMPARE(r.all(Printer)[1].value("printer-state-reasons"), (QVariantList { "media-empty-error", "paused" }));
        QCOMPARE(r.all(Printer)[0].value("printer-state"), QVariantList { 3 });
        QCOMPARE(r.all(Operation)[0].value("attributes-charset"), QVariantList { "utf-8" });
        const QByteArray whole = reply(0, printer("a", 3, { "none" }));
        for (qsizetype n = 0; n < whole.size(); ++n) { Reply x; QVERIFY(!parse(whole.left(n), &x)); }       // ucięta – bez wyjścia poza bufor
    }
    void printers()
    {
        Reply r;
        QVERIFY(parse(reply(0, printer("b", 5, { "media-empty-error", "media-needed", "paused" }) + printer("a", 3, { "none" }) + printer("c", 3, { "toner-low-warning" }, false)), &r));
        const QVariantList l = Printers::parsePrinters(r, "b");
        QCOMPARE(l.size(), 3);
        QCOMPARE(l[0].toMap()["detail"], "Gotowa");
        QCOMPARE(l[0].toMap()["problem"], false);
        QCOMPARE(l[0].toMap()["supplies"].toList().size(), 1);
        QCOMPARE(l[1].toMap()["detail"], "Wstrzymana · Brak papieru");
        QCOMPARE(l[1].toMap()["isDefault"], true);
        QCOMPARE(l[2].toMap()["detail"], "Mało tonera · nie przyjmuje nowych wydruków");
        QCOMPARE(l[2].toMap()["paused"], true);
    }
    void jobs()
    {
        Reply r;
        const auto job = [](int id, int state, const char *owner, const char *title) { return group(Job, [=](Request &q) {
            q.add(Integer, "job-id", id).add(Enum, "job-state", state).add(Name, "job-originating-user-name", QString(owner)).add(Name, "job-name", QString::fromUtf8(title))
             .add(Uri, "job-printer-uri", QStringLiteral("ipp://localhost/printers/Biuro_1")); }); };
        QVERIFY(parse(reply(0, job(7, 5, "ja", "Umowa żółta") + job(8, 3, "anna", "Withheld")), &r));
        const QVariantList l = Printers::parseJobs(r, "ja");
        QCOMPARE(l[0].toMap()["title"], "Umowa żółta");
        QCOMPARE(l[0].toMap()["detail"], "Drukowanie");
        QCOMPARE(l[0].toMap()["printer"], "Biuro_1");
        QCOMPARE(l[1].toMap()["title"], "Wydruk 8");
        QCOMPARE(l[1].toMap()["detail"], "Czeka · anna");
    }
    void http()
    {
        int s = 0;
        QByteArray b;
        QVERIFY(!parseHttp("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nabc", false, &s, &b));
        QVERIFY(parseHttp("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nabcde", false, &s, &b));
        QCOMPARE(s, 200); QCOMPARE(b, "abcde");
        const QByteArray chunked = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n";
        QVERIFY(parseHttp(chunked, false, &s, &b)); QCOMPARE(b, "abcde");
        QVERIFY(!parseHttp(chunked.left(chunked.size() - 8), false, &s, &b));
        QVERIFY(parseHttp("HTTP/1.1 401 Unauthorized\r\n\r\n", true, &s, &b)); QCOMPARE(s, 401);
        QVERIFY(!parseHttp("", true, &s, &b));
    }
    void socket()
    {
        QTemporaryDir dir;
        const QByteArray path = dir.filePath("s").toUtf8();
        qputenv("CUPS_SERVER", path);
        QCOMPARE(Ipp::send("/", Request(GetPrinters)).http, 0);         // brak gniazda
        const int l = ::socket(AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un a {};
        a.sun_family = AF_UNIX;
        qstrncpy(a.sun_path, path.constData(), sizeof a.sun_path);
        QCOMPARE(::bind(l, reinterpret_cast<sockaddr *>(&a), sizeof a), 0);
        ::listen(l, 1);
        QByteArray got;
        const QByteArray body = reply(0, printer("a", 3, { "none" }));
        QThread *t = QThread::create([&] {
            const int c = ::accept(l, nullptr, nullptr);
            char buf[4096];
            while (!got.endsWith("DOKUMENT")) { const ssize_t n = ::read(c, buf, sizeof buf); if (n <= 0) break; got.append(buf, n); }
            const QByteArray out = "HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
            if (::write(c, out.constData(), size_t(out.size())) < 0) {}
            ::close(c);
        });
        t->start();
        const Reply r = Ipp::send("/printers/a", Request(PrintJob), "DOKUMENT");
        QVERIFY(t->wait(5000)); delete t; ::close(l);
        QVERIFY(r.ok());
        QVERIFY(got.startsWith("POST /printers/a HTTP/1.1\r\n"));
        QVERIFY(got.contains("Authorization: PeerCred "));
        qunsetenv("CUPS_SERVER");
    }
    void devices()
    {
        const QVariantList l = Printers::parseDevices(
            "Device: uri = socket\n        class = network\n        info = AppSocket/HP JetDirect\n        make-and-model = Unknown\n        device-id = \n        location = \n"
            "Device: uri = dnssd://HP%20Biuro%20%5BA1%5D._pdl-datastream._tcp.local/?uuid=1\n        class = network\n        info = HP Biuro [A1]\n        make-and-model = HP LaserJet 4\n        location = Pokój 5\n"
            "Device: uri = dnssd://HP%20Biuro%20%5BA1%5D._ipp._tcp.local/?uuid=1\n        class = network\n        info = HP Biuro [A1]\n        make-and-model = HP LaserJet 4\n        location = Pokój 5\n"
            "Device: uri = usb://Samsung/ML-1640?serial=1\n        class = direct\n        info = Samsung ML-1640\n        make-and-model = Samsung ML-1640\n"
            "Device: uri = parallel:/dev/lp0\n        class = direct\n        info = LPT #1\n        make-and-model = unknown\n"
            "Device: uri = ipps://Wirtualna%20drukarka._ipps._tcp.local/\n        class = network\n        info = Example Printer (driverless)\n        make-and-model = Example Printer\n"
            "Device: uri = serial:/dev/ttyS0?baud=115200\n        class = serial\n        info = Serial Port #1\n");
        QCOMPARE(l.size(), 3);
        QCOMPARE(l[2].toMap()["label"], "Wirtualna drukarka");
        QCOMPARE(l[0].toMap()["label"], "HP Biuro [A1]");
        QCOMPARE(l[0].toMap()["driverless"], true);
        QCOMPARE(l[0].toMap()["detail"], "Sieć · HP LaserJet 4 · Pokój 5");
        QCOMPARE(l[1].toMap()["detail"], "USB · wymaga sterownika");
        QCOMPARE(Printers::parseDrivers("everywhere IPP Everywhere\ndrv:///sample.drv/laserjet.ppd HP LaserJet Series PCL 4/5\n\nraw Raw Queue\n").size(), 2);
    }
    void names()
    {
        QCOMPARE(Printers::queueName("Drukarka w łazience – żółta/2", {}), "Drukarka_w_lazience_zolta_2");
        QCOMPARE(Printers::queueName("HP", { "hp", "HP_2" }), "HP_3");
        QCOMPARE(Printers::queueName("-x --", {}), "x");
        QCOMPARE(Printers::queueName("日本", {}), "Drukarka");
        QCOMPARE(Printers::uriFor("192.168.1.50"), "ipp://192.168.1.50/ipp/print");
        QCOMPARE(Printers::uriFor(" drukarka.local:8631 "), "ipp://drukarka.local:8631/ipp/print");
        QCOMPARE(Printers::uriFor("10.0.0.2/printers/a"), "ipp://10.0.0.2/printers/a");
        QCOMPARE(Printers::uriFor("[fe80::1]"), "ipp://[fe80::1]/ipp/print");
        QCOMPARE(Printers::uriFor("socket://10.0.0.2:9100"), "socket://10.0.0.2:9100");
        for (const char *bad : { "", "-h", "dwa słowa", "file:///etc/passwd", "ipp://", "a b://c" }) QCOMPARE(Printers::uriFor(QString::fromUtf8(bad)), QString());
        QCOMPARE(Printers::userDefault("Dest x opt=1\nDefault Biuro_1/kopia a=b\n"), "Biuro_1");
        QVERIFY(Printers::denied("lpadmin: Forbidden"));
        QVERIFY(!Printers::denied("lpadmin: Unable to connect"));
        QVERIFY(Printers::errorText("lpadmin: Printer drivers are deprecated and will stop working\nlpadmin: Bad device-uri scheme \"x\".").contains("Bad device-uri"));
        QVERIFY(Printers::testPage("Biuro").startsWith("%PDF"));
    }
};

QTEST_MAIN(TestPrinters)
#include "tst_printers.moc"
