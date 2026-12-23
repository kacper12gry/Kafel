#include "../src/shortcuts.h"
#include "../src/sysconfig.h"

#include <QtTest>

class TestShortcuts : public QObject
{
    Q_OBJECT
    static QStringList combos(const Shortcuts &s, const QString &id)
    {
        for (const QVariant &v : s.actions()) if (v.toMap().value("id") == id) return v.toMap().value("combos").toStringList();
        return { "?" };
    }
    QTemporaryDir m_home;
private slots:
    void initTestCase() { qputenv("XDG_CONFIG_HOME", m_home.path().toUtf8()); qputenv("HOME", m_home.path().toUtf8()); }
    void init() { QFile::remove(SystemConfig::path()); }

    void names()
    {
        const int super = Qt::MetaModifier, shift = Qt::ShiftModifier, ctrl = Qt::ControlModifier, alt = Qt::AltModifier;
        QCOMPARE(Shortcuts::combo(Qt::Key_L, super, 46), "Super+L");
        QCOMPARE(Shortcuts::combo(Qt::Key_Exclam, super | shift, 10), "Super+Shift+1");
        QCOMPARE(Shortcuts::combo(Qt::Key_Less, ctrl | shift, 59), "Ctrl+Shift+,");
        QCOMPARE(Shortcuts::combo(0x0414, super, 46), "Super+L");        // cyrylica: klawisz L
        QCOMPARE(Shortcuts::combo(Qt::Key_Z, super, 29), "Super+Z");     // QWERTZ: litera, nie położenie
        QCOMPARE(Shortcuts::combo(Qt::Key_1, ctrl | alt | int(Qt::KeypadModifier), 87), "Ctrl+Alt+1");
        QCOMPARE(Shortcuts::combo(Qt::Key_SysReq, alt, 107), "Alt+Print");
        QCOMPARE(Shortcuts::combo(Qt::Key_Backtab, super | shift, 23), "Super+Shift+Tab");
        QCOMPARE(Shortcuts::combo(Qt::Key_Plus, super, 86), "Super+Plus");
        QCOMPARE(Shortcuts::combo(Qt::Key_Left, super | ctrl | shift, 113), "Super+Ctrl+Shift+Left");
        QVERIFY(Shortcuts::combo(Qt::Key_Meta, super, 133).isEmpty());
        QVERIFY(Shortcuts::combo(Qt::Key_L, int(Qt::GroupSwitchModifier) | ctrl, 46).isEmpty());
        QCOMPARE(Shortcuts::keys("Super+Plus"), (QStringList{ "Super", "+" }));
        QCOMPARE(Shortcuts::keys("Super+Left"), (QStringList{ "Super", "←" }));
    }
    void problems()
    {
        SystemConfig c; Shortcuts s(&c);
        for (const char *good : { "Super+L", "Ctrl+Alt+T", "Print", "F9", "Super+Plus", "Super+,", "Shift+F5", "Super+Shift+Ctrl" })
            if (QString(good) != "Super+Shift+Ctrl") QVERIFY2(s.problem(good).isEmpty(), good); else QVERIFY(!s.problem(good).isEmpty());
        for (const char *bad : { "", "A", "Shift+A", "Return", "Super+Esc", "Alt+Tab", "Ctrl+Alt+Backspace", "Ctrl+Alt+F3", "Volume Up", "Super+", "bzdura+X" })
            QVERIFY2(!s.problem(bad).isEmpty(), bad);
        QVERIFY(Shortcuts::warning("Super+K").isEmpty() && Shortcuts::warning("Ctrl+Alt+T").isEmpty() && Shortcuts::warning("Print").isEmpty());
        QVERIFY(!Shortcuts::warning("Ctrl+C").isEmpty() && !Shortcuts::warning("F5").isEmpty());
        for (const QVariant &v : s.actions()) for (const QString &x : v.toMap().value("combos").toStringList()) QVERIFY2(s.problem(x).isEmpty(), qPrintable(x));
    }
    void takesOver()
    {
        SystemConfig c; Shortcuts s(&c);
        QCOMPARE(s.bindings().value("Super+L"), "lock");
        QCOMPARE(s.owner("Super+D", "lock"), "Pokaż pulpit");
        QVERIFY(s.owner("Super+L", "lock").isEmpty());
        s.setAction("lock", { "Super+D", "Super+D", "A" });
        QCOMPARE(combos(s, "lock"), QStringList{ "Super+D" });
        QCOMPARE(combos(s, "desktop"), QStringList{});
        QVERIFY(!s.bindings().contains("Super+L"));
        s.saveCustom({ { "kind", "command" }, { "target", "foot" }, { "combo", "Super+D" } });
        QCOMPARE(s.custom().size(), 1);
        const QString id = s.custom().first().toMap().value("id").toString();
        QCOMPARE(s.bindings().value("Super+D"), "custom:" + id);
        QCOMPARE(combos(s, "lock"), QStringList{});
        SystemConfig c2; Shortcuts again(&c2);                          // nowe uruchomienie
        QCOMPARE(again.bindings(), s.bindings());
        s.resetAction("desktop");
        QCOMPARE(s.bindings().value("Super+D"), "desktop");
        QCOMPARE(s.custom().first().toMap().value("combo").toString(), QString());
        s.setSuperStart(false);
        s.resetAll();
        QVERIFY(s.superStart());
        QCOMPARE(combos(s, "lock"), QStringList{ "Super+L" });
        QVERIFY(c.shortcuts().value("bindings").toMap().isEmpty());
        s.removeCustom(id);
        QVERIFY(s.custom().isEmpty());
    }
    void damagedFile()
    {
        SystemConfig c;
        c.setShortcuts({ { "bindings", QVariantMap{ { "lock", QStringList{ "Super+D", "zle", "Q" } }, { "nieznane", QStringList{ "Super+R" } } } },
                         { "custom", QVariantList{ QVariantMap{ { "id", "a" }, { "combo", "Super+D" } }, 5, QVariantMap{ { "id", "a" } } } } });
        Shortcuts s(&c);
        QCOMPARE(combos(s, "lock"), QStringList{ "Super+D" });
        QCOMPARE(combos(s, "desktop"), QStringList{});
        QCOMPARE(s.bindings().value("Super+R"), "run");
        QCOMPARE(s.custom().size(), 1);
    }

    void programs()
    {
        QCOMPARE(Shortcuts::fromTrigger("CTRL+ALT+k"), "Ctrl+Alt+K");
        QCOMPARE(Shortcuts::fromTrigger("LOGO+SHIFT+F9"), "Super+Shift+F9");
        QCOMPARE(Shortcuts::fromTrigger("CTRL+Page_Up"), "Ctrl+PgUp");
        QCOMPARE(Shortcuts::fromTrigger("CTRL+plus"), "Ctrl+Plus");
        QCOMPARE(Shortcuts::fromTrigger("CTRL+backslash"), "Ctrl+\\");
        QCOMPARE(Shortcuts::fromTrigger("ALT+5"), "Alt+5");
        for (const char *bad : { "", "+", "HYPER+a", "CTRL+", "CTRL+nieznany", "CTRL+Shift_L" }) QCOMPARE(Shortcuts::fromTrigger(bad), "");

        SystemConfig c; Shortcuts s(&c);
        const auto entry = [](const char *id, const char *combo) { return QVariantMap{ { "id", id }, { "description", QString("Opis ") + id }, { "combo", combo } }; };
        const auto combo = [&s](const QString &app, const QString &id) { for (const QVariant &v : s.programEntries(app)) if (v.toMap().value("id") == id) return v.toMap().value("combo").toString(); return QString("?"); };
        s.savePrograms("org.a", { entry("mow", "Ctrl+Alt+K"), entry("cisza", "Super+L"), entry("zly", "Q"), entry("brak", "") });
        QCOMPARE(s.bindings().value("Ctrl+Alt+K"), Shortcuts::programAction("org.a", "mow"));
        QCOMPARE(combos(s, "lock"), QStringList{});                     // użytkownik się zgodził – blokada oddaje klawisze
        QCOMPARE(combo("org.a", "zly"), "");
        QCOMPARE(s.owner("Ctrl+Alt+K", ""), "Opis mow");
        s.savePrograms("org.b", { entry("mow", "Ctrl+Alt+K") });        // ten sam id w innym programie
        QCOMPARE(combo("org.a", "mow"), "");
        QCOMPARE(combo("org.b", "mow"), "Ctrl+Alt+K");
        SystemConfig c2; Shortcuts again(&c2);
        QCOMPARE(again.bindings(), s.bindings());
        QCOMPARE(again.programs(), s.programs());
        s.setProgram("org.b", "mow", "F9");
        QCOMPARE(combo("org.b", "mow"), "F9");
        QVERIFY(!s.bindings().contains("Ctrl+Alt+K"));
        s.resetAll();                                                   // domyślne wracają, skróty programów poza kolizjami zostają
        QCOMPARE(combos(s, "lock"), QStringList{ "Super+L" });
        QCOMPARE(combo("org.a", "cisza"), "");
        QCOMPARE(combo("org.b", "mow"), "F9");
        s.setSuperStart(false);
        s.removeProgram("org.b", "mow");
        QCOMPARE(s.programs().size(), 4);
    }

    // układ klawiatury przy pierwszym logowaniu
    void systemLayouts()
    {
        if (!QDir("/usr/share/X11/xkb/symbols").exists()) QSKIP("brak xkeyboard-config");
        const auto first = [](const QStringList &files, const char *locale) {
            const QVariantMap m = SystemConfig::systemLayouts(files, locale).value(0).toMap();
            return QString(m.value("layout").toString() + "/" + m.value("variant").toString());
        };
        const auto file = [this](const char *name, const char *text) {
            QFile f(m_home.filePath(name));
            if (f.open(QIODevice::WriteOnly)) f.write(text);
            return f.fileName();
        };
        QVERIFY(!SystemConfig::layoutExists("en"));
        QVERIFY(!SystemConfig::layoutExists("../symbols/pl"));
        QVERIFY(SystemConfig::layoutExists("pl"));
        QCOMPARE(first({}, "en_US"), "us/");
        QCOMPARE(first({}, "en_GB"), "gb/");
        QCOMPARE(first({}, "pl_PL"), "pl/");
        QCOMPARE(first({}, "cs_CZ"), "cz/");
        QCOMPARE(first({}, "C"), "us/");
        QCOMPARE(first({ file("a", "KEYMAP=pl2\nXKBLAYOUT=pl\nXKBVARIANT=dvorak\n") }, "en_US"), "pl/dvorak");
        QCOMPARE(first({ file("b", "XKBLAYOUT=\"de\"\nXKBVARIANT=\"\"\n") }, "en_US"), "de/");
        QCOMPARE(first({ m_home.filePath("brak"), file("c", "Section \"InputClass\"\n        Option \"XkbLayout\" \"cz,us\"\nEndSection\n") }, "en_US"), "cz/");
        QCOMPARE(first({ file("d", "XKBLAYOUT=nie-ma\n") }, "pl_PL"), "pl/");
        // zapisany nieistniejący układ (starszy Kafel): zastąpiony, a nie brak klawiatury
        qunsetenv("XKB_DEFAULT_LAYOUT");
        QDir().mkpath(QFileInfo(SystemConfig::path()).path());
        QFile f(SystemConfig::path());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"keyboard":{"layouts":[{"layout":"en","variant":""}]}})");
        f.close();
        QVERIFY(SystemConfig::layoutExists(SystemConfig().keyboardLayout().section(',', 0, 0)));
    }

    void keyboardOptions()
    {
        SystemConfig c;
        c.setKeyboard({ QVariantMap{ { "layout", "pl" }, { "variant", "" } } }, "alt_shift");
        QCOMPARE(c.keyboardOptions(), "");
        QVERIFY(!c.numLock());
        c.setCompose("menu"); c.setNumLock(true);
        QCOMPARE(c.keyboardOptions(), "compose:menu");
        c.setCapsLock("escape");
        QCOMPARE(c.keyboardOptions(), "caps:escape,compose:menu");
        QCOMPARE(SystemConfig().compose(), "menu");
        QVERIFY(SystemConfig().numLock());
        c.setCompose("menu,ctrl:nocaps");                               // obca wartość nie trafia do opcji xkb
        QCOMPARE(c.keyboardOptions(), "caps:escape");
    }
};
QTEST_GUILESS_MAIN(TestShortcuts)
#include "tst_shortcuts.moc"
