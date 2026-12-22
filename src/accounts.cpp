#include "accounts.h"
#include "passwordchange.h"

#include <QBuffer>
#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QLibrary>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <memory>
#include <pwd.h>
#include <unistd.h>

namespace {
const QString kService = QStringLiteral("org.freedesktop.Accounts");
const QString kRoot = QStringLiteral("/org/freedesktop/Accounts");
const QString kUser = QStringLiteral("org.freedesktop.Accounts.User");
const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");
const QString kLogin = QStringLiteral("org.freedesktop.login1");
constexpr int kAskMs = 5 * 60 * 1000;            // czas na wpisanie hasła w oknie polkit

QDBusMessage message(const QString &service, const QString &path, const QString &iface, const QString &method, const QVariantList &args = {})
{
    auto m = QDBusMessage::createMethodCall(service, path, iface, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    return m;
}

QString systemRealName(const passwd *pw) { return pw ? QString::fromUtf8(pw->pw_gecos).section(QLatin1Char(','), 0, 0) : QString(); }

// adres pliku obrazu; czas zmiany w adresie, bo nowy obraz ma tę samą ścieżkę, a QML pamięta poprzedni
QString iconUrl(const QString &path)
{
    const QFileInfo f(path);
    if (path.isEmpty() || !f.isFile() || !f.isReadable()) return {};
    QUrl u = QUrl::fromLocalFile(path);
    u.setQuery(QString::number(f.lastModified().toMSecsSinceEpoch()));
    return u.toString(QUrl::FullyEncoded);
}

QString failure(const QDBusError &e)
{
    const QString n = e.name();
    if (n.contains(QLatin1String("PermissionDenied")) || n.contains(QLatin1String("NotAuthorized")) || e.type() == QDBusError::AccessDenied
        || n.contains(QLatin1String("InteractiveAuthorizationRequired")))
        return QStringLiteral("Zmiana wymaga zgody administratora.");
    if (n.contains(QLatin1String("UserExists"))) return QStringLiteral("Takie konto już istnieje.");
    return e.message();
}
}

Accounts::Accounts(QObject *parent) : QObject(parent)
{
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(150);
    connect(&m_refresh, &QTimer::timeout, this, &Accounts::refresh);
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) { m_known = true; return; }
    for (const char *s : { "UserAdded", "UserDeleted" })
        bus.connect(kService, kRoot, kService, QLatin1String(s), &m_refresh, SLOT(start()));
    bus.connect(kService, QString(), kUser, QStringLiteral("Changed"), this, SLOT(onUserChanged(QDBusMessage)));
    for (const char *s : { "SessionNew", "SessionRemoved" })
        bus.connect(kLogin, QStringLiteral("/org/freedesktop/login1"), kLogin + QStringLiteral(".Manager"), QLatin1String(s), &m_refresh, SLOT(start()));
    refresh();
}

// Sygnał tylko przy prawdziwej różnicy: lista w Ustawieniach buduje się od nowa i zgubiłaby kliknięcie albo fokus
void Accounts::notify()
{
    const QVariantList now { users(), me(), m_available, m_known, m_greeter };
    if (now == m_last) return;
    m_last = now;
    emit changed();
}

// ---------- odczyt ----------
void Accounts::call(const QDBusMessage &m, const std::function<void(const QDBusMessage &)> &ok, const std::function<void(const QString &)> &fail)
{
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, kAskMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [ok, fail](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError()) { if (fail) fail(failure(w->error())); }
        else if (ok) ok(w->reply());
    });
}

void Accounts::refresh()
{
    findGreeter();
    loadSessions();
    call(message(kService, kRoot, kService, QStringLiteral("ListCachedUsers")), [this](const QDBusMessage &r) {
        m_available = true;
        const auto list = qdbus_cast<QList<QDBusObjectPath>>(r.arguments().value(0));
        QStringList paths;
        for (const auto &p : list) paths << p.path();
        // świeże konto (nikt się jeszcze nie logował) bywa poza listą – własne dopytujemy osobno
        m_users.removeIf([&](const auto &it) { return !paths.contains(it.key()) && it->uid != qlonglong(getuid()); });
        for (const QString &p : std::as_const(paths)) loadUser(p);
        call(message(kService, kRoot, kService, QStringLiteral("FindUserById"), { qlonglong(getuid()) }),
             [this](const QDBusMessage &r) { loadUser(r.arguments().value(0).value<QDBusObjectPath>().path()); }, {});
        m_known = true;
        notify();
    }, [this](const QString &) { m_available = false; m_known = true; notify(); });
}

void Accounts::onUserChanged(const QDBusMessage &m) { loadUser(m.path()); }

void Accounts::loadUser(const QString &path)
{
    if (path.isEmpty()) return;
    call(message(kService, path, kProps, QStringLiteral("GetAll"), { kUser }), [this, path](const QDBusMessage &r) {
        const QVariantMap p = qdbus_cast<QVariantMap>(r.arguments().value(0));
        User u;
        u.path = path;
        u.uid = p.value(QStringLiteral("Uid")).toLongLong();
        u.name = p.value(QStringLiteral("UserName")).toString();
        u.realName = p.value(QStringLiteral("RealName")).toString();
        u.admin = p.value(QStringLiteral("AccountType")).toInt() == 1;
        u.locked = p.value(QStringLiteral("Locked")).toBool();
        u.icon = iconUrl(p.value(QStringLiteral("IconFile")).toString());
        for (const char *f : { "/.face.icon", "/.face" })
            if (u.icon.isEmpty() && u.uid == qlonglong(getuid())) u.icon = iconUrl(QDir::homePath() + QLatin1String(f));
        if (p.value(QStringLiteral("SystemAccount")).toBool() && u.uid != qlonglong(getuid())) { if (m_users.remove(path)) notify(); return; }
        const bool newIcon = u.uid == qlonglong(getuid()) && m_users.contains(path) && m_users.value(path).icon != u.icon;
        m_users.insert(path, u);
        notify();
        if (newIcon) emit iconChanged();
    }, {});
}

void Accounts::loadSessions()
{
    call(message(kLogin, QStringLiteral("/org/freedesktop/login1"), kLogin + QStringLiteral(".Manager"), QStringLiteral("ListSessions")), [this](const QDBusMessage &r) {
        struct Row { QString id, user, seat, path; uint uid = 0; };
        QList<Row> rows;
        const QDBusArgument a = r.arguments().value(0).value<QDBusArgument>();
        a.beginArray();
        while (!a.atEnd()) {
            Row x; QDBusObjectPath p;
            a.beginStructure(); a >> x.id >> x.uid >> x.user >> x.seat >> p; a.endStructure();
            x.path = p.path();
            rows << x;
        }
        a.endArray();
        rows.removeIf([](const Row &x) { return x.uid == getuid(); });
        const int turn = ++m_sessionTurn;
        auto next = std::make_shared<QList<Session>>();             // podmiana dopiero, gdy znamy wszystkie
        auto left = std::make_shared<qsizetype>(rows.size());
        const auto one = [this, turn, next, left] {
            if (--*left > 0 || turn != m_sessionTurn) return;
            m_sessions = *next;
            notify();
        };
        if (rows.isEmpty()) { m_sessions.clear(); notify(); }
        for (const Row &x : std::as_const(rows)) {
            // klasa sesji: „manager” i „greeter” to nie zalogowany człowiek
            call(message(kLogin, x.path, kProps, QStringLiteral("GetAll"), { kLogin + QStringLiteral(".Session") }), [x, next, one](const QDBusMessage &r) {
                const QVariantMap p = qdbus_cast<QVariantMap>(r.arguments().value(0));
                static const QString seat = qEnvironmentVariable("XDG_SEAT", QStringLiteral("seat0"));
                if (p.value(QStringLiteral("Class")).toString().startsWith(QLatin1String("user")) && p.value(QStringLiteral("State")).toString() != QLatin1String("closing"))
                    *next << Session { x.seat == seat ? x.id : QString(), x.user, x.uid };
                one();
            }, [one](const QString &) { one(); });
        }
    }, {});
}

void Accounts::findGreeter()
{
    call(message(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ListNames")),
         [this](const QDBusMessage &r) {
        const QStringList names = r.arguments().value(0).toStringList();
        const QString g = names.contains(QLatin1String("org.gnome.DisplayManager")) ? QStringLiteral("gdm")
                        : names.contains(QLatin1String("org.freedesktop.DisplayManager")) ? QStringLiteral("dm") : QString();
        if (g != m_greeter) { m_greeter = g; notify(); }
    }, {});
}

QVariantMap Accounts::describe(const User &u) const
{
    QString session;
    bool logged = u.uid == qlonglong(getuid());
    for (const Session &s : m_sessions)
        if (s.uid == u.uid) { logged = true; if (session.isEmpty()) session = s.id; }
    return { { "uid", u.uid }, { "name", u.name }, { "realName", u.realName }, { "title", u.realName.isEmpty() ? u.name : u.realName },
             { "admin", u.admin }, { "me", u.uid == qlonglong(getuid()) }, { "locked", u.locked }, { "icon", u.icon },
             { "loggedIn", logged }, { "session", session } };
}

QVariantList Accounts::users() const
{
    QList<User> list = m_users.values();
    std::sort(list.begin(), list.end(), [](const User &a, const User &b) {
        const bool ma = a.uid == qlonglong(getuid()), mb = b.uid == qlonglong(getuid());
        return ma != mb ? ma : a.uid < b.uid;
    });
    QVariantList out;
    for (const User &u : std::as_const(list)) out << describe(u);
    return out;
}

QVariantMap Accounts::me() const
{
    for (const User &u : m_users)
        if (u.uid == qlonglong(getuid())) return describe(u);
    User u;
    if (const passwd *pw = getpwuid(getuid())) { u.name = QString::fromLocal8Bit(pw->pw_name); u.realName = systemRealName(pw); }
    u.uid = getuid();
    for (const char *f : { "/.face.icon", "/.face" })
        if (u.icon.isEmpty()) u.icon = iconUrl(QDir::homePath() + QLatin1String(f));
    return describe(u);
}

int Accounts::admins() const
{
    return int(std::count_if(m_users.begin(), m_users.end(), [](const User &u) { return u.admin && !u.locked; }));
}

bool Accounts::hasWallet() const
{
    return QFile::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/kwalletd/kdewallet.kwl"));
}

QString Accounts::pathOf(qlonglong uid) const
{
    for (const User &u : m_users) if (u.uid == uid) return u.path;
    return {};
}

// ---------- zmiany ----------
void Accounts::setBusy(bool on) { if (on != m_busy) { m_busy = on; emit busyChanged(); } }

void Accounts::done(const QString &op, bool ok, const QString &message)
{
    setBusy(false);
    if (!ok) qWarning("kafel: konta: %s: %s", qPrintable(op), qPrintable(message));
    emit finished(op, ok, message);
}

void Accounts::change(const QString &op, const QString &path, const QString &method, const QVariantList &args, const std::function<void()> &then)
{
    if (m_busy) return;
    if (path.isEmpty()) { emit finished(op, false, QStringLiteral("Tego konta już nie ma.")); return; }
    setBusy(true);
    call(message(kService, path, path == kRoot ? kService : kUser, method, args),
         [this, op, then](const QDBusMessage &) { if (then) then(); m_refresh.start(); done(op, true); },
         [this, op, then](const QString &e) { if (then) then(); done(op, false, e); });
}

void Accounts::setRealName(qlonglong uid, const QString &name)
{
    // dwukropek i nowy wiersz psują /etc/passwd, przecinek oddziela tam inne pola
    static const QRegularExpression bad(QStringLiteral("[:,\\x00-\\x1f]"));
    if (name.contains(bad)) { emit finished(QStringLiteral("name"), false, QStringLiteral("Nazwa nie może zawierać dwukropka ani przecinka.")); return; }
    change(QStringLiteral("name"), pathOf(uid), QStringLiteral("SetRealName"), { name.trimmed() });
}

QByteArray Accounts::squarePng(const QString &path)
{
    QImageReader r(path);
    r.setAutoTransform(true);               // zdjęcia z telefonu: obrót z EXIF
    const QSize s = r.size();
    if (s.isValid() && qMin(s.width(), s.height()) > 512) r.setScaledSize(s.scaled(512, 512, Qt::KeepAspectRatioByExpanding));
    QImage img = r.read();
    if (img.isNull()) return {};
    const int side = qMin(img.width(), img.height());
    img = img.copy((img.width() - side) / 2, (img.height() - side) / 2, side, side);
    if (side > 512) img = img.scaled(512, 512, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QByteArray png;
    QBuffer b(&png);
    b.open(QIODevice::WriteOnly);
    img.save(&b, "PNG");
    return png;
}

void Accounts::setIcon(qlonglong uid, const QString &path)
{
    const QString op = QStringLiteral("icon");
    if (m_busy) return;
    if (path.isEmpty()) { change(op, pathOf(uid), QStringLiteral("SetIconFile"), { QString() }); return; }
    const QByteArray png = squarePng(path);
    if (png.isEmpty()) { emit finished(op, false, QStringLiteral("Tego pliku nie da się odczytać jako obrazu.")); return; }
    // usługa kopiuje plik do siebie; ma własny /tmp, więc przekazujemy go przez katalog domowy
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/kafel");
    const QString file = dir + QStringLiteral("/obraz-konta.png");
    QFile f(file);
    if (!QDir().mkpath(dir) || !f.open(QIODevice::WriteOnly) || f.write(png) != png.size()) { emit finished(op, false, QStringLiteral("Nie udało się zapisać obrazu.")); return; }
    f.close();
    change(op, pathOf(uid), QStringLiteral("SetIconFile"), { file }, [file] { QFile::remove(file); });
}

void Accounts::setAdmin(qlonglong uid, bool admin)
{
    if (!admin && admins() <= 1 && describe(m_users.value(pathOf(uid))).value(QStringLiteral("admin")).toBool()) {
        emit finished(QStringLiteral("type"), false, QStringLiteral("To jedyne konto administratora."));
        return;
    }
    change(QStringLiteral("type"), pathOf(uid), QStringLiteral("SetAccountType"), { int(admin) });
}

QString Accounts::hashPassword(const QString &password)
{
    using Gensalt = char *(*)(const char *, unsigned long, const char *, int);
    using Crypt = char *(*)(const char *, const char *);
    for (int version : { 2, 1 }) {
        QLibrary lib(QStringLiteral("crypt"), version);
        if (!lib.load()) continue;
        const auto gensalt = reinterpret_cast<Gensalt>(lib.resolve("crypt_gensalt"));
        const auto crypt = reinterpret_cast<Crypt>(lib.resolve("crypt"));
        if (!gensalt || !crypt) continue;
        const char *salt = gensalt(nullptr, 0, nullptr, 0);         // najlepszy algorytm biblioteki (dziś yescrypt)
        const char *hash = salt ? crypt(password.toUtf8().constData(), QByteArray(salt).constData()) : nullptr;
        if (hash && hash[0] == '$') return QString::fromLatin1(hash);
    }
    return {};
}

void Accounts::setPassword(qlonglong uid, const QString &password)
{
    const QString hash = hashPassword(password);
    if (hash.isEmpty()) { emit finished(QStringLiteral("password"), false, QStringLiteral("System nie umie zaszyfrować hasła (libcrypt).")); return; }
    change(QStringLiteral("password"), pathOf(uid), QStringLiteral("SetPassword"), { hash, QString() });
}

void Accounts::changeMyPassword(const QString &current, const QString &next)
{
    if (m_busy) return;
    setBusy(true);
    const QString program = QFile::exists(QStringLiteral("/usr/bin/passwd")) ? QStringLiteral("/usr/bin/passwd") : QStandardPaths::findExecutable(QStringLiteral("passwd"));
    auto *t = QThread::create([this, program, current, next] {
        const auto r = PasswordChange::run(program, {}, current, next);
        QMetaObject::invokeMethod(this, [this, r] { done(QStringLiteral("password"), r.ok, r.message); }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

void Accounts::create(const QString &name, const QString &realName, const QString &password, bool admin)
{
    const QString op = QStringLiteral("create");
    if (m_busy) return;
    const QString hash = hashPassword(password);
    if (hash.isEmpty()) { emit finished(op, false, QStringLiteral("System nie umie zaszyfrować hasła (libcrypt).")); return; }
    setBusy(true);
    call(message(kService, kRoot, kService, QStringLiteral("CreateUser"), { name, realName.trimmed(), int(admin) }), [this, op, hash](const QDBusMessage &r) {
        const QString path = r.arguments().value(0).value<QDBusObjectPath>().path();
        call(message(kService, path, kUser, QStringLiteral("SetPassword"), { hash, QString() }),
             [this, op](const QDBusMessage &) { m_refresh.start(); done(op, true); },
             [this, op](const QString &e) { m_refresh.start(); done(op, false, QStringLiteral("Konto powstało, ale bez hasła: %1").arg(e)); });
    }, [this, op](const QString &e) { done(op, false, e); });
}

void Accounts::remove(qlonglong uid, bool withFiles)
{
    const QVariantMap u = describe(m_users.value(pathOf(uid)));
    if (uid == qlonglong(getuid()) || u.value(QStringLiteral("loggedIn")).toBool()) {
        emit finished(QStringLiteral("delete"), false, QStringLiteral("Zalogowanego konta nie można usunąć."));
        return;
    }
    change(QStringLiteral("delete"), pathOf(uid).isEmpty() ? QString() : kRoot, QStringLiteral("DeleteUser"), { uid, withFiles });
}

// ---------- przełączanie ----------
void Accounts::switchTo(const QString &session)
{
    call(message(kLogin, QStringLiteral("/org/freedesktop/login1"), kLogin + QStringLiteral(".Manager"), QStringLiteral("ActivateSession"), { session }), {},
         [this](const QString &e) { done(QStringLiteral("switch"), false, e); });
}

void Accounts::greet()
{
    const auto failed = [this](const QString &e) { done(QStringLiteral("switch"), false, e); };
    if (m_greeter == QLatin1String("gdm"))
        call(message(QStringLiteral("org.gnome.DisplayManager"), QStringLiteral("/org/gnome/DisplayManager/LocalDisplayFactory"),
                     QStringLiteral("org.gnome.DisplayManager.LocalDisplayFactory"), QStringLiteral("CreateTransientDisplay")), {}, failed);
    else if (!m_greeter.isEmpty())
        call(message(QStringLiteral("org.freedesktop.DisplayManager"), qEnvironmentVariable("XDG_SEAT_PATH", QStringLiteral("/org/freedesktop/DisplayManager/Seat0")),
                     QStringLiteral("org.freedesktop.DisplayManager.Seat"), QStringLiteral("SwitchToGreeter")), {}, failed);
}

void Accounts::lockAndSwitch(const QString &session)
{
    const auto saver = [](const char *method) {
        return QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/ScreenSaver"), QStringLiteral("org.freedesktop.ScreenSaver"), QLatin1String(method));
    };
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(saver("Lock")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, saver, session](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        auto *a = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(saver("GetActive")), this);
        connect(a, &QDBusPendingCallWatcher::finished, this, [this, session](QDBusPendingCallWatcher *a) {
            a->deleteLater();
            const QDBusPendingReply<bool> r = *a;
            if (r.isError() || !r.value()) { done(QStringLiteral("switch"), false, QStringLiteral("Ekran nie dał się zablokować, więc konto zostało to samo.")); return; }
            if (session.isEmpty()) greet(); else switchTo(session);
        });
    });
}

// ---------- sprawdzanie ----------
QString Accounts::suggestName(const QString &realName)
{
    static const QHash<QChar, QChar> pl { { u'ł', u'l' }, { u'đ', u'd' }, { u'ø', u'o' }, { u'ß', u's' } };
    QString out;
    const QString first = realName.trimmed().toLower().section(QLatin1Char(' '), 0, 0).normalized(QString::NormalizationForm_D);
    for (QChar c : first) {
        c = pl.value(c, c);
        if ((c >= u'a' && c <= u'z') || (!out.isEmpty() && c >= u'0' && c <= u'9')) out += c;
    }
    return out.left(31);
}

QString Accounts::nameProblem(const QString &name) const
{
    static const QRegularExpression good(QStringLiteral("^[a-z][a-z0-9_-]{0,30}$"));
    if (name.isEmpty()) return QStringLiteral("Podaj nazwę konta.");
    if (!good.match(name).hasMatch()) return QStringLiteral("Nazwa konta: małe litery bez polskich znaków, cyfry, „-” i „_”; na początku litera.");
    if (getpwnam(name.toLocal8Bit().constData())) return QStringLiteral("Takie konto już istnieje.");
    return {};
}

QString Accounts::passwordProblem(const QString &password, const QString &again)
{
    if (password.isEmpty()) return QStringLiteral("Podaj hasło.");
    if (password.size() < 6) return QStringLiteral("Hasło jest za krótkie – potrzeba co najmniej 6 znaków.");
    return password == again ? QString() : QStringLiteral("Hasła się różnią.");
}
