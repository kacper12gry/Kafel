// Wyszukiwanie aplikacji na ekranie Start (AppModel::list): kolejność wyników, polskie znaki, słowa kluczowe,
// premia za częste używanie. Aplikacje z fałszywych plików .desktop w katalogu tymczasowym.
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTest>

#include "../src/appmodel.h"

class TstAppSearch : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    void desktop(const QString &id, const QString &body)
    {
        QFile f(m_dir.path() + QStringLiteral("/applications/") + id + QStringLiteral(".desktop"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(("[Desktop Entry]\nType=Application\n" + body + "\n").toUtf8());
    }
    static QStringList names(const QVariantList &l)
    {
        QStringList out;
        for (const QVariant &v : l) out << v.toMap().value(QStringLiteral("name")).toString();
        return out;
    }

private slots:
    void initTestCase()
    {
        QDir().mkpath(m_dir.path() + QStringLiteral("/applications"));
        desktop("terminal", "Name=Terminal\nExec=foot\nComment=Wiersz poleceń");
        desktop("monitor", "Name=Monitor systemu\nExec=monitor\nComment=Stan komputera i procesów");
        desktop("kontakty", "Name=Kontakty\nExec=kontakty\nGenericName=Książka adresowa");
        desktop("polaczenia", "Name=Połączenia sieciowe\nExec=nm-connection-editor\nKeywords=wifi;sieć;");
        desktop("obrazy", "Name=Przeglądarka obrazów\nExec=loupe\nGenericName=Zdjęcia");
        desktop("zrzut", "Name=Zrzut ekranu\nExec=spectacle\nKeywords=screenshot;");
        desktop("tetris", "Name=Tetris\nExec=tetris");
        qputenv("XDG_DATA_HOME", (m_dir.path() + QStringLiteral("/nic")).toUtf8());
        qputenv("XDG_DATA_DIRS", m_dir.path().toUtf8());
    }

    void fold()
    {
        QCOMPARE(AppModel::fold(QStringLiteral("Łącze ŻÓŁW ść")), QStringLiteral("lacze zolw sc"));
        QCOMPARE(AppModel::fold(QStringLiteral("Zażółć")).size(), 6);
    }

    void emptyQueryIsAlphabetical()
    {
        AppModel m;
        QCOMPARE(names(m.list()).first(), QStringLiteral("Kontakty"));
        QCOMPARE(m.list().size(), 7);
    }

    void prefixBeforeContains()
    {
        AppModel m;
        // „ter”: Terminal (początek nazwy) pierwszy, Monitor (tylko „komputer” w opisie) na końcu
        const QStringList r = names(m.list(QStringLiteral("ter")));
        QCOMPARE(r.first(), QStringLiteral("Terminal"));
        QCOMPARE(r.last(), QStringLiteral("Monitor systemu"));
    }

    void wordPrefix()
    {
        AppModel m;
        const QStringList r = names(m.list(QStringLiteral("sys")));
        QCOMPARE(r.value(0), QStringLiteral("Monitor systemu"));
    }

    void diacritics()
    {
        AppModel m;
        QCOMPARE(names(m.list(QStringLiteral("polacz"))).value(0), QStringLiteral("Połączenia sieciowe"));
        QCOMPARE(names(m.list(QStringLiteral("ksiazka"))).value(0), QStringLiteral("Kontakty"));
        QCOMPARE(names(m.list(QStringLiteral("ZRZUT"))).value(0), QStringLiteral("Zrzut ekranu"));
    }

    void keywordsAndExec()
    {
        AppModel m;
        QCOMPARE(names(m.list(QStringLiteral("wifi"))), QStringList { QStringLiteral("Połączenia sieciowe") });
        QCOMPARE(names(m.list(QStringLiteral("screenshot"))), QStringList { QStringLiteral("Zrzut ekranu") });
        QCOMPARE(names(m.list(QStringLiteral("spectacle"))), QStringList { QStringLiteral("Zrzut ekranu") });
    }

    void matchPosition()
    {
        AppModel m;
        const QVariantMap a = m.list(QStringLiteral("obraz")).value(0).toMap();
        QCOMPARE(a.value(QStringLiteral("name")).toString(), QStringLiteral("Przeglądarka obrazów"));
        QCOMPARE(a.value(QStringLiteral("matchStart")).toInt(), 13);
        QCOMPARE(a.value(QStringLiteral("matchLength")).toInt(), 5);
        // dopasowanie poza nazwą: bez wyróżnienia
        QCOMPARE(m.list(QStringLiteral("wifi")).value(0).toMap().value(QStringLiteral("matchStart")).toInt(), -1);
    }

    void usageBreaksTies()
    {
        AppModel m;
        // „t”: Terminal i Tetris – oba zaczynają się od „t”; bez użycia alfabetycznie, z użyciem Tetris pierwszy
        QCOMPARE(names(m.list(QStringLiteral("t"))).mid(0, 2), (QStringList { QStringLiteral("Terminal"), QStringLiteral("Tetris") }));
        const QVariantMap usage { { QStringLiteral("tetris"), 5 } };
        QCOMPARE(names(m.list(QStringLiteral("t"), usage)).value(0), QStringLiteral("Tetris"));
    }
};

QTEST_MAIN(TstAppSearch)
#include "tst_appsearch.moc"
