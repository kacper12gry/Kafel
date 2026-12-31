#include "shortcuts.h"
#include "translator.h"
#include "sysconfig.h"

#include <QKeySequence>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

namespace {
struct Action { const char *id, *group, *label; QStringList combos; };

const QList<Action> &catalog()
{
    static const QList<Action> list {
        { "start", tlMark("System"), tlMark("Ekran Start"), {} },
        { "search", tlMark("System"), tlMark("Wyszukiwanie"), { "Super+S", "Super+Q" } },
        { "run", tlMark("System"), tlMark("Okno Uruchom"), { "Super+R", "Alt+F2" } },
        { "charms", tlMark("System"), tlMark("Pasek boczny"), { "Super+C" } },
        { "settings", tlMark("System"), tlMark("Ustawienia na pasku bocznym"), { "Super+I" } },
        { "clipboard", tlMark("System"), tlMark("Historia schowka"), { "Super+V" } },
        { "notifications", tlMark("System"), tlMark("Lista powiadomień"), {} },
        { "dnd", tlMark("System"), tlMark("„Nie przeszkadzaj”"), {} },
        { "taskManager", tlMark("System"), tlMark("Menedżer zadań"), { "Ctrl+Shift+Esc" } },
        { "lock", tlMark("System"), tlMark("Zablokuj ekran"), { "Super+L" } },
        { "close", tlMark("Okna"), tlMark("Zamknij okno"), { "Alt+F4" } },
        { "windowMenu", tlMark("Okna"), tlMark("Menu okna"), { "Alt+Space" } },
        { "previous", tlMark("Okna"), tlMark("Poprzednia aplikacja"), { "Super+Tab" } },
        { "desktop", tlMark("Okna"), tlMark("Pokaż pulpit"), { "Super+D" } },
        { "snapLeft", tlMark("Okna"), tlMark("Okno do lewej"), { "Super+Left" } },
        { "snapRight", tlMark("Okna"), tlMark("Okno do prawej"), { "Super+Right" } },
        { "snapUp", tlMark("Okna"), tlMark("Powiększ okno"), { "Super+Up" } },
        { "snapDown", tlMark("Okna"), tlMark("Zmniejsz okno"), { "Super+Down" } },
        { "screenLeft", tlMark("Okna"), tlMark("Okno na ekran po lewej"), { "Super+Shift+Left" } },
        { "screenRight", tlMark("Okna"), tlMark("Okno na ekran po prawej"), { "Super+Shift+Right" } },
        { "workspacePrevious", tlMark("Pulpity wirtualne"), tlMark("Poprzedni pulpit"), { "Ctrl+Alt+Left", "Super+Ctrl+Left" } },
        { "workspaceNext", tlMark("Pulpity wirtualne"), tlMark("Następny pulpit"), { "Ctrl+Alt+Right", "Super+Ctrl+Right" } },
        { "movePrevious", tlMark("Pulpity wirtualne"), tlMark("Okno na poprzedni pulpit"), { "Super+Ctrl+Shift+Left", "Ctrl+Alt+Shift+Left" } },
        { "moveNext", tlMark("Pulpity wirtualne"), tlMark("Okno na następny pulpit"), { "Super+Ctrl+Shift+Right", "Ctrl+Alt+Shift+Right" } },
        { "workspace1", tlMark("Pulpity wirtualne"), tlMark("Pulpit 1"), { "Ctrl+Alt+1" } },
        { "workspace2", tlMark("Pulpity wirtualne"), tlMark("Pulpit 2"), { "Ctrl+Alt+2" } },
        { "workspace3", tlMark("Pulpity wirtualne"), tlMark("Pulpit 3"), { "Ctrl+Alt+3" } },
        { "workspace4", tlMark("Pulpity wirtualne"), tlMark("Pulpit 4"), { "Ctrl+Alt+4" } },
        { "zoomIn", tlMark("Dostępność"), tlMark("Lupa: powiększ"), { "Super+=", "Super+Plus" } },
        { "zoomOut", tlMark("Dostępność"), tlMark("Lupa: pomniejsz"), { "Super+-" } },
        { "zoomOff", tlMark("Dostępność"), tlMark("Lupa: wyłącz"), { "Super+0" } },
        { "pointerMode", tlMark("Dostępność"), tlMark("Wskaźnik na strzałkach"), { "Super+M" } },
        { "screenReader", tlMark("Dostępność"), tlMark("Czytnik ekranu: włącz lub wyłącz"), { "Super+Alt+S" } },
        { "readStatus", tlMark("Dostępność"), tlMark("Czytnik ekranu: godzina, bateria, sieć"), { "Super+Alt+I" } },
        { "shotScreen", tlMark("Zrzuty ekranu"), tlMark("Cały ekran"), { "Print" } },
        { "shotWindow", tlMark("Zrzuty ekranu"), tlMark("Aktywne okno"), { "Alt+Print" } },
        { "shotRegion", tlMark("Zrzuty ekranu"), tlMark("Wybrany obszar"), { "Shift+Print" } },
        { "record", tlMark("Zrzuty ekranu"), tlMark("Nagrywanie (początek i koniec)"), { "Super+Shift+R" } },
        { "recordPause", tlMark("Zrzuty ekranu"), tlMark("Nagrywanie: wstrzymaj i wznów"), {} },
    };
    return list;
}
constexpr int MaxCombos = 4, MaxCustom = 60, MaxPrograms = 300;

const Action *find(const QString &id)
{
    for (const Action &a : catalog()) if (id == QLatin1String(a.id)) return &a;
    return nullptr;
}

QString keyName(int key, quint32 scan)
{
    switch (key) {
    case 0: case Qt::Key_unknown: case Qt::Key_Shift: case Qt::Key_Control: case Qt::Key_Alt: case Qt::Key_AltGr: case Qt::Key_Meta: case Qt::Key_Super_L:
    case Qt::Key_Super_R: case Qt::Key_Hyper_L: case Qt::Key_Hyper_R: case Qt::Key_CapsLock: case Qt::Key_NumLock: case Qt::Key_Mode_switch: case Qt::Key_Multi_key:
        return {};
    case Qt::Key_Backtab: key = Qt::Key_Tab; break;
    case Qt::Key_SysReq: key = Qt::Key_Print; break;                    // Alt+Print w układzie evdev
    case Qt::Key_Enter: key = Qt::Key_Return; break;
    default: break;
    }
    if (key < Qt::Key_Escape && !(key >= Qt::Key_A && key <= Qt::Key_Z)) {          // znak, nie litera łacińska
        static const char *const rows[] = { "1234567890-=", "QWERTYUIOP[]", "ASDFGHJKL;'`", "\\ZXCVBNM,./" };
        static const quint32 starts[] = { 10, 24, 38, 51 };
        const bool symbol = key > 0x20 && !(key >= Qt::Key_0 && key <= Qt::Key_9);
        for (int r = 0; symbol && r < 4; ++r)
            if (scan >= starts[r] && scan < starts[r] + qstrlen(rows[r])) return QString(QLatin1Char(rows[r][scan - starts[r]]));
    }
    if (key == Qt::Key_Plus) return QStringLiteral("Plus");             // „+” rozdziela klawisze
    return QKeySequence(key).toString(QKeySequence::PortableText);
}
}

QString Shortcuts::combo(int key, int modifiers, quint32 scan)
{
    const Qt::KeyboardModifiers mods(modifiers);
    const QString name = keyName(key, scan);
    if (name.isEmpty() || (mods & Qt::GroupSwitchModifier)) return {};
    QString out;
    if (mods & Qt::MetaModifier) out += QLatin1String("Super+");
    if (mods & Qt::ControlModifier) out += QLatin1String("Ctrl+");
    if (mods & Qt::AltModifier) out += QLatin1String("Alt+");
    if (mods & Qt::ShiftModifier) out += QLatin1String("Shift+");
    return out + name;
}

QStringList Shortcuts::keys(const QString &combo)
{
    static const QHash<QString, QString> names {
        { "Left", "←" }, { "Right", "→" }, { "Up", "↑" }, { "Down", "↓" }, { "Space", tl("Spacja") }, { "Return", "Enter" }, { "Plus", "+" },
        { "Del", "Delete" }, { "Ins", "Insert" }, { "PgUp", "Page Up" }, { "PgDown", "Page Down" }, { "Print", "Print Screen" } };
    QStringList out = combo.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (!out.isEmpty()) out.last() = names.value(out.last(), out.last());
    return out;
}

QString Shortcuts::syntaxProblem(const QString &combo)
{
    static const QRegularExpression form(QStringLiteral("^(Super\\+)?(Ctrl\\+)?(Alt\\+)?(Shift\\+)?([^+]+)$"));
    const auto m = form.match(combo);
    const QString key = m.captured(5);
    const int code = key == QLatin1String("Plus") ? int(Qt::Key_Plus) : QKeySequence::fromString(key, QKeySequence::PortableText)[0].toCombined();
    if (!m.hasMatch() || code == 0 || code == Qt::Key_unknown) return tl("Kafel nie rozpoznaje tego klawisza.");
    static const QStringList reserved { "Super+Esc", "Ctrl+Alt+Backspace", "Alt+Tab", "Alt+Shift+Tab" };
    static const QRegularExpression console(QStringLiteral("^Ctrl\\+Alt\\+F([1-9]|1[0-2])$"));
    if (reserved.contains(combo) || console.match(combo).hasMatch()) return tl("Ten skrót ma stałe działanie i nie można go zmienić.");
    if (key.startsWith(QLatin1String("Volume")) || key.startsWith(QLatin1String("Media")) || key.startsWith(QLatin1String("Monitor Brightness")) || code == Qt::Key_MicMute)
        return tl("Klawisze głośności, jasności i odtwarzania mają stałe działanie.");
    const bool bare = m.captured(1).isEmpty() && m.captured(2).isEmpty() && m.captured(3).isEmpty();
    const bool harmless = (code >= Qt::Key_F1 && code <= Qt::Key_F35) || code == Qt::Key_Print || code == Qt::Key_Pause || code == Qt::Key_ScrollLock || code >= Qt::Key_Back;
    if (bare && !harmless) return tl("Dodaj Super, Ctrl lub Alt. Sam ten klawisz przestałby działać w programach.");
    return {};
}

QString Shortcuts::problem(const QString &combo) const
{
    if (combo == QLatin1String("Super+Space") && m_config->layoutToggle() == QLatin1String("win_space"))
        return tl("Super + Spacja przełącza układ klawiatury (strona Klawiatura).");
    return syntaxProblem(combo);
}

QString Shortcuts::warning(const QString &combo)
{
    const bool used = !combo.startsWith(QLatin1String("Super+")) && !(combo.contains(QLatin1String("Ctrl+")) && combo.contains(QLatin1String("Alt+")))
                      && !combo.endsWith(QLatin1String("Print"));
    return used && !combo.isEmpty() ? tl("Programy też używają takich skrótów. Ten przestanie w nich działać.") : QString();
}

Shortcuts::Shortcuts(SystemConfig *config, QObject *parent) : QObject(parent), m_config(config)
{
    connect(config, &SystemConfig::shortcutsChanged, this, [this] { load(); emit changed(); });
    load();
}

void Shortcuts::load()
{
    const QVariantMap conf = m_config->shortcuts(), changes = conf.value(QStringLiteral("bindings")).toMap();
    m_superStart = conf.value(QStringLiteral("superStart"), true).toBool();
    m_bindings.clear();
    m_actions.clear();
    m_custom.clear();
    m_programs.clear();
    // plik mógł zostać zmieniony ręcznie: złe i powtórzone skróty odpadają. Zmienione działania idą przed domyślnymi.
    const auto take = [this](const QStringList &combos, const QString &id) {
        QStringList mine;
        for (const QString &c : combos)
            if (mine.size() < MaxCombos && syntaxProblem(c).isEmpty() && !m_bindings.contains(c)) { m_bindings.insert(c, id); mine << c; }
        return mine; };
    QHash<QString, QStringList> combos;
    for (const Action &a : catalog()) if (changes.contains(QLatin1String(a.id))) combos.insert(QLatin1String(a.id), take(changes.value(QLatin1String(a.id)).toStringList(), QLatin1String(a.id)));
    for (const QVariant &v : conf.value(QStringLiteral("custom")).toList()) {
        QVariantMap c = v.toMap();
        const QString id = c.value(QStringLiteral("id")).toString();
        if (id.isEmpty() || !customEntry(id).isEmpty() || m_custom.size() >= MaxCustom) continue;
        c.insert(QStringLiteral("combo"), take({ c.value(QStringLiteral("combo")).toString() }, QStringLiteral("custom:") + id).value(0));
        m_custom << c;
    }
    QSet<QString> seen;
    for (const QVariant &v : conf.value(QStringLiteral("programs")).toList()) {
        const QVariantMap c = v.toMap();
        const QString app = c.value(QStringLiteral("app")).toString(), id = c.value(QStringLiteral("id")).toString(), key = programAction(app, id);
        if (id.isEmpty() || seen.contains(key) || m_programs.size() >= MaxPrograms) continue;
        seen.insert(key);
        m_programs << QVariantMap{ { "app", app }, { "id", id }, { "description", c.value(QStringLiteral("description")).toString() }, { "key", key },
                                   { "combo", take({ c.value(QStringLiteral("combo")).toString() }, key).value(0) } };
    }
    for (const Action &a : catalog()) {
        const QString id = QLatin1String(a.id);
        const bool changed = combos.contains(id);
        if (!changed) combos.insert(id, take(a.combos, id));
        m_actions << QVariantMap{ { "id", id }, { "label", tl(a.label) }, { "group", tl(a.group) }, { "combos", combos.value(id) },
                                  { "changed", combos.value(id) != a.combos } };
    }
}

QHash<QString, QStringList> Shortcuts::current() const
{
    QHash<QString, QStringList> out;
    for (const QVariant &v : m_actions) { const QVariantMap a = v.toMap(); out.insert(a.value(QStringLiteral("id")).toString(), a.value(QStringLiteral("combos")).toStringList()); }
    return out;
}

void Shortcuts::write(QHash<QString, QStringList> combos, QVariantList custom, QVariantList programs)
{
    for (QVariant &v : programs) { QVariantMap p = v.toMap(); p.remove(QStringLiteral("key")); v = p; }
    QVariantMap changes;
    for (const Action &a : catalog()) if (combos.value(QLatin1String(a.id)) != a.combos) changes.insert(QLatin1String(a.id), combos.value(QLatin1String(a.id)));
    m_config->setShortcuts({ { "superStart", m_superStart }, { "bindings", changes }, { "custom", custom }, { "programs", programs } });
}

void Shortcuts::setSuperStart(bool on)
{
    if (on == m_superStart) return;
    m_superStart = on;
    write(current(), m_custom, m_programs);
}

QString Shortcuts::owner(const QString &combo, const QString &except) const
{
    const QString id = m_bindings.value(combo);
    if (id.isEmpty() || id == except) return {};
    if (id.startsWith(QLatin1String("custom:"))) return customEntry(id.mid(7)).value(QStringLiteral("name")).toString();
    if (id.startsWith(QLatin1String("program:")))
        for (const QVariant &v : m_programs) if (v.toMap().value(QStringLiteral("key")) == id) return v.toMap().value(QStringLiteral("description")).toString();
    const Action *a = find(id);
    return a ? tl(a->label) : QString();
}

static void release(QHash<QString, QStringList> &combos, QVariantList &custom, QVariantList &programs, const QStringList &taken)
{
    for (QStringList &list : combos) for (const QString &c : taken) list.removeAll(c);
    for (QVariantList *list : { &custom, &programs }) for (QVariant &v : *list) {
        QVariantMap c = v.toMap();
        if (taken.contains(c.value(QStringLiteral("combo")).toString())) { c.insert(QStringLiteral("combo"), QString()); v = c; }
    }
}

void Shortcuts::setAction(const QString &id, const QStringList &combos)
{
    if (!find(id)) return;
    QStringList good;
    for (const QString &c : combos) if (problem(c).isEmpty() && !good.contains(c) && good.size() < MaxCombos) good << c;
    auto all = current();
    QVariantList custom = m_custom, programs = m_programs;
    release(all, custom, programs, good);
    all.insert(id, good);
    write(all, custom, programs);
}

void Shortcuts::resetAction(const QString &id) { if (const Action *a = find(id)) setAction(id, a->combos); }

void Shortcuts::resetAll()
{
    QHash<QString, QStringList> all;
    QVariantList custom = m_custom, programs = m_programs;
    for (const Action &a : catalog()) {
        QHash<QString, QStringList> none;
        release(none, custom, programs, a.combos);
        all.insert(QLatin1String(a.id), a.combos);
    }
    m_superStart = true;
    write(all, custom, programs);
}

void Shortcuts::saveCustom(const QVariantMap &entry)
{
    QVariantMap e;
    for (const char *k : { "id", "name", "kind", "target", "combo" }) e.insert(QLatin1String(k), entry.value(QLatin1String(k)).toString().trimmed());
    if (e.value(QStringLiteral("kind")) != QLatin1String("app")) e.insert(QStringLiteral("kind"), QStringLiteral("command"));
    if (e.value(QStringLiteral("target")).toString().isEmpty()) return;
    if (e.value(QStringLiteral("name")).toString().isEmpty()) e.insert(QStringLiteral("name"), e.value(QStringLiteral("target")));
    const QString combo = e.value(QStringLiteral("combo")).toString();
    if (!combo.isEmpty() && !problem(combo).isEmpty()) e.insert(QStringLiteral("combo"), QString());
    auto all = current();
    QVariantList custom = m_custom, programs = m_programs;
    if (!combo.isEmpty()) release(all, custom, programs, { combo });
    bool replaced = false;
    for (QVariant &v : custom) if (v.toMap().value(QStringLiteral("id")) == e.value(QStringLiteral("id"))) { v = e; replaced = true; }
    if (!replaced) {
        if (custom.size() >= MaxCustom) return;
        e.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::Id128).left(8));
        custom << e;
    }
    write(all, custom, programs);
}

void Shortcuts::removeCustom(const QString &id)
{
    QVariantList custom;
    for (const QVariant &v : std::as_const(m_custom)) if (v.toMap().value(QStringLiteral("id")) != id) custom << v;
    write(current(), custom, m_programs);
}

QVariantMap Shortcuts::customEntry(const QString &id) const
{
    for (const QVariant &v : m_custom) if (v.toMap().value(QStringLiteral("id")) == id) return v.toMap();
    return {};
}

QString Shortcuts::fromTrigger(const QString &trigger)
{
    QStringList parts = trigger.trimmed().split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) return {};
    const QString key = parts.takeLast();
    int mods = 0;
    for (const QString &p : std::as_const(parts)) {
        const QString m = p.trimmed().toUpper();
        if (m == QLatin1String("CTRL") || m == QLatin1String("CONTROL")) mods |= Qt::ControlModifier;
        else if (m == QLatin1String("ALT")) mods |= Qt::AltModifier;
        else if (m == QLatin1String("SHIFT")) mods |= Qt::ShiftModifier;
        else if (m == QLatin1String("LOGO") || m == QLatin1String("SUPER") || m == QLatin1String("META")) mods |= Qt::MetaModifier;
        else if (m != QLatin1String("NUM")) return {};
    }
    // nazwa symbolu X11 (xkbcommon-keysyms.h bez XKB_KEY_)
    static const QHash<QString, QString> names {
        { "space", "Space" }, { "return", "Return" }, { "tab", "Tab" }, { "escape", "Esc" }, { "backspace", "Backspace" }, { "delete", "Del" },
        { "insert", "Ins" }, { "home", "Home" }, { "end", "End" }, { "prior", "PgUp" }, { "page_up", "PgUp" }, { "next", "PgDown" }, { "page_down", "PgDown" },
        { "left", "Left" }, { "right", "Right" }, { "up", "Up" }, { "down", "Down" }, { "print", "Print" }, { "pause", "Pause" }, { "scroll_lock", "ScrollLock" },
        { "plus", "Plus" }, { "minus", "-" }, { "equal", "=" }, { "comma", "," }, { "period", "." }, { "slash", "/" }, { "semicolon", ";" },
        { "apostrophe", "'" }, { "grave", "`" }, { "bracketleft", "[" }, { "bracketright", "]" }, { "backslash", "\\" } };
    static const QRegularExpression plain(QStringLiteral("^([A-Za-z0-9]|[Ff][1-9]|[Ff][12][0-9]|[Ff]3[0-5])$"));
    const QString name = plain.match(key).hasMatch() ? key.toUpper() : names.value(key.toLower());
    if (name.isEmpty()) return {};
    return combo(name == QLatin1String("Plus") ? int(Qt::Key_Plus) : QKeySequence::fromString(name, QKeySequence::PortableText)[0].toCombined(), mods, 0);
}

QVariantList Shortcuts::programEntries(const QString &app) const
{
    QVariantList out;
    for (const QVariant &v : m_programs) if (v.toMap().value(QStringLiteral("app")) == app) out << v;
    return out;
}

void Shortcuts::savePrograms(const QString &app, const QVariantList &entries)
{
    auto all = current();
    QVariantList custom = m_custom, programs = m_programs;
    for (const QVariant &v : entries) {
        const QVariantMap in = v.toMap();
        const QString id = in.value(QStringLiteral("id")).toString(), key = programAction(app, id);
        QString combo = in.value(QStringLiteral("combo")).toString();
        if (id.isEmpty()) continue;
        if (!combo.isEmpty() && !problem(combo).isEmpty()) combo.clear();
        if (!combo.isEmpty()) release(all, custom, programs, { combo });
        const QVariantMap e { { "app", app }, { "id", id }, { "description", in.value(QStringLiteral("description")).toString() }, { "combo", combo }, { "key", key } };
        bool replaced = false;
        for (QVariant &p : programs) if (p.toMap().value(QStringLiteral("key")) == key) { p = e; replaced = true; }
        if (!replaced && programs.size() < MaxPrograms) programs << e;
    }
    write(all, custom, programs);
}

void Shortcuts::setProgram(const QString &app, const QString &id, const QString &combo)
{
    for (const QVariant &v : programEntries(app)) {
        QVariantMap e = v.toMap();
        if (e.value(QStringLiteral("id")) != id) continue;
        e.insert(QStringLiteral("combo"), combo);
        savePrograms(app, { e });
    }
}

void Shortcuts::removeProgram(const QString &app, const QString &id)
{
    QVariantList programs;
    for (const QVariant &v : std::as_const(m_programs)) if (v.toMap().value(QStringLiteral("key")) != programAction(app, id)) programs << v;
    write(current(), m_custom, programs);
}
