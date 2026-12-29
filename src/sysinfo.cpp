#include "sysinfo.h"
#include "translator.h"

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

QString SysInfo::pciName(const QString &vendor, const QString &device, const QString &file)
{
    const QByteArray v = vendor.mid(2).toLower().toLatin1(), d = device.mid(2).toLower().toLatin1();
    if (v.size() != 4 || d.size() != 4) return {};
    for (const QString &path : file.isEmpty() ? QStringList{ "/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids", "/usr/share/pci.ids" } : QStringList{ file }) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) continue;
        QString maker;
        while (!f.atEnd()) {
            const QByteArray l = f.readLine();
            if (l.startsWith('#') || l.trimmed().isEmpty()) continue;
            if (maker.isEmpty()) { if (l.startsWith(v + "  ")) maker = QString::fromUtf8(l.mid(6)).trimmed(); continue; }
            if (!l.startsWith('\t')) break;                                         // następny producent
            if (!l.startsWith('\t' + d + "  ")) continue;
            QString name = QString::fromUtf8(l.mid(7)).trimmed();
            // „Navi 23 [Radeon RX 6600]” – nazwa handlowa jest w nawiasie
            if (const int open = name.lastIndexOf('['); open >= 0 && name.endsWith(']')) name = name.mid(open + 1).chopped(1);
            maker = v == "1002" ? QStringLiteral("AMD") : v == "8086" ? QStringLiteral("Intel") : v == "10de" ? QStringLiteral("NVIDIA") : maker;
            return name.startsWith(maker) ? name : maker + QLatin1Char(' ') + name;
        }
        return {};
    }
    return {};
}

QString SysInfo::modelName(const QString &vendor, const QString &product, const QString &version)
{
    const auto real = [](const QString &s) {                                       // składaki mają tu zapychacze
        static const QStringList filler { "to be filled by o.e.m.", "system product name", "system manufacturer", "system version", "default string",
                                          "not applicable", "not specified", "none", "o.e.m.", "oem", "invalid", "unknown" };
        return filler.contains(s.trimmed().toLower()) ? QString() : s.trimmed();
    };
    QString maker = real(vendor), name = real(product);
    // Lenovo: product_name to numer typu („82XX”), a nazwa jest w wersji
    if (maker.compare(QLatin1String("LENOVO"), Qt::CaseInsensitive) == 0) {
        maker = QStringLiteral("Lenovo");
        if (const QString v = real(version); v.contains(QLatin1Char(' '))) name = v;
    }
    if (name.isEmpty()) return maker;
    return maker.isEmpty() || name.startsWith(maker, Qt::CaseInsensitive) ? name : maker + QLatin1Char(' ') + name;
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
    return tl("%1 min").arg(m);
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
