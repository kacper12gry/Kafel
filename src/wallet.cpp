#include "wallet.h"
#include "distro.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static bool serviceInstalled(const QString &name)
{
    return !QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("dbus-1/services/%1.service").arg(name)).isEmpty();
}

static bool enabled()
{
    QSettings rc(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kwalletrc"), QSettings::IniFormat);
    return rc.value(QStringLiteral("Wallet/Enabled"), true).toBool();
}

static bool loginModule()
{
    QStringList dirs { QStringLiteral("/usr/lib64/security"), QStringLiteral("/usr/lib/security"), QStringLiteral("/lib/security") };
    for (const QString &base : { QStringLiteral("/usr/lib"), QStringLiteral("/lib") })
        for (const QString &d : QDir(base).entryList({ QStringLiteral("*-linux-gnu*") }, QDir::Dirs)) dirs << base + QLatin1Char('/') + d + QStringLiteral("/security");
    for (const QString &d : std::as_const(dirs))
        for (const char *name : { "/pam_kwallet5.so", "/pam_kwallet6.so" })
            if (QFile::exists(d + QLatin1String(name))) return true;
    return false;
}

void Wallet::refresh()
{
    const QString service = QStringLiteral("org.kde.kwalletd6");
    const bool installed = serviceInstalled(service);
    m_status = { { QStringLiteral("installed"), installed }, { QStringLiteral("enabled"), enabled() },
                 { QStringLiteral("created"), QFile::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/kwalletd/kdewallet.kwl")) },
                 { QStringLiteral("login"), loginModule() }, { QStringLiteral("open"), QString() },
                 { QStringLiteral("command"), Distro::installCommand(installed ? QStringList { QStringLiteral("pam-kwallet") }
                                                                               : QStringList { QStringLiteral("kwallet"), QStringLiteral("pam-kwallet") }) } };
    emit changed();
    if (!installed || !enabled()) return;
    // isOpen() z kwalletd6 mówi tylko o jego własnych klientach; stan portfela zna magazyn sekretów. Bez uruchamiania go
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.secrets"), QStringLiteral("/org/freedesktop/secrets/collection/kdewallet"),
                                                       QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    call << QStringLiteral("org.freedesktop.Secret.Collection") << QStringLiteral("Locked");
    call.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> r = *w;
        if (r.isError()) return;
        m_status.insert(QStringLiteral("open"), r.value().variant().toBool() ? QStringLiteral("closed") : QStringLiteral("open"));
        emit changed();
    });
}

QByteArray Wallet::environmentBlock(const QStringList &current, const QStringList &extra)
{
    QStringList names;
    for (const QString &e : extra) names << e.section(QLatin1Char('='), 0, 0) + QLatin1Char('=');
    QByteArray out;
    const auto add = [&out](const QString &e) {
        // portfel czyta wiersz po wierszu – wartość z nowym wierszem podsunęłaby mu inną zmienną
        if (e.indexOf(QLatin1Char('=')) > 0 && !e.contains(QLatin1Char('\n'))) out += e.toLocal8Bit() + '\n';
    };
    for (const QString &e : current) {
        bool replaced = e.startsWith(QLatin1String("KAFEL_")) || e.startsWith(QLatin1String("QT_QPA_EGLFS")) || e.startsWith(QLatin1String("PAM_KWALLET"));
        for (const QString &n : std::as_const(names)) replaced |= e.startsWith(n);
        if (!replaced) add(e);
    }
    for (const QString &e : extra) add(e);
    return out;
}

bool Wallet::sendEnvironment(const QStringList &extra)
{
    const QByteArray path = qgetenv("PAM_KWALLET5_LOGIN");
    if (path.isEmpty()) return false;
    sockaddr_un address {};
    address.sun_family = AF_UNIX;
    if (path.size() >= int(sizeof address.sun_path)) return false;
    std::memcpy(address.sun_path, path.constData(), size_t(path.size()));
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    const timeval limit { 2, 0 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    bool ok = ::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0;
    const QByteArray data = environmentBlock(QProcess::systemEnvironment(), extra);
    for (qsizetype at = 0; ok && at < data.size();) {
        const ssize_t n = send(fd, data.constData() + at, size_t(data.size() - at), MSG_NOSIGNAL);
        if (n > 0) at += n; else ok = false;
    }
    ::close(fd);
    if (ok) qInfo("kafel: portfel haseł: środowisko sesji przekazane (hasło z logowania)");
    else qWarning("kafel: portfel haseł nie odebrał środowiska sesji – zapyta o hasło");
    return ok;
}

bool Wallet::isChromium(const QString &program)
{
    const QString path = QFileInfo(program.contains(QLatin1Char('/')) ? program : QStandardPaths::findExecutable(program)).canonicalFilePath();
    if (path.isEmpty()) return false;
    QDir dir = QFileInfo(path).dir();
    // skrypt startowy bywa w podkatalogu bin/ (VS Code)
    for (int i = 0; i < 2; ++i) {
        if (dir.exists(QStringLiteral("icudtl.dat")) && (dir.exists(QStringLiteral("chrome_100_percent.pak")) || dir.exists(QStringLiteral("resources.pak")))) return true;
        if (dir.dirName() != QLatin1String("bin") || !dir.cdUp() || dir.path() == QLatin1String("/usr")) break;
    }
    return false;
}

QString Wallet::passwordStoreArgument(const QString &program, const QStringList &arguments)
{
    // Kafel obok innej sesji: portfela na jego magistrali nie ma (Launcher::privateBusBlocked)
    if (qEnvironmentVariableIntValue("KAFEL_PRIVATE_BUS") == 1 || !serviceInstalled(QStringLiteral("org.kde.kwalletd6")) || !enabled()) return {};
    for (const QString &a : arguments) if (a.startsWith(QLatin1String("--password-store"))) return {};
    return isChromium(program) ? QStringLiteral("--password-store=kwallet6") : QString();
}
