#include "flatpakaccess.h"
#include "translator.h"
#include "appmodel.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

using Consents = QMap<QString, QStringList>;

namespace {

const QString kContext = QStringLiteral("Context");

struct Access { const char *id, *key, *token, *label, *detail; };
const Access kAccess[] = {
    { "network", "shared", "network", tlMark("Sieć"), tlMark("Internet i urządzenia w sieci lokalnej") },
    { "sound", "sockets", "pulseaudio", tlMark("Dźwięk i mikrofon"), tlMark("Odtwarzanie i nagrywanie – bez pytania") },
    { "devices", "devices", "all", tlMark("Kamera i inne urządzenia"), tlMark("Bez pytania. Wyłączone: o kamerę program musi zapytać, pady mogą nie działać") },
    { "files", "filesystems", "host", tlMark("Wszystkie pliki"), tlMark("Katalog domowy, dyski i pliki systemu") },
    { "home", "filesystems", "home", tlMark("Katalog domowy"), tlMark("Wszystkie Twoje dokumenty, zdjęcia i ustawienia programów") },
};

struct Consent { const char *key, *table, *id, *label; };
const Consent kConsents[] = {
    { "camera", "devices", "camera", tlMark("Kamera") },
    { "location", "location", "location", tlMark("Położenie") },
    { "screenshot", "screenshot", "screenshot", tlMark("Zrzuty ekranu") },
    { "background", "background", "background", tlMark("Działanie w tle") },
};

const Access *access(const QString &id) { for (const Access &a : kAccess) if (id == QLatin1String(a.id)) return &a; return nullptr; }
const Consent *consent(const QString &key) { for (const Consent &c : kConsents) if (key == QLatin1String(c.key)) return &c; return nullptr; }

// „!host:reset”, „home:ro” → nazwa bez wykrzyknika i trybu; ścieżka może mieć dwukropek („\:”), tryb jest zawsze ostatni
QString bare(QString v)
{
    if (v.startsWith(QLatin1Char('!'))) v.remove(0, 1);
    for (const char *mode : { ":ro", ":rw", ":create", ":reset" }) if (v.endsWith(QLatin1String(mode))) { v.chop(int(qstrlen(mode))); break; }
    return v;
}

FlatpakAccess::KeyFile readFile(const QString &path)
{
    QFile f(path);
    return FlatpakAccess::KeyFile::parse(f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString());
}

QDBusMessage storeCall(const QString &method)
{
    return QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.impl.portal.PermissionStore"), QStringLiteral("/org/freedesktop/impl/portal/PermissionStore"),
                                          QStringLiteral("org.freedesktop.impl.portal.PermissionStore"), method);
}

bool isGroup(const QString &line) { const QString t = line.trimmed(); return t.startsWith(QLatin1Char('[')) && t.endsWith(QLatin1Char(']')); }

}

// ---------- plik uprawnień ----------

QStringList FlatpakAccess::KeyFile::list(const QString &group, const QString &key) const
{
    bool in = false;
    QStringList out;
    for (const QString &l : lines) {
        if (isGroup(l)) { in = l.trimmed() == QLatin1Char('[') + group + QLatin1Char(']'); continue; }
        const qsizetype eq = l.indexOf(QLatin1Char('='));
        if (in && eq > 0 && l.left(eq).trimmed() == key) out = l.mid(eq + 1).trimmed().split(QLatin1Char(';'), Qt::SkipEmptyParts);   // powtórzony klucz: liczy się ostatni
    }
    return out;
}

void FlatpakAccess::KeyFile::setList(const QString &group, const QString &key, const QStringList &values)
{
    const QString header = QLatin1Char('[') + group + QLatin1Char(']'), entry = key + QLatin1Char('=') + values.join(QLatin1Char(';')) + QLatin1Char(';');
    qsizetype start = -1, end = lines.size();
    bool written = values.isEmpty();
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (isGroup(lines.at(i))) {
            if (start >= 0) { end = i; break; }
            if (lines.at(i).trimmed() == header) start = i;
            continue;
        }
        const qsizetype eq = lines.at(i).indexOf(QLatin1Char('='));
        if (start < 0 || eq <= 0 || lines.at(i).left(eq).trimmed() != key) continue;
        if (written) lines.removeAt(i--);
        else { lines[i] = entry; written = true; }
    }
    end = std::min(end, lines.size());
    if (!written) {
        if (start < 0) {
            while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) lines.removeLast();
            if (!lines.isEmpty()) lines << QString();
            lines << header << entry;
        } else lines.insert(start + 1, entry);
    } else if (start >= 0 && std::all_of(lines.begin() + start + 1, lines.begin() + end, [](const QString &l) { return l.trimmed().isEmpty(); })) {
        lines.remove(start, end - start);
    }
}

QString FlatpakAccess::KeyFile::text() const
{
    QString t = lines.join(QLatin1Char('\n')).trimmed();
    return t.isEmpty() ? t : t + QLatin1Char('\n');
}

bool FlatpakAccess::granted(const QList<KeyFile> &layers, const QString &key, const QString &token)
{
    bool on = false;
    for (const KeyFile &f : layers)
        for (const QString &v : f.list(kContext, key)) if (bare(v) == token) on = !v.startsWith(QLatin1Char('!'));
    return on;
}

// ---------- programy ----------

FlatpakAccess::FlatpakAccess(AppModel *names, QObject *parent) : QObject(parent), m_names(names)
{
    m_userDir = qEnvironmentVariable("FLATPAK_USER_DIR", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/flatpak"));
    m_systemDir = qEnvironmentVariable("FLATPAK_SYSTEM_DIR", QStringLiteral("/var/lib/flatpak"));
    qDBusRegisterMetaType<Consents>();
}

void FlatpakAccess::refresh()
{
    QStringList ids = QDir(m_userDir + QStringLiteral("/app")).entryList(QDir::Dirs | QDir::NoDotAndDotDot) + QDir(m_systemDir + QStringLiteral("/app")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    ids.removeDuplicates();
    QVariantList out;
    for (const QString &id : std::as_const(ids)) {
        if (layers(id, false).isEmpty()) continue;                      // katalog po odinstalowanym programie
        QStringList can;
        const QVariantList list = permissions(id);
        for (const QVariant &v : list) {
            const QVariantMap p = v.toMap();
            if (p.value(QStringLiteral("on")).toBool() && !(p.value(QStringLiteral("key")) == QLatin1String("home") && can.contains(tl(access(QStringLiteral("files"))->label))))
                can << p.value(QStringLiteral("label")).toString();
        }
        const AppEntry *e = m_names ? m_names->find(id) : nullptr;
        for (qsizetype i = 1; i < can.size(); ++i) can[i] = can.at(i).at(0).toLower() + can.at(i).mid(1);
        out << QVariantMap{ { "id", id }, { "name", e ? e->name : id }, { "icon", e && !e->icon.isEmpty() ? e->icon : id }, { "summary", can.isEmpty() ? tl("Bez stałych uprawnień") : can.join(QStringLiteral(", ")) } };
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return QString::localeAwareCompare(a.toMap().value(QStringLiteral("name")).toString(), b.toMap().value(QStringLiteral("name")).toString()) < 0; });
    if (out != m_apps) { m_apps = out; emit appsChanged(); }
    loadConsents();
}

QString FlatpakAccess::overridePath(const QString &id) const { return m_userDir + QStringLiteral("/overrides/") + id; }

QList<FlatpakAccess::KeyFile> FlatpakAccess::layers(const QString &id, bool own) const
{
    if (id.isEmpty() || id.contains(QLatin1Char('/')) || id.startsWith(QLatin1Char('.'))) return {};
    const QString meta = QStringLiteral("/app/") + id + QStringLiteral("/current/active/metadata");
    const bool user = QFile::exists(m_userDir + meta);
    if (!user && !QFile::exists(m_systemDir + meta)) return {};
    QList<KeyFile> out { readFile((user ? m_userDir : m_systemDir) + meta) };
    if (!user) for (const QString &n : { QStringLiteral("global"), id }) out << readFile(m_systemDir + QStringLiteral("/overrides/") + n);
    out << readFile(overridePath(QStringLiteral("global")));
    if (own) out << readFile(overridePath(id));
    return out;
}

QVariantList FlatpakAccess::permissions(const QString &id) const
{
    const QList<KeyFile> base = layers(id, false), all = layers(id, true);
    QVariantList out;
    if (base.isEmpty()) return out;
    for (const Access &a : kAccess) {
        const QString key = QLatin1String(a.key), token = QLatin1String(a.token);
        const bool on = granted(all, key, token);
        out << QVariantMap{ { "key", QLatin1String(a.id) }, { "label", tl(a.label) }, { "detail", tl(a.detail) }, { "on", on }, { "changed", on != granted(base, key, token) } };
    }
    return out;
}

QStringList FlatpakAccess::folders(const QString &id) const
{
    const QList<KeyFile> all = layers(id, true);
    QStringList out;
    for (const KeyFile &f : all)
        for (const QString &v : f.list(kContext, QStringLiteral("filesystems"))) {
            const QString p = bare(v);
            if (p != QLatin1String("host") && p != QLatin1String("home") && !out.contains(p) && granted(all, QStringLiteral("filesystems"), p)) out << p;
        }
    return out;
}

bool FlatpakAccess::write(const QString &id, const KeyFile &file)
{
    const QString path = overridePath(id), text = file.text();
    bool ok;
    if (text.isEmpty()) ok = !QFile::exists(path) || QFile::remove(path);
    else {
        QSaveFile f(path);
        ok = QDir().mkpath(QFileInfo(path).absolutePath()) && f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0 && f.commit();
    }
    if (!ok) emit failed(tl("Nie udało się zapisać uprawnień (%1).").arg(path));
    refresh();
    return ok;
}

bool FlatpakAccess::set(const QString &id, const QString &key, bool on)
{
    const Access *a = access(key);
    const QList<KeyFile> base = layers(id, false);
    if (!a || base.isEmpty()) return false;
    const QString k = QLatin1String(a->key), token = QLatin1String(a->token);
    KeyFile f = readFile(overridePath(id));
    QStringList v = f.list(kContext, k);
    v.removeIf([&](const QString &e) { return bare(e) == token; });
    if (granted(base, k, token) != on) v << (on ? token : QLatin1Char('!') + token);
    f.setList(kContext, k, v);
    return write(id, f);
}

bool FlatpakAccess::reset(const QString &id)
{
    if (layers(id, false).isEmpty()) return false;
    KeyFile f = readFile(overridePath(id));
    for (const Access &a : kAccess) {
        QStringList v = f.list(kContext, QLatin1String(a.key));
        if (v.removeIf([&](const QString &e) { return bare(e) == QLatin1String(a.token); })) f.setList(kContext, QLatin1String(a.key), v);
    }
    return write(id, f);
}

// ---------- zgody portalu ----------

QString FlatpakAccess::consentState(const QString &key, const QStringList &stored)
{
    const QString v = stored.value(0);
    if (v.isEmpty() || v == QLatin1String("ask")) return QStringLiteral("ask");
    if (key == QLatin1String("location")) return v == QLatin1String("NONE") ? QStringLiteral("deny") : QStringLiteral("allow");
    return v == QLatin1String("yes") ? QStringLiteral("allow") : QStringLiteral("deny");
}

void FlatpakAccess::loadConsents()
{
    for (const Consent &c : kConsents) {
        QDBusMessage m = storeCall(QStringLiteral("Lookup"));
        m << QLatin1String(c.table) << QLatin1String(c.id);
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 5000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, key = QString::fromLatin1(c.key)] {
            w->deleteLater();
            const QDBusMessage r = w->reply();
            // NotFound = o to jeszcze nikt nie pytał; inny błąd = nie ma portalu
            const bool error = r.type() == QDBusMessage::ErrorMessage;
            if (error && !r.errorName().endsWith(QLatin1String(".NotFound"))) return;
            m_storeReady = true;
            m_consents[key] = error ? Consents() : qdbus_cast<Consents>(r.arguments().value(0));
            ++m_revision;
            emit consentsChanged();
        });
    }
}

QVariantList FlatpakAccess::consents(const QString &id) const
{
    QVariantList out;
    for (const Consent &c : kConsents) {
        const QString key = QLatin1String(c.key);
        out << QVariantMap{ { "key", key }, { "label", tl(c.label) }, { "state", consentState(key, m_consents.value(key).value(id)) } };
    }
    return out;
}

void FlatpakAccess::setConsent(const QString &id, const QString &key, const QString &state)
{
    const Consent *c = consent(key);
    if (!c || id.isEmpty()) return;
    const bool ask = state == QLatin1String("ask"), allow = state == QLatin1String("allow");
    QDBusMessage m = storeCall(ask ? QStringLiteral("DeletePermission") : QStringLiteral("SetPermission"));
    if (ask) m << QLatin1String(c->table) << QLatin1String(c->id) << id;
    else m << QLatin1String(c->table) << true << QLatin1String(c->id) << id
           << (key == QLatin1String("location") ? QStringList{ allow ? QStringLiteral("EXACT") : QStringLiteral("NONE"), QStringLiteral("0") } : QStringList{ allow ? QStringLiteral("yes") : QStringLiteral("no") });
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        if (r.type() == QDBusMessage::ErrorMessage && !r.errorName().endsWith(QLatin1String(".NotFound"))) emit failed(tl("Nie udało się zapisać zgody: %1").arg(r.errorMessage()));
        loadConsents();
    });
}
