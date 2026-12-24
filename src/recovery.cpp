#include "recovery.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <wayland-server-core.h>

namespace {
QString g_socket;
int g_socketFd = -1;
int g_guardFd = -1;
int g_mode = 0;         // KAFEL_RECOVERED
qint64 g_previous = 0;

int takeFd(const char *name)
{
    bool ok = false;
    const int fd = qEnvironmentVariableIntValue(name, &ok);
    qunsetenv(name);
    if (!ok || fd < 3 || ::fcntl(fd, F_SETFD, FD_CLOEXEC) != 0) return -1;
    return fd;
}

QString statePath() { return qEnvironmentVariable("XDG_RUNTIME_DIR") + QLatin1Char('/') + g_socket + QStringLiteral(".recovery"); }
} // namespace

// QWaylandCompositor zawsze zakłada gniazdo sam, po nazwie. Definicja w pliku wykonywalnym przesłania tę z libwayland-server
// (jak wl_global_create w globalversion.cpp): dla gniazda strażnika podajemy gotowy deskryptor.
WL_EXPORT int wl_display_add_socket(struct wl_display *display, const char *name)
{
    if (g_socketFd >= 0 && name && g_socket == QString::fromUtf8(name)) {
        const int fd = g_socketFd;
        g_socketFd = -1;
        return wl_display_add_socket_fd(display, fd);
    }
    using Fn = int (*)(wl_display *, const char *);
    static Fn real = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "wl_display_add_socket"));
    return real ? real(display, name) : -1;
}

void Recovery::init()
{
    const QString name = qEnvironmentVariable("KAFEL_SOCKET");
    const int mode = qEnvironmentVariableIntValue("KAFEL_RECOVERED");
    const qint64 previous = qEnvironmentVariable("KAFEL_RECOVERED_PID").toLongLong();
    qunsetenv("KAFEL_SOCKET");
    qunsetenv("KAFEL_RECOVERED_PID");
    qunsetenv("KAFEL_RECOVERED");
    g_socketFd = takeFd("KAFEL_SOCKET_FD");
    g_guardFd = takeFd("KAFEL_GUARD_FD");
    if (g_socketFd < 0 || name.isEmpty()) return;
    g_socket = name;
    g_mode = mode;
    g_previous = mode > 0 ? previous : 0;
}

bool Recovery::guarded() { return !g_socket.isEmpty(); }
bool Recovery::active() { return g_mode > 0; }
bool Recovery::relaunch() const { return g_mode == 1; }
qint64 Recovery::previousPid() { return g_previous; }
QString Recovery::socketName() { return g_socket; }

void Recovery::ending()
{
    if (g_guardFd < 0) return;
    [[maybe_unused]] const auto r = ::write(g_guardFd, "E", 1);
    ::close(g_guardFd);
    g_guardFd = -1;
}

Recovery::Recovery(QObject *parent) : QObject(parent)
{
    if (!guarded()) return;
    if (active()) {
        QFile f(statePath());
        if (f.open(QIODevice::ReadOnly)) m_saved = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
        const QVariant locked = m_saved.value(QStringLiteral("locked"));
        m_locked = m_wasLocked = locked.typeId() != QMetaType::Bool || locked.toBool();
        // do pierwszego własnego zapisu zostaje stan poprzednika – także na wypadek następnej awarii
        m_layout = m_saved.value(QStringLiteral("layout")).toMap();
        m_processes = m_saved.value(QStringLiteral("processes")).toList();
        qInfo("kafel: start po awarii: okien %d, ekran %s", int(m_layout.value(QStringLiteral("windows")).toList().size()),
              m_wasLocked ? "zablokowany" : "odblokowany");
    }
    m_timer.setSingleShot(true);
    m_timer.setInterval(500);
    connect(&m_timer, &QTimer::timeout, this, &Recovery::write);
    // procesy kończą się bez naszej wiedzy; skrypt z autostartu, który zrobił swoje, nie może wystartować drugi raz
    m_refresh.setInterval(60000);
    connect(&m_refresh, &QTimer::timeout, this, [this] { if (processes && processes() != m_processes) write(); });
    m_refresh.start();
    write();
}

void Recovery::update(const QVariantMap &layout)
{
    if (!guarded()) return;
    m_layout = layout;
    if (!m_timer.isActive()) m_timer.start();
}

void Recovery::processesChanged() { if (guarded() && !m_timer.isActive()) m_timer.start(); }

void Recovery::setLocked(bool locked)
{
    if (!guarded() || locked == m_locked) return;
    m_locked = locked;
    write();
}

void Recovery::write()
{
    m_timer.stop();
    if (processes) m_processes = processes();
    const QVariantMap state { { QStringLiteral("locked"), m_locked }, { QStringLiteral("layout"), m_layout },
                              { QStringLiteral("processes"), m_processes } };
    QSaveFile f(statePath());
    bool ok = f.open(QIODevice::WriteOnly);
    if (ok) {
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.write(QJsonDocument(QJsonObject::fromVariantMap(state)).toJson(QJsonDocument::Compact));
        ok = f.commit();
    }
    if (ok) return;
    qWarning("kafel: stan na wypadek awarii niezapisany: %s", qPrintable(f.errorString()));
    QFile::remove(statePath());         // stary mówiłby nieprawdę o blokadzie; bez pliku następca pyta o hasło
}

double Recovery::startTime(qint64 pid)
{
    if (pid <= 0) return 0;
    QFile f(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return 0;
    const QByteArray line = f.readAll();
    const QByteArrayList rest = line.mid(line.lastIndexOf(')') + 2).split(' ');     // od pola 3 (stan)
    if (rest.size() < 20 || rest[0] == "Z" || rest[0] == "X") return 0;
    return rest[19].toDouble();                                                     // pole 22: starttime
}
