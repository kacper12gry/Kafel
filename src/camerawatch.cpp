#include "camerawatch.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QSocketNotifier>
#include <QThreadPool>

#include <sys/inotify.h>
#include <unistd.h>

CameraWatch::CameraWatch(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(600);           // przeglądarki przy starcie tylko zaglądają do kamer – to nie jest używanie
    connect(&m_timer, &QTimer::timeout, this, &CameraWatch::scan);
}

CameraWatch::~CameraWatch() { if (m_fd >= 0) ::close(m_fd); }

void CameraWatch::start()
{
    if (m_fd >= 0) return;
    m_fd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_fd < 0) return;
    ::inotify_add_watch(m_fd, "/dev", IN_CREATE | IN_DELETE | IN_ATTRIB);       // podłączona kamera USB; IN_ATTRIB – udev nadał prawa
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &CameraWatch::read);
    watchDevices();
    scan();
}

void CameraWatch::watchDevices()
{
    const QStringList devices = QDir(QStringLiteral("/dev")).entryList({ QStringLiteral("video*") }, QDir::System | QDir::Files);
    // ten sam plik drugi raz tylko odświeża obserwację
    for (const QString &d : devices) ::inotify_add_watch(m_fd, QFile::encodeName(QStringLiteral("/dev/") + d).constData(), IN_OPEN | IN_CLOSE);
    if (m_present == !devices.isEmpty()) return;
    m_present = !devices.isEmpty();
    emit changed();
}

void CameraWatch::read()
{
    alignas(inotify_event) char buf[8192];
    bool devices = false, use = false;
    for (ssize_t n; (n = ::read(m_fd, buf, sizeof buf)) > 0;)
        for (char *p = buf; p < buf + n;) {
            const auto *e = reinterpret_cast<const inotify_event *>(p);
            if (e->len) devices = devices || !qstrncmp(e->name, "video", 5);     // zdarzenia z /dev mają nazwę
            else use = use || (e->mask & (IN_OPEN | IN_CLOSE | IN_Q_OVERFLOW));
            p += sizeof(inotify_event) + e->len;
        }
    if (devices) watchDevices();
    if (devices || use) m_timer.start();
}

void CameraWatch::scan()
{
    if (m_scanning) { m_again = true; return; }
    m_scanning = true;
    QThreadPool::globalInstance()->start([self = QPointer<CameraWatch>(this)] {
        const QStringList found = holders();
        QMetaObject::invokeMethod(qApp, [self, found] {
            if (!self) return;
            self->m_scanning = false;
            if (self->m_again) { self->m_again = false; self->m_timer.start(); }
            if (found == self->m_users) return;
            self->m_users = found;
            emit self->changed();
        });
    });
}

QString CameraWatch::appFromCgroup(const QString &cgroup)
{
    static const QRegularExpression re(QStringLiteral("/app-(?:flatpak-|dbus-:[^-]*-|gnome-|KDE-|Kafel-)?([^/]+?)(?:-\\d+\\.scope|@[^/]*\\.service|\\.scope|\\.service)\\s*$"), QRegularExpression::MultilineOption);
    QString id = re.match(cgroup).captured(1);
    return id.replace(QLatin1String("\\x2d"), QLatin1String("-"));
}

QStringList CameraWatch::holders(const QString &proc, const QString &device)
{
    QStringList out;
    const QByteArray prefix = QFile::encodeName(device);
    const auto text = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(f.readAll()) : QString(); };
    const QStringList pids = QDir(proc).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &pid : pids) {
        if (!pid.at(0).isDigit()) continue;
        const QString dir = proc + QLatin1Char('/') + pid, fdDir = dir + QStringLiteral("/fd/");
        const QStringList fds = QDir(fdDir).entryList(QDir::AllEntries | QDir::System | QDir::Hidden | QDir::NoDotAndDotDot);
        const bool holds = std::any_of(fds.begin(), fds.end(), [&](const QString &fd) {
            char buf[64];
            const ssize_t n = ::readlink(QFile::encodeName(fdDir + fd).constData(), buf, sizeof buf);
            return n > prefix.size() && !qstrncmp(buf, prefix.constData(), size_t(prefix.size()));
        });
        if (!holds) continue;
        const QString comm = text(dir + QStringLiteral("/comm")).trimmed();
        if (comm == QLatin1String("pipewire") || comm == QLatin1String("wireplumber")) continue;    // pośrednik – właściwy program zna PipeWire
        const QString app = appFromCgroup(text(dir + QStringLiteral("/cgroup")));
        const QString exe = QFileInfo(QFile::symLinkTarget(dir + QStringLiteral("/exe")).remove(QLatin1String(" (deleted)"))).fileName();
        // program uruchomiony z terminala jest w grupie terminala – wtedy ważniejsze polecenie
        const bool terminal = app.contains(QLatin1String("terminal"), Qt::CaseInsensitive) || app.contains(QLatin1String("konsole"), Qt::CaseInsensitive) || app.contains(QLatin1String("ptyxis"), Qt::CaseInsensitive);
        out << (!app.isEmpty() && !terminal ? app : !exe.isEmpty() ? exe : comm);
    }
    out.removeAll(QString());
    out.removeDuplicates();
    out.sort();
    return out;
}
