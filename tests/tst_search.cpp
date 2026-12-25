// Wyszukiwanie na ekranie Start (src/search.*): kalkulator, ustawienia, indeks plików, polecenia.
#include "../src/commandline.h"
#include "../src/search.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TstSearch : public QObject
{
    Q_OBJECT
    static QString calc(const QString &e) { const QVariantMap r = Search::calculate(e); return r.value("ok").toBool() ? r.value("text").toString() : QStringLiteral("–"); }
private slots:
    void calculator_data()
    {
        QTest::addColumn<QString>("expr");
        QTest::addColumn<QString>("result");
        QTest::newRow("dodawanie") << "2+2" << "4";
        QTest::newRow("kolejność działań") << "2+3*4" << "14";
        QTest::newRow("nawiasy") << "(2+3)*4" << "20";
        QTest::newRow("przecinek") << "2,5*2" << "5";
        QTest::newRow("kropka i ułamek") << "1/3" << "0,333333333333";
        QTest::newRow("potęga prawostronna") << "2^3^2" << "512";
        QTest::newRow("dzielenie dwukropkiem") << "10:4" << "2,5";
        QTest::newRow("znaki × ÷") << "6×7÷2" << "21";
        QTest::newRow("x między liczbami") << "3x4" << "12";
        QTest::newRow("procent") << "200*15%" << "30";
        QTest::newRow("pierwiastek") << "sqrt(16)+1" << "5";
        QTest::newRow("√") << "√9" << "3";
        QTest::newRow("sinus w stopniach") << "sin(30)" << "0,5";
        QTest::newRow("sin 180 = 0") << "sin 180" << "0";
        QTest::newRow("pi") << "2*pi" << "6,28318530718";
        QTest::newRow("mnożenie przez nawias") << "2(3+4)" << "14";
        QTest::newRow("minus unarny") << "-3+5" << "2";
        QTest::newRow("silnia") << "5!" << "120";
        QTest::newRow("tysiące") << "1000*1000" << "1 000 000";
        QTest::newRow("znak =") << "=7-10" << "-3";
        QTest::newRow("sama liczba") << "42" << "–";
        QTest::newRow("tekst") << "firefox" << "–";
        QTest::newRow("dzielenie przez zero") << "1/0" << "–";
        QTest::newRow("niedomknięty nawias") << "(2+3" << "–";
        QTest::newRow("śmieci na końcu") << "2+2abc" << "–";
    }
    void calculator()
    {
        QFETCH(QString, expr);
        QFETCH(QString, result);
        QCOMPARE(calc(expr), result);
    }
    void settings()
    {
        auto first = [](const QString &q) { const QVariantList l = Search::settings(q); return l.isEmpty() ? QString() : l.first().toMap().value("page").toString(); };
        QCOMPARE(first("światło"), QStringLiteral("display"));
        QCOMPARE(first("swiatlo nocne"), QStringLiteral("display"));
        QCOMPARE(first("wifi"), QStringLiteral("network"));
        QCOMPARE(first("tablet"), QStringLiteral("gestures"));
        QCOMPARE(first("ciemny"), QStringLiteral("appearance"));
        QCOMPARE(first("hasło"), QStringLiteral("users"));
        QVERIFY(Search::settings("x").isEmpty());          // za krótkie
        QVERIFY(Search::settings("qqqzzz").isEmpty());
    }
    void files()
    {
        QTemporaryDir d;
        QDir root(d.path());
        root.mkpath("Dokumenty/Faktury");
        root.mkpath(".ukryty");
        root.mkpath("node_modules/pakiet");
        for (const char *f : { "Dokumenty/Faktury/faktura-grudzień.pdf", "Dokumenty/notatki.txt", ".ukryty/faktura-tajna.pdf",
                               "node_modules/pakiet/faktura.js", "zdjęcie wakacje.jpg" }) {
            QFile x(root.filePath(QString::fromUtf8(f))); QVERIFY(x.open(QIODevice::WriteOnly));
        }
        Search s;
        s.setRoot(d.path());
        QSignalSpy spy(&s, &Search::indexChanged);
        s.refreshFiles(0);
        QTRY_VERIFY_WITH_TIMEOUT(!s.indexing(), 5000);
        const QVariantList r = s.files("faktur");
        QStringList names;
        for (const QVariant &v : r) names << v.toMap().value("name").toString();
        QCOMPARE(names, (QStringList { "Faktury", QString::fromUtf8("faktura-grudzień.pdf") }));   // bez ukrytych i node_modules
        QCOMPARE(r.at(0).toMap().value("icon").toString(), QString("folder"));
        QVERIFY(r.at(1).toMap().value("icon").toString() != QLatin1String("folder"));
        QCOMPARE(s.files("grudzien").size(), 1);           // bez polskich znaków też
        QCOMPARE(s.files("wakacje").value(0).toMap().value("name").toString(), QString::fromUtf8("zdjęcie wakacje.jpg"));
        QVERIFY(s.files("f").isEmpty());
    }
    void splitWords_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<QStringList>("words");
        QTest::newRow("proste") << "ls -la  /tmp" << QStringList{ "ls", "-la", "/tmp" };
        QTest::newRow("apostrofy") << "sh -c 'echo $HOME > /tmp/x'" << QStringList{ "sh", "-c", "echo $HOME > /tmp/x" };
        QTest::newRow("cudzysłowy") << "notify-send \"Ala ma kota\"" << QStringList{ "notify-send", "Ala ma kota" };
        QTest::newRow("ucieczka w cudzysłowie") << "echo \"a\\\"b\"" << QStringList{ "echo", "a\"b" };
        QTest::newRow("spacja z \\") << "xdg-open Moje\\ pliki" << QStringList{ "xdg-open", "Moje pliki" };
        QTest::newRow("sklejone części") << "a'b c'\"d\"" << QStringList{ "a" "b c" "d" };
        QTest::newRow("pusty argument") << "printf ''" << QStringList{ "printf", "" };
        QTest::newRow("polskie znaki") << "gedit 'źdźbło.txt'" << QStringList{ "gedit", "źdźbło.txt" };
        QTest::newRow("niedomknięty") << "sh -c 'echo" << QStringList{};
    }
    void splitWords()
    {
        QFETCH(QString, line);
        QFETCH(QStringList, words);
        QCOMPARE(CommandLine::words(line), words);
    }
    // pole Exec z pliku .desktop: znaki specjalne, cudzysłowy, kody pól
    void execField_data()
    {
        QTest::addColumn<QString>("exec");
        QTest::addColumn<QStringList>("words");
        QTest::newRow("bez plików") << "gimp-3.0 %U" << QStringList { "gimp-3.0" };
        QTest::newRow("kod w środku") << "app --file=%f --x" << QStringList { "app", "--file=", "--x" };
        QTest::newRow("procent") << "date +%%H" << QStringList { "date", "+%H" };
        QTest::newRow("procent w adresie") << "firefox https://a.pl/b%20c" << QStringList { "firefox", "https://a.pl/b%20c" };
        QTest::newRow("nazwa, ikona, plik") << "app %i -t %c -k %k" << QStringList { "app", "--icon", "ikona", "-t", "Mój program", "-k", "/a/b.desktop" };
        QTest::newRow("odstępy w cudzysłowie") << "sh -c \"echo 'a   b'\"" << QStringList { "sh", "-c", "echo 'a   b'" };
        QTest::newRow("dwa poziomy ucieczki") << "sh -c \"echo \\\\$HOME\"" << QStringList { "sh", "-c", "echo $HOME" };
        QTest::newRow("skrót Wine") << "env WINEPREFIX=\"/home/a/.wine\" wine C:\\\\\\\\Gry\\\\\\\\Moja\\\\ gra.lnk"
                                    << QStringList { "env", "WINEPREFIX=/home/a/.wine", "wine", "C:\\Gry\\Moja gra.lnk" };
        QTest::newRow("pusty argument zostaje") << "app \"\" x" << QStringList { "app", "", "x" };
        QTest::newRow("samotny apostrof") << "/opt/Bob's/app %U" << QStringList { "/opt/Bob's/app" };
        QTest::newRow("puste") << "" << QStringList {};
    }
    void execField()
    {
        QFETCH(QString, exec);
        QFETCH(QStringList, words);
        QCOMPARE(CommandLine::fromExec(exec, "Mój program", "ikona", "/a/b.desktop"), words);
    }
    // po aktualizacji programu /proc/PID/exe kończy się na „ (deleted)” – to dalej ten sam program (kafel --quit)
    void programOfProcess()
    {
        QTemporaryDir dir;
        const QString copy = dir.filePath("moj-program");
        QVERIFY(QFile::copy(QStandardPaths::findExecutable("sleep"), copy));
        QProcess p;
        p.start(copy, { "30" });
        QVERIFY(p.waitForStarted());
        QTRY_COMPARE(CommandLine::programPath(p.processId()), copy);
        QVERIFY(QFile::remove(copy));
        QCOMPARE(CommandLine::programPath(p.processId()), copy);
        QCOMPARE(CommandLine::programName(p.processId()), QString("moj-program"));
        p.kill();
        p.waitForFinished();
        QCOMPARE(CommandLine::programName(p.processId()), QString());
    }
    void command()
    {
        QVERIFY(!Search::command("'sh' -c true").isEmpty());
        QVERIFY(!Search::command("sh -c true").isEmpty());
        QVERIFY(Search::command("nie-ma-takiego-programu-xyz").isEmpty());
        QVERIFY(Search::command("").isEmpty());
    }
};

// liczby sprawdzane w polskim zapisie, niezależnie od języka komputera
static const bool polish = [] { QLocale::setDefault(QLocale(QLocale::Polish, QLocale::Poland)); return true; }();
QTEST_GUILESS_MAIN(TstSearch)
#include "tst_search.moc"
