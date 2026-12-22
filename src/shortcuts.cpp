#include "shortcuts.h"
#include "sysconfig.h"

#include <QKeySequence>
#include <QRegularExpression>
#include <QUuid>

namespace {
struct Action { const char *id, *group, *label; QStringList combos; };

const QList<Action> &catalog()
{
    static const QList<Action> list {
        { "start", "System", "Ekran Start", {} },
        { "search", "System", "Wyszukiwanie", { "Super+S", "Super+Q" } },
        { "run", "System", "Okno Uruchom", { "Super+R", "Alt+F2" } },
        { "charms", "System", "Pasek boczny", { "Super+C" } },
        { "settings", "System", "Ustawienia na pasku bocznym", { "Super+I" } },
        { "clipboard", "System", "Historia schowka", { "Super+V" } },
        { "notifications", "System", "Lista powiadomień", {} },
        { "dnd", "System", "„Nie przeszkadzaj”", {} },
        { "taskManager", "System", "Menedżer zadań", { "Ctrl+Shift+Esc" } },
        { "lock", "System", "Zablokuj ekran", { "Super+L" } },
        { "close", "Okna", "Zamknij okno", { "Alt+F4" } },
        { "previous", "Okna", "Poprzednia aplikacja", { "Super+Tab" } },
        { "desktop", "Okna", "Pokaż pulpit", { "Super+D" } },
        { "snapLeft", "Okna", "Okno do lewej", { "Super+Left" } },
        { "snapRight", "Okna", "Okno do prawej", { "Super+Right" } },
        { "snapUp", "Okna", "Powiększ okno", { "Super+Up" } },
        { "snapDown", "Okna", "Zmniejsz okno", { "Super+Down" } },
        { "screenLeft", "Okna", "Okno na ekran po lewej", { "Super+Shift+Left" } },
        { "screenRight", "Okna", "Okno na ekran po prawej", { "Super+Shift+Right" } },
        { "workspacePrevious", "Pulpity wirtualne", "Poprzedni pulpit", { "Ctrl+Alt+Left", "Super+Ctrl+Left" } },
        { "workspaceNext", "Pulpity wirtualne", "Następny pulpit", { "Ctrl+Alt+Right", "Super+Ctrl+Right" } },
        { "movePrevious", "Pulpity wirtualne", "Okno na poprzedni pulpit", { "Super+Ctrl+Shift+Left" } },
        { "moveNext", "Pulpity wirtualne", "Okno na następny pulpit", { "Super+Ctrl+Shift+Right" } },
        { "workspace1", "Pulpity wirtualne", "Pulpit 1", { "Ctrl+Alt+1" } },
        { "workspace2", "Pulpity wirtualne", "Pulpit 2", { "Ctrl+Alt+2" } },
        { "workspace3", "Pulpity wirtualne", "Pulpit 3", { "Ctrl+Alt+3" } },
        { "workspace4", "Pulpity wirtualne", "Pulpit 4", { "Ctrl+Alt+4" } },
        { "shotScreen", "Zrzuty ekranu", "Cały ekran", { "Print" } },
        { "shotWindow", "Zrzuty ekranu", "Aktywne okno", { "Alt+Print" } },
        { "shotRegion", "Zrzuty ekranu", "Wybrany obszar", { "Shift+Print" } },
        { "record", "Zrzuty ekranu", "Nagrywanie (początek i koniec)", { "Super+Shift+R" } },
    };
    return list;
}
constexpr int MaxCombos = 4, MaxCustom = 60;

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
        { "Left", "←" }, { "Right", "→" }, { "Up", "↑" }, { "Down", "↓" }, { "Space", "Spacja" }, { "Return", "Enter" }, { "Plus", "+" },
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
    if (!m.hasMatch() || code == 0 || code == Qt::Key_unknown) return QStringLiteral("Kafel nie rozpoznaje tego klawisza.");
    static const QStringList reserved { "Super+Esc", "Ctrl+Alt+Backspace", "Alt+Tab", "Alt+Shift+Tab" };
    static const QRegularExpression console(QStringLiteral("^Ctrl\\+Alt\\+F([1-9]|1[0-2])$"));
    if (reserved.contains(combo) || console.match(combo).hasMatch()) return QStringLiteral("Ten skrót ma stałe działanie i nie można go zmienić.");
    if (key.startsWith(QLatin1String("Volume")) || key.startsWith(QLatin1String("Media")) || key.startsWith(QLatin1String("Monitor Brightness")) || code == Qt::Key_MicMute)
        return QStringLiteral("Klawisze głośności, jasności i odtwarzania mają stałe działanie.");
    const bool bare = m.captured(1).isEmpty() && m.captured(2).isEmpty() && m.captured(3).isEmpty();
    const bool harmless = (code >= Qt::Key_F1 && code <= Qt::Key_F35) || code == Qt::Key_Print || code == Qt::Key_Pause || code == Qt::Key_ScrollLock || code >= Qt::Key_Back;
    if (bare && !harmless) return QStringLiteral("Dodaj Super, Ctrl lub Alt. Sam ten klawisz przestałby działać w programach.");
    return {};
}

QString Shortcuts::problem(const QString &combo) const
{
    if (combo == QLatin1String("Super+Space") && m_config->layoutToggle() == QLatin1String("win_space"))
        return QStringLiteral("Super + Spacja przełącza układ klawiatury (strona Klawiatura).");
    return syntaxProblem(combo);
}

QString Shortcuts::warning(const QString &combo)
{
    const bool used = !combo.startsWith(QLatin1String("Super+")) && !(combo.contains(QLatin1String("Ctrl+")) && combo.contains(QLatin1String("Alt+")))
                      && !combo.endsWith(QLatin1String("Print"));
    return used && !combo.isEmpty() ? QStringLiteral("Programy też używają takich skrótów. Ten przestanie w nich działać.") : QString();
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
    for (const Action &a : catalog()) {
        const QString id = QLatin1String(a.id);
        const bool changed = combos.contains(id);
        if (!changed) combos.insert(id, take(a.combos, id));
        m_actions << QVariantMap{ { "id", id }, { "label", QString::fromUtf8(a.label) }, { "group", QString::fromUtf8(a.group) }, { "combos", combos.value(id) },
                                  { "changed", combos.value(id) != a.combos } };
    }
}

QHash<QString, QStringList> Shortcuts::current() const
{
    QHash<QString, QStringList> out;
    for (const QVariant &v : m_actions) { const QVariantMap a = v.toMap(); out.insert(a.value(QStringLiteral("id")).toString(), a.value(QStringLiteral("combos")).toStringList()); }
    return out;
}

void Shortcuts::write(QHash<QString, QStringList> combos, QVariantList custom)
{
    QVariantMap changes;
    for (const Action &a : catalog()) if (combos.value(QLatin1String(a.id)) != a.combos) changes.insert(QLatin1String(a.id), combos.value(QLatin1String(a.id)));
    m_config->setShortcuts({ { "superStart", m_superStart }, { "bindings", changes }, { "custom", custom } });
}

void Shortcuts::setSuperStart(bool on)
{
    if (on == m_superStart) return;
    m_superStart = on;
    write(current(), m_custom);
}

QString Shortcuts::owner(const QString &combo, const QString &except) const
{
    const QString id = m_bindings.value(combo);
    if (id.isEmpty() || id == except) return {};
    if (id.startsWith(QLatin1String("custom:"))) return customEntry(id.mid(7)).value(QStringLiteral("name")).toString();
    const Action *a = find(id);
    return a ? QString::fromUtf8(a->label) : QString();
}

static void release(QHash<QString, QStringList> &combos, QVariantList &custom, const QStringList &taken)
{
    for (QStringList &list : combos) for (const QString &c : taken) list.removeAll(c);
    for (QVariant &v : custom) {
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
    QVariantList custom = m_custom;
    release(all, custom, good);
    all.insert(id, good);
    write(all, custom);
}

void Shortcuts::resetAction(const QString &id) { if (const Action *a = find(id)) setAction(id, a->combos); }

void Shortcuts::resetAll()
{
    QHash<QString, QStringList> all;
    QVariantList custom = m_custom;
    for (const Action &a : catalog()) {
        QHash<QString, QStringList> none;
        release(none, custom, a.combos);
        all.insert(QLatin1String(a.id), a.combos);
    }
    m_superStart = true;
    write(all, custom);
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
    QVariantList custom = m_custom;
    if (!combo.isEmpty()) release(all, custom, { combo });
    bool replaced = false;
    for (QVariant &v : custom) if (v.toMap().value(QStringLiteral("id")) == e.value(QStringLiteral("id"))) { v = e; replaced = true; }
    if (!replaced) {
        if (custom.size() >= MaxCustom) return;
        e.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::Id128).left(8));
        custom << e;
    }
    write(all, custom);
}

void Shortcuts::removeCustom(const QString &id)
{
    QVariantList custom;
    for (const QVariant &v : std::as_const(m_custom)) if (v.toMap().value(QStringLiteral("id")) != id) custom << v;
    write(current(), custom);
}

QVariantMap Shortcuts::customEntry(const QString &id) const
{
    for (const QVariant &v : m_custom) if (v.toMap().value(QStringLiteral("id")) == id) return v.toMap();
    return {};
}
