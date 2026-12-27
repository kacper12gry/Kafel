#include "autostart.h"
#include "commandline.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace {

const QString kDesktop = QStringLiteral("Kafel");

QStringList readLines(const QString &path)
{
    if (path.isEmpty())
        return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
    return lines;
}

// [Desktop Entry]: klucz → wartość (bez komentarzy i innych sekcji)
QHash<QString, QString> parse(const QStringList &lines)
{
    QHash<QString, QString> kv;
    bool inEntry = false;
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('[')))
            inEntry = line == QLatin1String("[Desktop Entry]");
        else if (inEntry && !line.startsWith(QLatin1Char('#')) && line.contains(QLatin1Char('=')))
            kv.insert(line.section(QLatin1Char('='), 0, 0).trimmed(), line.section(QLatin1Char('='), 1).trimmed());
    }
    return kv;
}

QStringList list(const QString &value)
{
    QStringList out;
    for (const QString &s : value.split(QLatin1Char(';'), Qt::SkipEmptyParts))
        if (!s.trimmed().isEmpty()) out << s.trimmed();
    return out;
}

bool isTrue(const QString &v) { return v.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0; }

QString localized(const QHash<QString, QString> &kv, const QString &key)
{
    const QString loc = QLocale().name();                           // np. pl_PL (domyślnie język systemu)
    for (const QString &k : { key + QLatin1Char('[') + loc + QLatin1Char(']'),
                              key + QLatin1Char('[') + loc.section(QLatin1Char('_'), 0, 0) + QLatin1Char(']'), key })
        if (kv.contains(k)) return kv.value(k);
    return {};
}

bool executable(const QString &program)
{
    if (program.isEmpty()) return false;
    if (program.contains(QLatin1Char('/'))) return QFileInfo(program).isExecutable();
    return !QStandardPaths::findExecutable(program).isEmpty();
}

QString systemPath(const QString &file)
{
    for (const QString &d : Autostart::systemDirs())
        if (QFile::exists(d + QLatin1Char('/') + file)) return d + QLatin1Char('/') + file;
    return {};
}

// Ustawia (value != null) albo usuwa klucz w sekcji [Desktop Entry]
void setKey(QStringList &lines, const QString &key, const QString &value, bool remove = false)
{
    int section = -1, sectionEnd = lines.size();
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (!t.startsWith(QLatin1Char('['))) continue;
        if (section >= 0) { sectionEnd = i; break; }
        if (t == QLatin1String("[Desktop Entry]")) section = i;
    }
    if (section < 0) {
        lines.prepend(QStringLiteral("[Desktop Entry]"));
        section = 0;
        sectionEnd = sectionEnd + 1;
    }
    for (int i = section + 1; i < sectionEnd; ++i) {
        if (lines.at(i).section(QLatin1Char('='), 0, 0).trimmed() != key || !lines.at(i).contains(QLatin1Char('=')))
            continue;
        if (remove) lines.removeAt(i);
        else lines[i] = key + QLatin1Char('=') + value;
        return;
    }
    if (!remove) {
        // za ostatnią niepustą linią sekcji
        int at = sectionEnd;
        while (at > section + 1 && lines.at(at - 1).trimmed().isEmpty()) --at;
        lines.insert(at, key + QLatin1Char('=') + value);
    }
}

// Programy z jednostek, które włącza graphical-session(-pre).target. Sam klucz X-systemd-skip nie wystarcza: bywa we wpisach,
// których jednostkę uruchamia tylko Plasma albo GNOME – w Kaflu nikt by ich nie włączył.
QSet<QString> sessionUnitPrograms()
{
    const QStringList dirs = Autostart::unitDirs();
    QSet<QString> units, out;
    for (const QString &d : dirs)
        for (const char *t : { "/graphical-session.target.wants", "/graphical-session-pre.target.wants" }) {
            const QStringList l = QDir(d + QLatin1String(t)).entryList({ QStringLiteral("*.service") }, QDir::Files | QDir::System);
            units += QSet<QString>(l.begin(), l.end());
        }
    for (const QString &u : std::as_const(units))
        for (const QString &d : dirs) {
            const QFileInfo fi(d + QLatin1Char('/') + u);
            if (!fi.exists() && !fi.isSymLink()) continue;
            for (const QString &line : readLines(fi.isFile() ? fi.filePath() : QString()))      // zamaskowana (→ /dev/null) = nic
                if (line.trimmed().startsWith(QLatin1String("ExecStart="))) {
                    QString program = QProcess::splitCommand(line.section(QLatin1Char('='), 1).trimmed()).value(0);
                    while (!program.isEmpty() && QStringLiteral("-@:+!|").contains(program.front())) program.remove(0, 1);
                    if (!program.isEmpty()) out.insert(QFileInfo(program).fileName());
                }
            break;                                           // ważniejszy katalog zasłania dalsze
        }
    return out;
}

} // namespace

namespace Autostart {

QString userDir()
{
    QString home = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (home.isEmpty()) home = QDir::homePath() + QStringLiteral("/.config");
    return home + QStringLiteral("/autostart");
}

QStringList systemDirs()
{
    QString dirs = qEnvironmentVariable("XDG_CONFIG_DIRS");
    if (dirs.isEmpty()) dirs = QStringLiteral("/etc/xdg");
    QStringList out;
    for (const QString &d : dirs.split(QLatin1Char(':'), Qt::SkipEmptyParts))
        out << d + QStringLiteral("/autostart");
    return out;
}

QStringList unitDirs()
{
    QString config = qEnvironmentVariable("XDG_CONFIG_HOME"), data = qEnvironmentVariable("XDG_DATA_HOME"), dirs = qEnvironmentVariable("KAFEL_UNIT_DIRS");
    if (!dirs.isEmpty()) return dirs.split(QLatin1Char(':'), Qt::SkipEmptyParts);                // testy
    if (config.isEmpty()) config = QDir::homePath() + QStringLiteral("/.config");
    if (data.isEmpty()) data = QDir::homePath() + QStringLiteral("/.local/share");
    return { config + QStringLiteral("/systemd/user"), QStringLiteral("/etc/systemd/user"), data + QStringLiteral("/systemd/user"),
             QStringLiteral("/usr/local/lib/systemd/user"), QStringLiteral("/usr/lib/systemd/user") };
}

QList<Entry> entries()
{
    const QSet<QString> units = sessionUnitPrograms();
    QList<Entry> out;
    QSet<QString> seen;
    const QStringList dirs = QStringList { userDir() } + systemDirs();
    for (int di = 0; di < dirs.size(); ++di) {
        const auto files = QDir(dirs.at(di)).entryInfoList({ QStringLiteral("*.desktop") }, QDir::Files, QDir::Name);
        for (const QFileInfo &fi : files) {
            if (seen.contains(fi.fileName())) continue;
            seen.insert(fi.fileName());
            const QHash<QString, QString> kv = parse(readLines(fi.absoluteFilePath()));
            if (kv.value(QStringLiteral("Type"), QStringLiteral("Application")) != QLatin1String("Application")) continue;
            if (kv.contains(QStringLiteral("OnlyShowIn")) && !list(kv.value(QStringLiteral("OnlyShowIn"))).contains(kDesktop))
                continue;                                    // program innego pulpitu
            if (kv.contains(QStringLiteral("TryExec")) && !executable(kv.value(QStringLiteral("TryExec"))))
                continue;                                    // niezainstalowany
            static const QRegularExpression fieldCodes(QStringLiteral("%[fFuUdDnNickvm]"));
            Entry e;
            e.file = fi.fileName();
            e.path = fi.absoluteFilePath();
            e.name = localized(kv, QStringLiteral("Name"));
            if (e.name.isEmpty()) e.name = fi.completeBaseName();
            e.comment = localized(kv, QStringLiteral("Comment"));
            e.icon = kv.value(QStringLiteral("Icon"));
            const QString exec = kv.value(QStringLiteral("Exec"));
            e.command = CommandLine::fromExec(exec, e.name, e.icon, e.path);
            if (e.command.isEmpty() || !executable(e.command.first())) continue;
            // „Mostek obrazu Xwayland” z KDE: chowa się wskazówkami, które rozumie tylko KWin – w Kaflu wisiałby jako puste okno.
            // Udostępnianie ekranu robi portal Kafla.
            if (QFileInfo(e.command.first()).fileName() == QLatin1String("xwaylandvideobridge")) continue;
            e.exec = QString(exec).remove(fieldCodes).simplified();
            e.hiddenEverywhere = isTrue(kv.value(QStringLiteral("Hidden")))
                                 || kv.value(QStringLiteral("X-GNOME-Autostart-enabled")).compare(QLatin1String("false"), Qt::CaseInsensitive) == 0;
            e.enabled = !e.hiddenEverywhere && !list(kv.value(QStringLiteral("NotShowIn"))).contains(kDesktop);
            e.systemd = isTrue(kv.value(QStringLiteral("X-systemd-skip"))) && units.contains(QFileInfo(e.command.first()).fileName());
            e.userEntry = di == 0 && systemPath(e.file).isEmpty();
            out << e;
        }
    }
    std::sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return out;
}

bool setEnabled(const QString &file, bool on)
{
    if (file.isEmpty() || file.contains(QLatin1Char('/'))) return false;
    const QString user = userDir() + QLatin1Char('/') + file;
    const QString sys = systemPath(file);
    QStringList lines = readLines(QFile::exists(user) ? user : sys);
    if (lines.isEmpty()) return false;
    const QHash<QString, QString> kv = parse(lines);

    QStringList notShow = list(kv.value(QStringLiteral("NotShowIn")));
    notShow.removeAll(kDesktop);
    if (!on) notShow << kDesktop;
    if (notShow.isEmpty()) setKey(lines, QStringLiteral("NotShowIn"), {}, true);
    else setKey(lines, QStringLiteral("NotShowIn"), notShow.join(QLatin1Char(';')) + QLatin1Char(';'));

    if (on) {
        // wyłączony we wszystkich pulpitach (np. w ustawieniach Plasmy): włączamy tylko dla Kafla
        const bool hidden = isTrue(kv.value(QStringLiteral("Hidden")));
        const bool gnomeOff = kv.value(QStringLiteral("X-GNOME-Autostart-enabled")).compare(QLatin1String("false"), Qt::CaseInsensitive) == 0;
        if (hidden || gnomeOff) {
            if (hidden) setKey(lines, QStringLiteral("Hidden"), {}, true);
            if (gnomeOff) setKey(lines, QStringLiteral("X-GNOME-Autostart-enabled"), {}, true);
            QStringList only = list(kv.value(QStringLiteral("OnlyShowIn")));
            if (!only.contains(kDesktop)) only << kDesktop;
            setKey(lines, QStringLiteral("OnlyShowIn"), only.join(QLatin1Char(';')) + QLatin1Char(';'));
        }
    }

    // kopia nie różni się od pliku systemowego – zbędna
    if (!sys.isEmpty() && lines == readLines(sys)) {
        return !QFile::exists(user) || QFile::remove(user);
    }
    if (!QDir().mkpath(userDir())) return false;
    QSaveFile out(user);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    out.write(lines.join(QLatin1Char('\n')).toUtf8() + '\n');
    return out.commit();
}

}
