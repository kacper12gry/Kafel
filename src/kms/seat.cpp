#include "seat.h"

#include <QSocketNotifier>

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
extern "C" {
#include <libseat.h>
}
#include <unistd.h>

QByteArray Seat::drmCardPath;

Seat *Seat::instance()
{
    static Seat *s = new Seat;
    return s;
}

Seat::Seat(QObject *parent) : QObject(parent) {}

static void seatLog(libseat_log_level level, const char *fmt, va_list args)
{
    if (level > LIBSEAT_LOG_LEVEL_INFO) return;
    char buf[512];
    vsnprintf(buf, sizeof buf, fmt, args);
    fprintf(stderr, "kafel: libseat: %s\n", buf);
}

void Seat::onEnable(libseat *, void *data)
{
    auto *self = static_cast<Seat *>(data);
    self->m_active = true;
    fprintf(stderr, "kafel: konsola aktywna\n");
    if (self->m_started) emit self->resumed();
}

void Seat::onDisable(libseat *seat, void *data)
{
    auto *self = static_cast<Seat *>(data);
    self->m_active = false;
    fprintf(stderr, "kafel: konsola nieaktywna (przełączenie VT)\n");
    if (self->m_started) emit self->paused();     // odbiorcy przestają rysować i zamykają wejście
    libseat_disable_seat(seat);
}

bool Seat::open()
{
    if (m_seat) return true;
    libseat_set_log_handler(seatLog);
    libseat_set_log_level(LIBSEAT_LOG_LEVEL_ERROR);
    static const libseat_seat_listener listener { &Seat::onEnable, &Seat::onDisable };
    m_seat = libseat_open_seat(const_cast<libseat_seat_listener *>(&listener), this);
    if (!m_seat) {
        fprintf(stderr, "kafel: libseat: nie udało się otworzyć miejsca (sesja bez logind/seatd?)\n");
        return false;
    }
    // logind/seatd włącza miejsce od razu, gdy nasza konsola jest aktywna – czekamy na to (maks. ok. 5 s)
    for (int i = 0; i < 50 && !m_active; ++i)
        if (libseat_dispatch(m_seat, 100) < 0) break;
    if (!m_active) {
        fprintf(stderr, "kafel: libseat: miejsce nieaktywne (konsola w tle?)\n");
        libseat_close_seat(m_seat);
        m_seat = nullptr;
        return false;
    }
    fprintf(stderr, "kafel: miejsce %s otwarte (libseat)\n", libseat_seat_name(m_seat));
    return true;
}

QString Seat::name() const { return m_seat ? QString::fromUtf8(libseat_seat_name(m_seat)) : QString(); }

void Seat::startNotifier()
{
    if (!m_seat || m_notifier) return;
    m_started = true;
    m_notifier = new QSocketNotifier(libseat_get_fd(m_seat), QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &Seat::dispatch);
    dispatch();
}

void Seat::dispatch()
{
    if (m_seat && libseat_dispatch(m_seat, 0) < 0)
        fprintf(stderr, "kafel: libseat: błąd obsługi zdarzeń: %s\n", strerror(errno));
}

int Seat::openDevice(const QString &path)
{
    if (!m_seat) return -1;
    int fd = -1;
    const int id = libseat_open_device(m_seat, path.toLocal8Bit().constData(), &fd);
    if (id < 0 || fd < 0) {
        fprintf(stderr, "kafel: libseat: nie można otworzyć %s: %s\n", qPrintable(path), strerror(errno));
        return -1;
    }
    m_devices.insert(fd, id);
    return fd;
}

void Seat::closeDevice(int fd)
{
    const auto it = m_devices.find(fd);
    if (it == m_devices.end()) {
        ::close(fd);
        return;
    }
    if (m_seat) libseat_close_device(m_seat, it.value());
    m_devices.erase(it);
    ::close(fd);
}

void Seat::setDrmCard(const QString &path) { drmCardPath = path.toLocal8Bit(); }

void Seat::switchSession(int vt)
{
    if (!m_seat) return;
    if (libseat_switch_session(m_seat, vt) < 0)
        fprintf(stderr, "kafel: libseat: przełączenie na VT %d nieudane\n", vt);
    else
        dispatch();
}

// ---------------------------------------------------------------------------------------------------------
// eglfs_kms otwiera kartę zwykłym open64(ścieżka) – bez logind nie dostałby uprawnień ani roli DRM master.
// Otwarcie dokładnie tej ścieżki (Seat::drmCardPath) zwraca kopię deskryptora od libseat (ten sam opis pliku =
// rola master; logind odbiera i oddaje ją przy zmianie konsoli). Wszystkie inne wywołania idą wprost do glibc.
extern "C" {

static int realOpen(const char *path, int flags, mode_t mode)
{
    using Fn = int (*)(const char *, int, ...);
    static Fn fn = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "open64"));
    return fn(path, flags, mode);
}

static int hookedOpen(const char *path, int flags, mode_t mode)
{
    if (!Seat::drmCardPath.isEmpty() && path && Seat::drmCardPath == path && Seat::instance()->isOpen()) {
        static int seatFd = -1;          // logind wydaje urządzenie raz – kolejne otwarcia dostają kopię
        if (seatFd < 0) seatFd = Seat::instance()->openDevice(QString::fromLocal8Bit(path));
        if (seatFd < 0) { errno = EACCES; return -1; }
        return fcntl(seatFd, F_DUPFD_CLOEXEC, 0);
    }
    return realOpen(path, flags, mode);
}

__attribute__((visibility("default"))) int open64(const char *path, int flags, ...)
{
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap;
        va_start(ap, flags);
        mode = mode_t(va_arg(ap, int));
        va_end(ap);
    }
    return hookedOpen(path, flags, mode);
}

__attribute__((visibility("default"))) int open(const char *path, int flags, ...)
{
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap;
        va_start(ap, flags);
        mode = mode_t(va_arg(ap, int));
        va_end(ap);
    }
    return hookedOpen(path, flags, mode);
}

}
