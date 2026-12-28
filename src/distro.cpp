#include "distro.h"
#include "translator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QStandardPaths>

namespace {

QHash<QString, QString> osRelease(const QString &file = {})
{
    QHash<QString, QString> kv;
    for (const QString &path : file.isEmpty() ? QStringList{ QStringLiteral("/etc/os-release"), QStringLiteral("/usr/lib/os-release") } : QStringList{ file }) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) continue;
        for (const QString &line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            QString v = line.mid(eq + 1).trimmed();
            if (v.size() >= 2 && (v.startsWith(QLatin1Char('"')) || v.startsWith(QLatin1Char('\'')))) v = v.mid(1, v.size() - 2);
            kv.insert(line.left(eq).trimmed(), v);
        }
        break;
    }
    return kv;
}

QStringList multiarchDirs(const QString &base)
{
    QStringList out;
    for (const QString &d : QDir(base).entryList({ QStringLiteral("*-linux-gnu*"), QStringLiteral("*-linux-musl*") }, QDir::Dirs))
        out << base + QLatin1Char('/') + d;
    return out;
}

} // namespace

namespace Distro {

QString family()
{
    static const QString fam = [] {
        const auto os = osRelease();
        const QStringList ids = (os.value(QStringLiteral("ID")) + QLatin1Char(' ') + os.value(QStringLiteral("ID_LIKE"))).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString &id : ids) {
            if (id == QLatin1String("fedora") || id == QLatin1String("rhel") || id == QLatin1String("centos")) return QStringLiteral("fedora");
            if (id == QLatin1String("debian") || id == QLatin1String("ubuntu")) return QStringLiteral("debian");
            if (id == QLatin1String("arch") || id == QLatin1String("archlinux")) return QStringLiteral("arch");
            if (id.startsWith(QLatin1String("opensuse")) || id == QLatin1String("suse") || id == QLatin1String("sles")) return QStringLiteral("suse");
        }
        return QString();
    }();
    return fam;
}

QString prettyName()
{
    const auto os = osRelease();
    return os.value(QStringLiteral("PRETTY_NAME"), os.value(QStringLiteral("NAME"), QStringLiteral("Linux")));
}

QVariantMap about(const QString &file)
{
    const auto os = osRelease(file);
    const auto get = [&os](const char *key) { return os.value(QLatin1String(key)); };
    const QString id = get("ID").toLower(), variant = get("VARIANT");
    QString name = os.value(QStringLiteral("PRETTY_NAME"), os.value(QStringLiteral("NAME"), QStringLiteral("Linux")));
    if (const QString tail = QStringLiteral(" (") + variant + QLatin1Char(')'); !variant.isEmpty() && name.endsWith(tail)) name.chop(tail.size());
    // ID_LIKE: od najbliższej; znamy tylko te, które coś mówią
    QString base;
    for (const QString &like : get("ID_LIKE").toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        static const QHash<QString, QString> names { { "debian", "Debian" }, { "ubuntu", "Ubuntu" }, { "fedora", "Fedora" }, { "arch", "Arch Linux" },
                                                     { "rhel", "Red Hat Enterprise Linux" }, { "opensuse", "openSUSE" }, { "suse", "SUSE" } };
        if (like != id && names.contains(like) && !(id.startsWith(QLatin1String("opensuse")) && like.endsWith(QLatin1String("suse")))) { base = names.value(like); break; }
    }
    QStringList logos { get("LOGO") };
    if (!id.isEmpty()) logos << QStringLiteral("distributor-logo-") + id << id + QStringLiteral("-logo-icon") << id + QStringLiteral("-logo") << QStringLiteral("emblem-") + id;
    logos << QStringLiteral("distributor-logo");
    logos.removeAll(QString());
    logos.removeDuplicates();
    const QString site = get("HOME_URL");
    return { { "name", name }, { "variant", variant }, { "base", base }, { "logos", logos }, { "supportEnd", get("SUPPORT_END") },
             { "website", site.startsWith(QLatin1String("https://")) || site.startsWith(QLatin1String("http://")) ? site : QString() } };
}

QStringList helperDirs()
{
    static const QStringList dirs = [] {
        QStringList d { QStringLiteral("/usr/libexec"), QStringLiteral("/usr/local/libexec"), QStringLiteral("/usr/lib64/libexec"),
                        QStringLiteral("/usr/lib/libexec") };
        for (const QString &m : multiarchDirs(QStringLiteral("/usr/lib"))) d << m + QStringLiteral("/libexec") << m;
        d << QStringLiteral("/usr/lib") << QStringLiteral("/usr/lib64") << QStringLiteral("/usr/local/lib");
        QStringList existing;
        for (const QString &x : d) if (QFileInfo(x).isDir()) existing << x;
        return existing;
    }();
    return dirs;
}

QString findHelper(const QString &name, const QStringList &subdirs)
{
    const QString inPath = QStandardPaths::findExecutable(name);
    if (!inPath.isEmpty()) return inPath;
    QStringList subs { QString() };
    subs += subdirs;
    for (const QString &dir : helperDirs())
        for (const QString &sub : subs) {
            const QString p = sub.isEmpty() ? dir + QLatin1Char('/') + name : dir + QLatin1Char('/') + sub + QLatin1Char('/') + name;
            const QFileInfo fi(p);
            if (fi.isFile() && fi.isExecutable()) return p;
        }
    return {};
}

QString pamServiceFile(const QString &service)
{
    for (const char *dir : { "/etc/pam.d", "/usr/lib/pam.d", "/usr/etc/pam.d", "/lib/pam.d" }) {
        const QString p = QLatin1String(dir) + QLatin1Char('/') + service;
        if (QFile::exists(p)) return p;
    }
    return {};
}

QString installCommand(const QStringList &packages)
{
    // nazwa logiczna -> { fedora, debian, arch, suse }; pusta = brak pakietu w tej dystrybucji
    static const QHash<QString, QStringList> names {
        { QStringLiteral("xwayland-satellite"), { "xwayland-satellite", "", "xwayland-satellite", "xwayland-satellite" } },
        { QStringLiteral("xwayland"), { "xorg-x11-server-Xwayland", "xwayland", "xorg-xwayland", "xwayland" } },
        { QStringLiteral("polkit-agent"), { "polkit-kde", "polkit-kde-agent-1", "polkit-kde-agent", "polkit-kde-agent-6" } },
        { QStringLiteral("gsettings"), { "glib2", "libglib2.0-bin", "glib2", "glib2-tools" } },
        { QStringLiteral("ffmpeg"), { "ffmpeg-free", "ffmpeg", "ffmpeg", "ffmpeg" } },
        { QStringLiteral("kwallet"), { "kf6-kwallet", "kwallet6", "kwallet", "kwalletd6" } },
        { QStringLiteral("pam-kwallet"), { "pam-kwallet", "libpam-kwallet5", "kwallet-pam", "pam_kwallet6" } },
        { QStringLiteral("nmcli"), { "NetworkManager", "network-manager", "networkmanager", "NetworkManager" } },
        { QStringLiteral("nm-openvpn"), { "NetworkManager-openvpn", "network-manager-openvpn", "networkmanager-openvpn", "NetworkManager-openvpn" } },
    };
    const QString fam = family();
    const int col = fam == QLatin1String("fedora") ? 0 : fam == QLatin1String("debian") ? 1 : fam == QLatin1String("arch") ? 2
                  : fam == QLatin1String("suse") ? 3 : -1;
    QStringList pkgs, missing;
    for (const QString &p : packages) {
        const QString n = (col >= 0 && names.contains(p)) ? names.value(p).value(col) : p;
        if (n.isEmpty()) missing << p; else pkgs << n;
    }
    QString cmd;
    if (!pkgs.isEmpty()) {
        const QString list = pkgs.join(QLatin1Char(' '));
        if (fam == QLatin1String("fedora")) cmd = QStringLiteral("sudo dnf install ") + list;
        else if (fam == QLatin1String("debian")) cmd = QStringLiteral("sudo apt install ") + list;
        else if (fam == QLatin1String("arch")) cmd = QStringLiteral("sudo pacman -S ") + list;
        else if (fam == QLatin1String("suse")) cmd = QStringLiteral("sudo zypper install ") + list;
        else cmd = tl("zainstaluj pakiet: ") + list;
    }
    for (const QString &m : missing) {
        if (!cmd.isEmpty()) cmd += QStringLiteral("; ");
        cmd += m == QLatin1String("xwayland-satellite")
            ? tl("xwayland-satellite ze źródeł: cargo install --git https://github.com/Supreeeme/xwayland-satellite")
            : tl("%1 (brak pakietu w tej dystrybucji)").arg(m);
    }
    return cmd;
}

} // namespace Distro
