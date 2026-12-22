#include "polkitagent.h"
#include "distro.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSocketNotifier>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char **environ;

namespace {
const QString kService = QStringLiteral("org.freedesktop.PolicyKit1");
const QString kAuthorityPath = QStringLiteral("/org/freedesktop/PolicyKit1/Authority");
const QString kAuthority = QStringLiteral("org.freedesktop.PolicyKit1.Authority");
const QString kAgentPath = QStringLiteral("/org/freedesktop/PolicyKit1/AuthenticationAgent");
constexpr int kMaxAttempts = 3;
constexpr int kMaxLine = 64 * 1024;
}

QDBusArgument &operator<<(QDBusArgument &a, const PolkitIdentity &i)
{
    a.beginStructure(); a << i.kind << i.details; a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, PolkitIdentity &i)
{
    a.beginStructure(); a >> i.kind >> i.details; a.endStructure();
    return a;
}

// ---------------------------------------------------------------- pomocnik

QString PolkitHelper::socketPath = QStringLiteral("/run/polkit/agent-helper.socket");
QString PolkitHelper::programPath;

QString PolkitHelper::path()
{
    if (!programPath.isEmpty()) return programPath;
    return Distro::findHelper(QStringLiteral("polkit-agent-helper-1"), { QStringLiteral("polkit-1"), QStringLiteral("policykit-1") });
}

bool PolkitHelper::available() { return QFile::exists(socketPath) || !path().isEmpty(); }

QString PolkitHelper::unescape(const QByteArray &t)
{
    QByteArray out;
    for (int i = 0; i < t.size(); ++i) {
        if (t[i] != '\\' || i + 1 >= t.size()) { out += t[i]; continue; }
        const char c = t[++i];
        if (c >= '0' && c <= '7') {             // ósemkowo, najwyżej trzy cyfry (polskie litery z PAM)
            int v = 0, n = 0;
            while (n < 3 && i < t.size() && t[i] >= '0' && t[i] <= '7') { v = v * 8 + (t[i] - '0'); ++i; ++n; }
            --i;
            out += char(v);
        } else {
            out += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c == 'v' ? '\v' : c;
        }
    }
    return QString::fromUtf8(out);
}

PolkitHelper::~PolkitHelper()
{
    delete m_notifier;
    // zamknięte gniazdo kończy pomocnika (setuid – sygnału od nas nie przyjmie)
    if (m_fd >= 0) ::close(m_fd);
}

bool PolkitHelper::start(const QString &user, const QString &cookie)
{
    if (user.contains('\n') || cookie.contains('\n')) return false;
    // 1. gniazdo systemd
    const QByteArray sock = QFile::encodeName(socketPath);
    sockaddr_un addr {};
    addr.sun_family = AF_UNIX;
    if (sock.size() < int(sizeof addr.sun_path) && QFile::exists(socketPath)) {
        std::memcpy(addr.sun_path, sock.constData(), size_t(sock.size()));
        m_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (m_fd >= 0 && ::connect(m_fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0) { ::close(m_fd); m_fd = -1; }
        if (m_fd >= 0 && !write(user.toLocal8Bit() + '\n')) return false;
    }
    // 2. program setuid; jego wejście i wyjście to drugi koniec pary gniazd
    if (m_fd < 0) {
        const QByteArray prog = QFile::encodeName(path()), name = user.toLocal8Bit();
        int pair[2];
        if (prog.isEmpty() || ::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) return false;
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, pair[1], 0);
        posix_spawn_file_actions_adddup2(&fa, pair[1], 1);
        posix_spawnattr_t at;
        posix_spawnattr_init(&at);
        sigset_t none, def;
        sigemptyset(&none); sigfillset(&def);
        posix_spawnattr_setsigmask(&at, &none);
        posix_spawnattr_setsigdefault(&at, &def);
        posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
        char *argv[] = { const_cast<char *>(prog.constData()), const_cast<char *>(name.constData()), nullptr };
        pid_t pid = 0;
        const int rc = ::posix_spawn(&pid, prog.constData(), &fa, &at, argv, environ);
        posix_spawn_file_actions_destroy(&fa);
        posix_spawnattr_destroy(&at);
        ::close(pair[1]);
        if (rc != 0) { ::close(pair[0]); qWarning("kafel: pomocnik polkit: %s", std::strerror(rc)); return false; }
        m_fd = pair[0];
        ::fcntl(m_fd, F_SETFL, O_NONBLOCK);
        std::thread([pid] { while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {} }).detach();
    }
    if (!write(cookie.toUtf8() + '\n')) return false;
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &PolkitHelper::readLines);
    return true;
}

bool PolkitHelper::write(QByteArray data)
{
    // krótkie wiersze – zawsze mieszczą się w buforze gniazda
    const bool ok = m_fd >= 0 && ::send(m_fd, data.constData(), size_t(data.size()), MSG_NOSIGNAL) == data.size();
    data.fill('\0');                // hasło nie zostaje w pamięci
    return ok;
}

void PolkitHelper::answer(const QString &text)
{
    QString line = text;
    line.remove('\n');
    if (!write(line.toUtf8() + '\n')) done(false);
}

void PolkitHelper::done(bool ok)
{
    if (m_notifier) m_notifier->setEnabled(false);
    emit finished(ok);
}

void PolkitHelper::readLines()
{
    char buf[4096];
    const ssize_t n = ::recv(m_fd, buf, sizeof buf, 0);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (n <= 0) { done(false); return; }            // koniec bez wyniku = odmowa
    m_buffer.append(buf, n);
    for (int nl; (nl = int(m_buffer.indexOf('\n'))) >= 0;) {
        const QByteArray line = m_buffer.left(nl);
        m_buffer.remove(0, nl + 1);
        auto rest = [&line](const char *key) { return unescape(line.mid(int(std::strlen(key))).trimmed()); };
        if (line.startsWith("PAM_PROMPT_ECHO_OFF")) emit prompt(rest("PAM_PROMPT_ECHO_OFF"), false);
        else if (line.startsWith("PAM_PROMPT_ECHO_ON")) emit prompt(rest("PAM_PROMPT_ECHO_ON"), true);
        else if (line.startsWith("PAM_ERROR_MSG")) emit info(rest("PAM_ERROR_MSG"), true);
        else if (line.startsWith("PAM_TEXT_INFO")) emit info(rest("PAM_TEXT_INFO"), false);
        else if (line.startsWith("SUCCESS")) { done(true); return; }
        else if (line.startsWith("FAILURE")) { done(false); return; }
    }
    if (m_buffer.size() > kMaxLine) done(false);
}

// ---------------------------------------------------------------- agent

PolkitAgent::PolkitAgent(QObject *parent) : QObject(parent) {}

void PolkitAgent::registerAgent()
{
    if (!PolkitHelper::available()) { emit unavailable(QStringLiteral("brak polkit-agent-helper-1")); return; }
    QDBusConnection bus = QDBusConnection::systemBus();
    QString session = qEnvironmentVariable("XDG_SESSION_ID");
    if (session.isEmpty()) {
        QFile cg(QStringLiteral("/proc/self/cgroup"));
        static const QRegularExpression re(QStringLiteral("/session-([^/]+)\\.scope"));
        if (cg.open(QIODevice::ReadOnly)) session = re.match(QString::fromUtf8(cg.readAll())).captured(1);
    }
    if (!bus.isConnected() || session.isEmpty()) { emit unavailable(QStringLiteral("brak magistrali systemowej albo sesji logind")); return; }
    if (!m_watching) {
        m_watching = true;
        qDBusRegisterMetaType<PolkitIdentity>();
        qDBusRegisterMetaType<PolkitIdentityList>();
        qDBusRegisterMetaType<PolkitDetails>();
        bus.registerObject(kAgentPath, new PolkitAgentObject(this), QDBusConnection::ExportAllSlots);
        // polkitd uruchomiony ponownie (np. aktualizacja) nie pamięta agentów
        auto *w = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
            if (m_registering || owner == m_authority) return;      // nasza rejestracja właśnie go uruchomiła
            m_authority.clear();
            cancelAll();
            if (!owner.isEmpty()) registerAgent();
        });
    }
    QString locale;
    for (const char *v : { "LC_ALL", "LC_MESSAGES", "LANG" }) if (locale.isEmpty()) locale = qEnvironmentVariable(v);
    if (locale.isEmpty()) locale = QStringLiteral("pl_PL.UTF-8");
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kAuthorityPath, kAuthority, QStringLiteral("RegisterAuthenticationAgent"));
    m << QVariant::fromValue(PolkitIdentity { QStringLiteral("unix-session"), { { QStringLiteral("session-id"), session } } }) << locale << kAgentPath;
    m_registering = true;
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *cw) {
        const QDBusPendingReply<> r = *cw;
        cw->deleteLater();
        m_registering = false;
        if (r.isError()) { emit unavailable(r.error().message()); return; }
        // odpowiedź metody nie podaje w Qt nadawcy – pytamy magistralę (nie polkitd, więc od razu)
        m_authority = QDBusConnection::systemBus().interface()->serviceOwner(kService).value();
        qInfo("kafel: agent polkit – własny (okno z hasłem administratora)");
    });
}

QVariantList PolkitAgent::usersFor(const PolkitIdentityList &identities, uint self)
{
    QList<uint> uids;
    auto add = [&uids](uint u) { if (!uids.contains(u)) uids << u; };
    for (const PolkitIdentity &i : identities) {
        if (i.kind == QLatin1String("unix-user")) {
            bool ok = false;
            const uint u = i.details.value(QStringLiteral("uid")).toUInt(&ok);
            if (ok) add(u);
        } else if (i.kind == QLatin1String("unix-group")) {
            const group *g = ::getgrgid(i.details.value(QStringLiteral("gid")).toUInt());
            QList<QByteArray> names;
            for (char **n = g ? g->gr_mem : nullptr; n && *n; ++n) names << *n;
            for (const QByteArray &n : names) if (const passwd *pw = ::getpwnam(n.constData())) add(pw->pw_uid);
        }
    }
    auto rank = [self](uint u) { return u == self ? 0 : u != 0 ? 1 : 2; };
    std::stable_sort(uids.begin(), uids.end(), [&](uint a, uint b) { return rank(a) < rank(b); });
    QVariantList out;
    for (const uint u : std::as_const(uids)) {
        const passwd *pw = ::getpwuid(u);
        if (!pw) continue;
        const QString name = QString::fromLocal8Bit(pw->pw_name), full = QString::fromLocal8Bit(pw->pw_gecos).section(',', 0, 0).trimmed();
        out << QVariantMap { { "id", int(u) }, { "name", name },
                             { "label", full.isEmpty() || full == name ? name : full + QStringLiteral(" (") + name + QLatin1Char(')') } };
    }
    return out;
}

void PolkitAgent::begin(const QString &actionId, const QString &message, const PolkitDetails &details, const QString &cookie,
                        const PolkitIdentityList &identities, const Done &done)
{
    Request r { actionId, message, {}, details.value(QStringLiteral("command_line")).simplified().left(400), cookie, usersFor(identities, ::getuid()), done };
    if (r.users.isEmpty()) { done(true); return; }
    // kto prosi: subject – program, którego dotyczy prośba (caller to zwykle usługa, np. timedated)
    for (const char *key : { "polkit.subject-pid", "polkit.caller-pid" }) {
        const uint pid = details.value(QLatin1String(key)).toUInt();
        if (!pid) continue;
        QString name = QFileInfo(QFile::symLinkTarget(QStringLiteral("/proc/%1/exe").arg(pid))).fileName();
        if (name.isEmpty()) {           // cudzy proces (pkexec): sama nazwa
            QFile comm(QStringLiteral("/proc/%1/comm").arg(pid));
            if (comm.open(QIODevice::ReadOnly)) name = QString::fromUtf8(comm.readAll()).trimmed();
        }
        if (name.isEmpty()) continue;
        r.program = QStringLiteral("%1 (PID %2)").arg(name.left(80)).arg(pid);
        break;
    }
    m_queue << r;
    if (m_queue.size() == 1) startFirst();
}

void PolkitAgent::startFirst()
{
    m_attempts = 0;
    m_error.clear();
    m_user = active() ? users().first().toMap().value(QStringLiteral("id")).toInt() : -1;
    if (active()) startHelper();
    else stopHelper();
    emit changed();
}

void PolkitAgent::stopHelper()
{
    if (m_helper) { m_helper->disconnect(this); m_helper->deleteLater(); m_helper = nullptr; }
    m_prompt.clear(); m_info.clear();
    m_busy = m_echo = m_canRetry = m_answered = false;
}

void PolkitAgent::startHelper()
{
    stopHelper();
    QString name;
    for (const QVariant &u : users()) if (u.toMap().value(QStringLiteral("id")).toInt() == m_user) name = u.toMap().value(QStringLiteral("name")).toString();
    m_helper = new PolkitHelper(this);
    connect(m_helper, &PolkitHelper::prompt, this, [this](const QString &text, bool echo) {
        // pomocnik działa bez polskiego języka; zwykłe pytanie o hasło podpisujemy po swojemu
        static const QRegularExpression plain(QStringLiteral("^(password|hasło)( for .+)?:?$"), QRegularExpression::CaseInsensitiveOption);
        m_prompt = text.isEmpty() || plain.match(text).hasMatch() ? QStringLiteral("Hasło") : text;
        m_echo = echo;
        m_busy = false;
        emit changed();
    });
    connect(m_helper, &PolkitHelper::info, this, [this](const QString &text, bool error) {
        (error ? m_error : m_info) = text;
        emit changed();
    });
    connect(m_helper, &PolkitHelper::finished, this, &PolkitAgent::helperFinished);
    if (!m_helper->start(name, m_queue.first().cookie)) {
        qWarning("kafel: nie udało się uruchomić pomocnika polkit");
        stopHelper();
        m_error = QStringLiteral("Nie udało się uruchomić sprawdzania hasła.");
        m_canRetry = true;
    }
}

void PolkitAgent::helperFinished(bool ok)
{
    if (!active()) return;
    if (ok) { finish(false); return; }
    const bool answered = m_answered;
    if (answered && ++m_attempts >= kMaxAttempts) { emit rejected(); finish(false); return; }
    const QString said = m_error;
    if (answered) startHelper();                    // nowe pytanie o hasło
    else { stopHelper(); m_canRetry = true; }       // np. konto zablokowane: bez pętli, ponawia użytkownik
    m_error = !said.isEmpty() ? said : answered ? QStringLiteral("Nieprawidłowe hasło") : QStringLiteral("Nie udało się potwierdzić tożsamości.");
    emit changed();
    emit rejected();
}

void PolkitAgent::finish(bool cancelled)
{
    stopHelper();
    const Request r = m_queue.takeFirst();
    startFirst();
    r.done(cancelled);
}

void PolkitAgent::submit(const QString &text)
{
    if (!m_helper || m_prompt.isEmpty() || m_busy) return;
    m_busy = m_answered = true;
    m_error.clear();
    m_prompt.clear();
    emit changed();
    m_helper->answer(text);
}

void PolkitAgent::cancel() { if (active()) finish(true); }

void PolkitAgent::selectUser(int uid)
{
    if (!active() || uid == m_user) return;
    for (const QVariant &u : users())
        if (u.toMap().value(QStringLiteral("id")).toInt() == uid) { m_user = uid; m_error.clear(); startHelper(); emit changed(); return; }
}

void PolkitAgent::retry()
{
    if (!active() || !m_canRetry) return;
    m_error.clear();
    startHelper();
    emit changed();
}

bool PolkitAgent::cancelCookie(const QString &cookie)
{
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue[i].cookie != cookie) continue;
        if (i == 0) finish(true);
        else m_queue.takeAt(i).done(true);
        return true;
    }
    return false;
}

void PolkitAgent::cancelAll()
{
    while (m_queue.size() > 1) m_queue.takeLast().done(true);
    cancel();
}

// ---------------------------------------------------------------- D-Bus

bool PolkitAgentObject::fromAuthority()
{
    if (!m_agent->authority().isEmpty() && message().service() == m_agent->authority()) return true;
    sendErrorReply(QDBusError::AccessDenied, QStringLiteral("Only the polkit authority may call this method"));
    return false;
}

void PolkitAgentObject::BeginAuthentication(const QString &action_id, const QString &msg, const QString &, const PolkitDetails &details,
                                            const QString &cookie, const PolkitIdentityList &identities)
{
    if (!fromAuthority()) return;
    setDelayedReply(true);
    const QDBusMessage call = message();
    QDBusConnection bus = connection();
    m_agent->begin(action_id, msg, details, cookie, identities, [call, bus](bool cancelled) mutable {
        bus.send(cancelled ? call.createErrorReply(QStringLiteral("org.freedesktop.PolicyKit1.Error.Cancelled"), QStringLiteral("Anulowano"))
                           : call.createReply());
    });
}

void PolkitAgentObject::CancelAuthentication(const QString &cookie)
{
    if (!fromAuthority()) return;
    if (!m_agent->cancelCookie(cookie))
        sendErrorReply(QStringLiteral("org.freedesktop.PolicyKit1.Error.Failed"), QStringLiteral("No pending request for this cookie"));
}
