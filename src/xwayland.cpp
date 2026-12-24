#include "xwayland.h"
#include "distro.h"
#include "recovery.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSocketNotifier>
#include <QStandardPaths>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static QString lockPath(int n) { return QStringLiteral("/tmp/.X%1-lock").arg(n); }
static QString socketPath(int n) { return QStringLiteral("/tmp/.X11-unix/X%1").arg(n); }

XWayland::XWayland(QObject *parent)
    : QObject(parent)
{
}

XWayland::~XWayland()
{
    stop();
}

QString XWayland::satelliteBinary()
{
    const QString env = qEnvironmentVariable("KAFEL_XWAYLAND_SATELLITE");
    if (!env.isEmpty())
        return env;
    return QStandardPaths::findExecutable(QStringLiteral("xwayland-satellite"));
}

qint64 XWayland::pid() const
{
    return m_process ? m_process->processId() : 0;
}

// Gniazdo nasłuchujące; path zaczynające się od '\0' = przestrzeń abstrakcyjna.
static int listenSocket(const QByteArray &path)
{
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;
    sockaddr_un addr {};
    addr.sun_family = AF_UNIX;
    if (path.size() >= int(sizeof(addr.sun_path))) {
        ::close(fd);
        return -1;
    }
    std::memcpy(addr.sun_path, path.constData(), path.size());
    const socklen_t len = socklen_t(offsetof(sockaddr_un, sun_path) + path.size() + (path.startsWith('\0') ? 0 : 1));
    if (::bind(fd, reinterpret_cast<sockaddr *>(&addr), len) != 0 || ::listen(fd, 1) != 0) {
        const int error = errno;
        ::close(fd);
        errno = error;
        return -1;
    }
    return fd;
}

// Ekran po Kaflu, który przed chwilą padł w tej sesji: blokada z jego PID i gniazdo są do zabrania, żeby programy, które
// przeżyły, dalej miały dobry DISPLAY. Cudzych blokad nie oceniamy – PID z innej przestrzeni procesów (kontener) wyglądałby na martwy.
static bool dropStaleDisplay(int n)
{
    const qint64 previous = Recovery::previousPid();
    QFile lock(lockPath(n));
    if (previous <= 0 || !lock.open(QIODevice::ReadOnly) || QFileInfo(lock).ownerId() != ::getuid()
        || lock.readAll().trimmed().toLongLong() != previous)
        return false;
    QFile::remove(socketPath(n));
    return lock.remove();
}

bool XWayland::reserveDisplay(int n)
{
    const bool stale = dropStaleDisplay(n);
    if (QFile::exists(socketPath(n)))
        return false;
    // Plik blokady jak w serwerze X: PID w 10 znakach + '\n'; O_EXCL – nie nadpisujemy cudzej blokady.
    const QByteArray lock = QFile::encodeName(lockPath(n));
    const int lfd = ::open(lock.constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0444);
    if (lfd < 0)
        return false;
    const QByteArray pidText = QByteArray::number(qint64(::getpid())).rightJustified(10, ' ') + '\n';
    const bool written = ::write(lfd, pidText.constData(), pidText.size()) == pidText.size();
    ::close(lfd);
    if (!written) {
        ::unlink(lock.constData());
        return false;
    }

    ::mkdir("/tmp/.X11-unix", 01777);
    const QByteArray path = QFile::encodeName(socketPath(n));
    m_fdAbstract = listenSocket(QByteArray(1, '\0') + path);
    // xwayland-satellite po poprzednim Kaflu kończy się dopiero, gdy zauważy zerwane połączenie – trzyma gniazdo jeszcze chwilę
    for (int i = 0; stale && m_fdAbstract < 0 && errno == EADDRINUSE && i < 20; ++i) {
        ::usleep(50000);
        m_fdAbstract = listenSocket(QByteArray(1, '\0') + path);
    }
    m_fdUnix = listenSocket(path);
    if (m_fdUnix < 0 || m_fdAbstract < 0) {
        if (m_fdUnix >= 0) {
            ::close(m_fdUnix);
            ::unlink(path.constData());
        }
        if (m_fdAbstract >= 0)
            ::close(m_fdAbstract);
        m_fdUnix = m_fdAbstract = -1;
        ::unlink(lock.constData());
        return false;
    }
    m_number = n;
    m_display = QStringLiteral(":%1").arg(n);
    return true;
}

void XWayland::releaseDisplay()
{
    if (m_number < 0)
        return;
    delete m_notUnix;
    delete m_notAbstract;
    m_notUnix = m_notAbstract = nullptr;
    if (m_fdUnix >= 0)
        ::close(m_fdUnix);
    if (m_fdAbstract >= 0)
        ::close(m_fdAbstract);
    m_fdUnix = m_fdAbstract = -1;
    ::unlink(QFile::encodeName(socketPath(m_number)).constData());
    ::unlink(QFile::encodeName(lockPath(m_number)).constData());
    m_number = -1;
    m_display.clear();
}

bool XWayland::start(const QString &waylandSocket)
{
    if (available())
        return true;
    if (satelliteBinary().isEmpty()) {
        qInfo("kafel: brak xwayland-satellite – programy X11 nie będą działać (%s)",
              qPrintable(Distro::installCommand({ QStringLiteral("xwayland-satellite") })));
        return false;
    }
    if (QStandardPaths::findExecutable(QStringLiteral("Xwayland")).isEmpty()) {
        qInfo("kafel: brak Xwayland – programy X11 nie będą działać (%s)", qPrintable(Distro::installCommand({ QStringLiteral("xwayland") })));
        return false;
    }
    m_waylandSocket = waylandSocket;
    for (int n = 0; n < 64 && !available(); ++n)
        reserveDisplay(n);
    if (!available()) {
        qWarning("kafel: XWayland: nie udało się zarezerwować wolnego ekranu X");
        return false;
    }
    m_notUnix = new QSocketNotifier(m_fdUnix, QSocketNotifier::Read, this);
    m_notAbstract = new QSocketNotifier(m_fdAbstract, QSocketNotifier::Read, this);
    connect(m_notUnix, &QSocketNotifier::activated, this, &XWayland::spawn);
    connect(m_notAbstract, &QSocketNotifier::activated, this, &XWayland::spawn);
    qInfo("kafel: XWayland: ekran %s czeka na programy X11 (xwayland-satellite na żądanie)", qPrintable(m_display));
    return true;
}

void XWayland::arm(bool on)
{
    if (m_notUnix)
        m_notUnix->setEnabled(on);
    if (m_notAbstract)
        m_notAbstract->setEnabled(on);
}

void XWayland::spawn()
{
    if (m_process || !available())
        return;
    // satellite padł kilka razy zaraz po starcie – nie próbujemy w kółko (program X11 dostanie odmowę połączenia)
    if (m_quickFailures >= 3) {
        arm(false);
        qWarning("kafel: XWayland: xwayland-satellite ciągle się kończy – wyłączam programy X11 do końca sesji");
        releaseDisplay();
        return;
    }
    arm(false);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("WAYLAND_DISPLAY"), m_waylandSocket);
    env.remove(QStringLiteral("DISPLAY"));
    for (const QString &k : env.keys())
        if (k.startsWith(QLatin1String("KAFEL_")) || k.startsWith(QLatin1String("QT_")))
            env.remove(k);

    m_process = new QProcess(this);
    m_process->setProgram(satelliteBinary());
    m_process->setArguments({ m_display,
                              QStringLiteral("-listenfd"), QString::number(m_fdUnix),
                              QStringLiteral("-listenfd"), QString::number(m_fdAbstract) });
    m_process->setProcessEnvironment(env);
    m_process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    m_process->setStandardOutputFile(QProcess::nullDevice());
    // gniazda mają FD_CLOEXEC (nie trafiają do zwykłych programów) – w satellite muszą przetrwać exec
    const int fds[2] = { m_fdUnix, m_fdAbstract };
    m_process->setChildProcessModifier([fds] {
        for (int fd : fds)
            ::fcntl(fd, F_SETFD, ::fcntl(fd, F_GETFD) & ~FD_CLOEXEC);
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        qInfo("kafel: XWayland: xwayland-satellite zakończony (%s %d)",
              status == QProcess::CrashExit ? "awaria, sygnał" : "kod", code);    // bez tłumaczenia
        if (QDateTime::currentMSecsSinceEpoch() - m_startedAt < 5000)
            ++m_quickFailures;
        else
            m_quickFailures = 0;
        m_process->deleteLater();
        m_process = nullptr;
        emit runningChanged();
        arm(true);   // następny program X11 uruchomi go ponownie
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        qWarning("kafel: XWayland: nie udało się uruchomić %s", qPrintable(satelliteBinary()));
        m_process->deleteLater();
        m_process = nullptr;
        emit runningChanged();
        releaseDisplay();
    });
    m_startedAt = QDateTime::currentMSecsSinceEpoch();
    qInfo("kafel: XWayland: program X11 łączy się z %s – uruchamiam xwayland-satellite", qPrintable(m_display));
    m_process->start();
    emit runningChanged();
}

void XWayland::stop()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->terminate();
        if (!m_process->waitForFinished(1500))
            m_process->kill();
        delete m_process;
        m_process = nullptr;
    }
    releaseDisplay();
}
