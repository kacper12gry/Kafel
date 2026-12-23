#include "globalshortcutsportal.h"
#include "screencastportal.h"
#include "../keyfilter.h"
#include "../shortcuts.h"
#include "../xdgactivation.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QDateTime>

QDBusArgument &operator<<(QDBusArgument &arg, const PortalShortcut &s)
{
    arg.beginStructure();
    arg << s.id << s.props;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalShortcut &s)
{
    arg.beginStructure();
    arg >> s.id >> s.props;
    arg.endStructure();
    return arg;
}

namespace {
constexpr uint kOk = 0, kCancelled = 1, kOther = 2;
qulonglong now() { return qulonglong(QDateTime::currentMSecsSinceEpoch()); }
bool same(const PortalShortcutList &a, const PortalShortcutList &b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto &x, const auto &y) { return x.id == y.id && x.props == y.props; });
}
}

GlobalShortcutsPortal::GlobalShortcutsPortal(Shortcuts *shortcuts, KeyFilter *keys, QObject *dbusHost, QObject *parent)
    : QObject(parent), m_shortcuts(shortcuts), m_keys(keys)
{
    qDBusRegisterMetaType<PortalShortcut>();
    qDBusRegisterMetaType<PortalShortcutList>();
    m_adaptor = new GlobalShortcutsAdaptor(dbusHost, this);
    m_watcher = new QDBusServiceWatcher(this);
    m_watcher->setConnection(QDBusConnection::sessionBus());
    m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    // xdg-desktop-portal skończył bez Close (awaria, restart): klawisze wracają do programów
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &client) {
        m_watcher->removeWatchedService(client);
        const QStringList paths = m_sessions.keys();
        for (const QString &p : paths) if (m_sessions.value(p).client == client) closeSession(p);
    });
    keys->setProgramFilter([this](const QString &action) { return wants(action); });
    connect(keys, &KeyFilter::programKey, this, &GlobalShortcutsPortal::key);
    connect(shortcuts, &Shortcuts::changed, this, &GlobalShortcutsPortal::changed);
}

GlobalShortcutsPortal::~GlobalShortcutsPortal() { m_keys->setProgramFilter({}); }

bool GlobalShortcutsPortal::wants(const QString &action) const
{
    for (const Session &s : m_sessions)
        for (const QString &id : s.bound) if (Shortcuts::programAction(s.app, id) == action) return true;
    return false;
}

void GlobalShortcutsPortal::key(const QString &action, bool down)
{
    if (down && m_blocked) return;
    for (auto s = m_sessions.begin(); s != m_sessions.end(); ++s)
        for (const QString &id : std::as_const(s->bound)) {
            if (Shortcuts::programAction(s->app, id) != action || s->down.contains(id) == down) continue;
            const QDBusObjectPath path(s.key());
            if (!down) { s->down.remove(id); emit m_adaptor->Deactivated(path, id, now(), {}); continue; }
            s->down.insert(id);
            QVariantMap options;           // „pokaż okno” ma prawo wyjść na wierzch
            if (XdgActivation *a = XdgActivation::instance()) options.insert(QStringLiteral("activation_token"), a->issueToken(s->app));
            emit m_adaptor->Activated(path, id, now(), options);
        }
}

void GlobalShortcutsPortal::release(const QString &path, Session &s)
{
    for (const QString &id : std::as_const(s.down)) emit m_adaptor->Deactivated(QDBusObjectPath(path), id, now(), {});
    s.down.clear();
}

void GlobalShortcutsPortal::setBlocked(bool b)
{
    if (b == m_blocked) return;
    m_blocked = b;
    if (b) for (auto s = m_sessions.begin(); s != m_sessions.end(); ++s) release(s.key(), *s);
    emit blockedChanged();
}

PortalShortcutList GlobalShortcutsPortal::describe(const QString &app, const QStringList &ids) const
{
    PortalShortcutList out;
    const QVariantList entries = m_shortcuts->programEntries(app);
    for (const QString &id : ids)
        for (const QVariant &v : entries) {
            const QVariantMap e = v.toMap();
            if (e.value(QStringLiteral("id")) != id) continue;
            out.append({ id, { { QStringLiteral("description"), e.value(QStringLiteral("description")) },
                               { QStringLiteral("trigger_description"), Shortcuts::keys(e.value(QStringLiteral("combo")).toString()).join(QLatin1Char('+')) } } });
        }
    return out;
}

void GlobalShortcutsPortal::reply(const QDBusMessage &message, uint response, const PortalShortcutList &list)
{
    QVariantMap results;
    if (response == kOk) results.insert(QStringLiteral("shortcuts"), QVariant::fromValue(list));
    QDBusConnection::sessionBus().send(message.createReply(QVariantList { response, results }));
}

uint GlobalShortcutsPortal::createSession(const QString &path, const QString &app, const QString &client)
{
    if (m_sessions.contains(path)) return kOther;
    Session s;
    s.app = app;
    s.client = client;
    s.host = new QObject(this);
    new PortalSessionAdaptor(s.host, this, [this, path] { closeSession(path); });
    if (!QDBusConnection::sessionBus().registerObject(path, s.host, QDBusConnection::ExportAdaptors)) { delete s.host; return kOther; }
    m_sessions.insert(path, s);
    m_watcher->addWatchedService(client);
    return kOk;
}

void GlobalShortcutsPortal::bind(const QString &path, const PortalShortcutList &wanted, const QDBusMessage &message)
{
    const auto s = m_sessions.find(path);
    if (s == m_sessions.end() || s->used) { reply(message, kOther); return; }
    s->used = true;
    Ask ask { path, s->app, {}, message };
    QSet<QString> seen;
    for (const PortalShortcut &w : wanted) {
        if (w.id.isEmpty() || w.id.size() > 200 || seen.contains(w.id) || ask.wanted.size() >= MaxPerProgram) continue;
        seen.insert(w.id);
        // opis z programu trafia do napisów Kafla i Ustawień – bez znaczników HTML
        const QString text = w.props.value(QStringLiteral("description")).toString().simplified().left(120)
                                 .replace(QLatin1Char('<'), QChar(0x2039)).replace(QLatin1Char('>'), QChar(0x203a));
        ask.wanted << QVariantMap{ { "id", w.id }, { "description", text.isEmpty() ? w.id : text },
                                   { "preferred", Shortcuts::fromTrigger(w.props.value(QStringLiteral("preferred_trigger")).toString()) } };
    }
    // Wszystko już kiedyś uzgodnione: bez pytania. Program bez nazwy (app_id) mógłby być każdym – pytamy zawsze.
    QSet<QString> known;
    for (const QVariant &v : m_shortcuts->programEntries(s->app)) known.insert(v.toMap().value(QStringLiteral("id")).toString());
    if (seen.isEmpty() || (!s->app.isEmpty() && known.contains(seen))) {
        QStringList ids;
        for (const QVariant &v : std::as_const(ask.wanted)) ids << v.toMap().value(QStringLiteral("id")).toString();
        s->bound = ids;
        s->sent = describe(s->app, ids);
        reply(message, kOk, s->sent);
        return;
    }
    qInfo("kafel: %s prosi o skróty globalne (%lld)", qPrintable(s->app.isEmpty() ? QStringLiteral("program") : s->app), qlonglong(ask.wanted.size()));
    m_queue << ask;
    if (m_queue.size() == 1) prepare();
}

void GlobalShortcutsPortal::configure(const QString &path)
{
    const auto s = m_sessions.constFind(path);
    if (s == m_sessions.cend() || s->bound.isEmpty()) return;
    for (const Ask &a : std::as_const(m_queue)) if (a.path == path) return;
    Ask ask { path, s->app, {}, {} };
    for (const QVariant &v : m_shortcuts->programEntries(s->app))
        if (s->bound.contains(v.toMap().value(QStringLiteral("id")).toString())) ask.wanted << v;
    if (ask.wanted.isEmpty()) return;
    m_queue << ask;
    if (m_queue.size() == 1) prepare();
}

void GlobalShortcutsPortal::prepare()
{
    m_items.clear();
    if (!m_queue.isEmpty()) {
        const Ask &ask = m_queue.first();
        QHash<QString, QString> before;
        for (const QVariant &v : m_shortcuts->programEntries(ask.app)) before.insert(v.toMap().value(QStringLiteral("id")).toString(), v.toMap().value(QStringLiteral("combo")).toString());
        QSet<QString> used;
        for (const QString &c : std::as_const(before)) used.insert(c);
        for (const QVariant &v : ask.wanted) {
            QVariantMap e = v.toMap();
            const QString id = e.value(QStringLiteral("id")).toString();
            QString combo = e.take(QStringLiteral("preferred")).toString();
            // propozycja programu nie zabiera nikomu klawiszy – zajętą użytkownik musi wpisać sam
            if (before.contains(id)) combo = before.value(id);
            else if (combo.isEmpty() || used.contains(combo) || !m_shortcuts->problem(combo).isEmpty() || !m_shortcuts->owner(combo, {}).isEmpty()) combo.clear();
            used.insert(combo);
            e.insert(QStringLiteral("combo"), combo);
            e.insert(QStringLiteral("key"), Shortcuts::programAction(ask.app, id));
            m_items << e;
        }
    }
    emit askingChanged();
}

void GlobalShortcutsPortal::answer(bool ok, const QStringList &combos)
{
    if (m_queue.isEmpty()) return;
    const Ask ask = m_queue.takeFirst();
    const QVariantList items = m_items;
    const auto s = m_sessions.find(ask.path);
    if (ok && s != m_sessions.end()) {
        QVariantList entries;
        QStringList ids;
        for (int i = 0; i < items.size(); ++i) {
            QVariantMap e = items.at(i).toMap();
            e.insert(QStringLiteral("combo"), combos.value(i));
            ids << e.value(QStringLiteral("id")).toString();
            entries << e;
        }
        if (ask.message.type() == QDBusMessage::MethodCallMessage) {
            m_shortcuts->savePrograms(ask.app, entries);
            s->bound = ids;
            s->sent = describe(ask.app, ids);
            reply(ask.message, kOk, s->sent);
        } else m_shortcuts->savePrograms(ask.app, entries);      // zmianę ogłosi changed()
    } else if (ask.message.type() == QDBusMessage::MethodCallMessage) reply(ask.message, kCancelled);
    prepare();
}

PortalShortcutList GlobalShortcutsPortal::list(const QString &path) const
{
    const Session s = m_sessions.value(path);
    if (s.used || s.app.isEmpty()) return describe(s.app, s.bound);
    QStringList ids;
    for (const QVariant &v : m_shortcuts->programEntries(s.app)) ids << v.toMap().value(QStringLiteral("id")).toString();
    return describe(s.app, ids);
}

void GlobalShortcutsPortal::changed()
{
    for (auto s = m_sessions.begin(); s != m_sessions.end(); ++s) {
        if (s->bound.isEmpty()) continue;
        const PortalShortcutList current = describe(s->app, s->bound);
        if (same(current, s->sent)) continue;
        release(s.key(), *s);
        s->sent = current;
        emit m_adaptor->ShortcutsChanged(QDBusObjectPath(s.key()), current);
    }
}

void GlobalShortcutsPortal::closeSession(const QString &path)
{
    const auto it = m_sessions.find(path);
    if (it == m_sessions.end()) return;
    const Session s = m_sessions.take(path);
    QDBusConnection::sessionBus().unregisterObject(path);
    s.host->deleteLater();
    const bool shown = !m_queue.isEmpty() && m_queue.first().path == path;
    for (qsizetype i = m_queue.size() - 1; i >= 0; --i)
        if (m_queue.at(i).path == path) {
            if (m_queue.at(i).message.type() == QDBusMessage::MethodCallMessage) reply(m_queue.at(i).message, kOther);
            m_queue.removeAt(i);
        }
    if (shown) prepare();
}

// ================= D-Bus =================

uint GlobalShortcutsAdaptor::CreateSession(const QDBusObjectPath &, const QDBusObjectPath &session_handle, const QString &app_id,
                                           const QVariantMap &, const QDBusMessage &message, QVariantMap &)
{
    return m_portal->createSession(session_handle.path(), app_id, message.service());
}

uint GlobalShortcutsAdaptor::BindShortcuts(const QDBusObjectPath &, const QDBusObjectPath &session_handle, const PortalShortcutList &shortcuts,
                                           const QString &, const QVariantMap &, const QDBusMessage &message, QVariantMap &)
{
    message.setDelayedReply(true);          // odpowiedź dopiero po decyzji użytkownika
    m_portal->bind(session_handle.path(), shortcuts, message);
    return 0;
}

uint GlobalShortcutsAdaptor::ListShortcuts(const QDBusObjectPath &, const QDBusObjectPath &session_handle, QVariantMap &results)
{
    results.insert(QStringLiteral("shortcuts"), QVariant::fromValue(m_portal->list(session_handle.path())));
    return kOk;
}

void GlobalShortcutsAdaptor::ConfigureShortcuts(const QDBusObjectPath &session_handle, const QString &, const QVariantMap &)
{
    m_portal->configure(session_handle.path());
}
