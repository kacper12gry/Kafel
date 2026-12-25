#include "sysinfo.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QLocale>
#include <QSysInfo>
#include <QThread>

#include <algorithm>

#include <pwd.h>
#include <unistd.h>

namespace {
QString readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
}

QString SysInfo::userName() const
{
    const passwd *pw = getpwuid(getuid());
    return pw ? QString::fromLocal8Bit(pw->pw_name) : qEnvironmentVariable("USER");
}

QString SysInfo::fullName() const
{
    const passwd *pw = getpwuid(getuid());
    const QString gecos = pw ? QString::fromLocal8Bit(pw->pw_gecos).section(',', 0, 0) : QString();
    return gecos.isEmpty() ? userName() : gecos;
}

QString SysInfo::hostName() const
{
    return QSysInfo::machineHostName();
}

QString SysInfo::kernel() const
{
    return QSysInfo::kernelVersion();
}

QString SysInfo::osName() const
{
    return QSysInfo::prettyProductName();
}

double SysInfo::memoryUsage() const
{
    qint64 total = 0, avail = 0;
    for (const QString &line : readFile("/proc/meminfo").split('\n')) {
        if (line.startsWith("MemTotal:"))
            total = line.split(' ', Qt::SkipEmptyParts).value(1).toLongLong();
        else if (line.startsWith("MemAvailable:"))
            avail = line.split(' ', Qt::SkipEmptyParts).value(1).toLongLong();
    }
    return total > 0 ? double(total - avail) / double(total) : 0.0;
}

QString SysInfo::memoryText() const
{
    qint64 total = 0, avail = 0;
    for (const QString &line : readFile("/proc/meminfo").split('\n')) {
        if (line.startsWith("MemTotal:"))
            total = line.split(' ', Qt::SkipEmptyParts).value(1).toLongLong();
        else if (line.startsWith("MemAvailable:"))
            avail = line.split(' ', Qt::SkipEmptyParts).value(1).toLongLong();
    }
    const QLocale loc;
    auto gb = [&](qint64 kb) { return loc.toString(kb / 1048576.0, 'f', 1); };
    return QStringLiteral("%1 / %2 GB").arg(gb(total - avail), gb(total));
}

QString SysInfo::uptimeText() const
{
    const qint64 secs = readFile("/proc/uptime").section(' ', 0, 0).toDouble();
    const qint64 d = secs / 86400, h = (secs % 86400) / 3600, m = (secs % 3600) / 60;
    if (d > 0)
        return QStringLiteral("%1 d %2 h").arg(d).arg(h);
    if (h > 0)
        return QStringLiteral("%1 h %2 min").arg(h).arg(m);
    return QStringLiteral("%1 min").arg(m);
}

double SysInfo::cpuLoad() const
{
    const double load = readFile("/proc/loadavg").section(' ', 0, 0).toDouble();
    const int cores = qMax(1, QThread::idealThreadCount());
    return qBound(0.0, load / cores, 1.0);
}

QVariantList SysInfo::images() const
{
    QVariantList out;
    QStringList seen;
    const QStringList filters { "*.jpg", "*.jpeg", "*.png", "*.webp" };      // wielkość liter bez znaczenia
    auto add = [&](const QString &path) {
        if (out.size() >= 160 || seen.contains(path))
            return;
        seen << path;
        out << QVariantMap { { "path", path }, { "name", QFileInfo(path).completeBaseName() } };
    };
    // obrazy użytkownika (płasko + jeden poziom podkatalogów), od najnowszych – przy wielu zrzutach ekranu nowy obraz
    // nie może wypaść poza listę
    QStringList userDirs { QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                           QDir::homePath() + "/Obrazy", QDir::homePath() + "/Pictures" };
    userDirs.removeDuplicates();
    QFileInfoList own;
    for (const QString &d : std::as_const(userDirs)) {
        const QDir dir(d);
        own << dir.entryInfoList(filters, QDir::Files);
        for (const QFileInfo &sub : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            own << QDir(sub.absoluteFilePath()).entryInfoList(filters, QDir::Files);
    }
    std::stable_sort(own.begin(), own.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() > b.lastModified(); });
    for (const QFileInfo &f : std::as_const(own).first(std::min<qsizetype>(own.size(), 100))) add(f.absoluteFilePath());
    // tapety KDE: /usr/share/wallpapers/<nazwa>/contents/images/<rozdzielczość>.jpg – po jednej, największej
    for (const QFileInfo &theme : QDir("/usr/share/wallpapers").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFileInfoList imgs = QDir(theme.absoluteFilePath() + "/contents/images").entryInfoList(filters, QDir::Files, QDir::Size);
        if (!imgs.isEmpty())
            add(imgs.first().absoluteFilePath());
    }
    // /usr/share/backgrounds (Fedora, GNOME, Debian)
    QDirIterator it("/usr/share/backgrounds", filters, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        add(it.next());
    return out;
}
