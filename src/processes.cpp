#include "processes.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QThreadPool>

#include <algorithm>
#include <dirent.h>
#include <pwd.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

qint64 now()
{
    static const QElapsedTimer t = [] { QElapsedTimer e; e.start(); return e; }();
    return t.elapsed();
}

QString userName(uint uid)
{
    thread_local QHash<uint, QString> known;
    if (const auto it = known.constFind(uid); it != known.constEnd()) return *it;
    passwd entry {}, *found = nullptr;
    char buffer[4096];
    const QString name = getpwuid_r(uid, &entry, buffer, sizeof buffer, &found) == 0 && found ? QString::fromLocal8Bit(entry.pw_name) : QString::number(uid);
    known.insert(uid, name);
    return name;
}

// prawdziwe dyski i karty sieciowe: bez loop, zram, LVM i mostów – ich ruch liczyłby się dwa razy
QSet<QByteArray> hardware(const QString &root)
{
    QSet<QByteArray> out;
    for (const QString &n : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (QFile::exists(root + n + QStringLiteral("/device"))) out << n.toUtf8();
    return out;
}
}

bool Processes::parseStat(const QByteArray &line, Process *p)
{
    // nazwa w nawiasach może mieć spacje i nawiasy: liczą się pierwszy i ostatni
    const qsizetype open = line.indexOf('('), shut = line.lastIndexOf(')');
    if (open < 1 || shut < open) return false;
    const QList<QByteArray> f = line.mid(shut + 2).split(' ');
    if (f.size() < 20) return false;
    p->pid = line.left(open).trimmed().toInt();
    p->name = QString::fromUtf8(line.mid(open + 1, shut - open - 1));
    p->parent = f[1].toInt();
    p->ticks = f[11].toULongLong() + f[12].toULongLong();
    p->threads = f[17].toInt();
    p->start = f[19].toULongLong();
    return p->pid > 0;
}

void Processes::parseCpu(const QByteArray &stat, Counters *c)
{
    const QList<QByteArray> f = stat.left(stat.indexOf('\n')).simplified().split(' ');
    if (f.size() < 6 || f[0] != "cpu") return;
    // user nice system idle iowait irq softirq steal (guest jest już w user)
    for (int i = 1; i < std::min<int>(9, int(f.size())); ++i) {
        const quint64 v = f[i].toULongLong();
        c->all += v;
        if (i != 4 && i != 5) c->busy += v;
    }
}

void Processes::parseMemory(const QByteArray &meminfo, Sample *s)
{
    QHash<QByteArray, qint64> v;
    for (const QByteArray &l : meminfo.split('\n'))
        if (const qsizetype colon = l.indexOf(':'); colon > 0) v.insert(l.left(colon), l.mid(colon + 1).trimmed().split(' ').first().toLongLong() * 1024);
    s->memoryTotal = v.value("MemTotal");
    s->memory = s->memoryTotal - v.value("MemAvailable");
    s->swapTotal = v.value("SwapTotal");
    s->swap = s->swapTotal - v.value("SwapFree");
}

void Processes::parseDisks(const QByteArray &diskstats, const QSet<QByteArray> &disks, Counters *c)
{
    for (const QByteArray &l : diskstats.split('\n')) {
        const QList<QByteArray> f = l.simplified().split(' ');
        if (f.size() < 10 || !disks.contains(f[2])) continue;
        c->read += f[5].toULongLong() * 512;            // sektory zawsze po 512 B
        c->written += f[9].toULongLong() * 512;
    }
}

void Processes::parseNetwork(const QByteArray &dev, const QSet<QByteArray> &cards, Counters *c)
{
    for (const QByteArray &l : dev.split('\n')) {
        const qsizetype colon = l.indexOf(':');
        if (colon < 0 || !cards.contains(l.left(colon).trimmed())) continue;
        const QList<QByteArray> f = l.mid(colon + 1).simplified().split(' ');
        if (f.size() < 9) continue;
        c->down += f[0].toULongLong();
        c->up += f[8].toULongLong();
    }
}

QString Processes::groupOf(const QByteArray &cgroup)
{
    // „0::/user.slice/…/app-Kafel-org.x.Y-123.scope”; programy z kartami w podgrupach zostają jednym programem
    const QList<QByteArray> parts = cgroup.left(cgroup.indexOf('\n')).split('/');
    for (const QByteArray &p : parts)
        if (p.startsWith("app-") && (p.endsWith(".scope") || p.endsWith(".service"))) return QString::fromUtf8(p);
    return {};
}

QSet<int> Processes::family(const QHash<int, Process> &list, int pid)
{
    QSet<int> out;
    const auto root = list.constFind(pid);
    if (root == list.constEnd()) return out;
    QMultiHash<int, int> children;
    for (const Process &p : list) {
        children.insert(p.parent, p.pid);
        if (!root->group.isEmpty() && p.group == root->group) out << p.pid;
    }
    QList<int> todo { pid };
    while (!todo.isEmpty()) {
        const int p = todo.takeLast();
        out << p;
        for (const int c : children.values(p)) if (!out.contains(c)) todo << c;
    }
    return out;
}

Processes::Sample Processes::read(const QHash<int, Process> &known)
{
    static const qint64 page = ::sysconf(_SC_PAGESIZE);
    Sample s;
    s.at = now();
    parseCpu(readAll(QStringLiteral("/proc/stat")), &s.counters);
    parseMemory(readAll(QStringLiteral("/proc/meminfo")), &s);
    parseDisks(readAll(QStringLiteral("/proc/diskstats")), hardware(QStringLiteral("/sys/block/")), &s.counters);
    parseNetwork(readAll(QStringLiteral("/proc/net/dev")), hardware(QStringLiteral("/sys/class/net/")), &s.counters);

    DIR *dir = ::opendir("/proc");
    if (!dir) return s;
    while (const dirent *e = ::readdir(dir)) {
        if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
        const QString root = QStringLiteral("/proc/") + QLatin1String(e->d_name);
        Process p;
        if (!parseStat(readAll(root + QStringLiteral("/stat")), &p)) continue;
        if (p.pid == 2 || p.parent == 2) continue;      // wątki jądra
        const QList<QByteArray> pages = readAll(root + QStringLiteral("/statm")).split(' ');
        if (pages.size() > 2) p.memory = std::max<qint64>(0, pages[1].toLongLong() - pages[2].toLongLong()) * page;
        if (const auto old = known.constFind(p.pid); old != known.constEnd() && old->start == p.start && old->name == p.name) {
            p.command = old->command; p.user = old->user; p.uid = old->uid; p.group = old->group;
            if (p.group.isEmpty()) p.group = groupOf(readAll(root + QStringLiteral("/cgroup")));    // jednostka powstaje chwilę po starcie
        } else {
            struct stat st {};
            if (::stat(root.toLatin1().constData(), &st) != 0) continue;
            p.uid = st.st_uid;
            p.user = userName(p.uid);
            p.command = QString::fromUtf8(readAll(root + QStringLiteral("/cmdline")).replace('\0', ' ')).trimmed().left(1000);
            p.group = groupOf(readAll(root + QStringLiteral("/cgroup")));
        }
        // jądro ucina nazwę do 15 znaków; pełna jest w poleceniu
        if (p.name.size() >= 15) {
            const QString file = p.command.section(QLatin1Char(' '), 0, 0).section(QLatin1Char('/'), -1);
            if (file.startsWith(p.name)) p.name = file;
        }
        s.list.insert(p.pid, p);
    }
    ::closedir(dir);
    return s;
}

Processes::Processes(QObject *parent) : QAbstractListModel(parent), m_alive(std::make_shared<std::atomic<bool>>(true))
{
    m_timer.setInterval(Interval);
    connect(&m_timer, &QTimer::timeout, this, &Processes::request);
}

Processes::~Processes() { *m_alive = false; }

void Processes::setActive(bool on)
{
    if (on == m_active) return;
    m_active = on;
    ++m_round;
    if (on) {
        m_timer.start();
        request();
        QTimer::singleShot(500, this, [this, round = m_round] { if (m_active && round == m_round) request(); });   // zużycie wymaga dwóch próbek
    } else {
        m_timer.stop();
        m_reading = false;
        beginResetModel();
        m_rows.clear();
        endResetModel();
        m_last = {};
        m_totals.clear();
        m_history.clear();
        emit sampled();
    }
    emit activeChanged();
}

void Processes::request()
{
    if (m_reading) return;                              // poprzedni odczyt trwa (komputer pod obciążeniem)
    m_reading = true;
    // odbiorcą jest qApp, a nie this: obiekt mógł zniknąć, zanim wątek skończył
    QThreadPool::globalInstance()->start([this, alive = m_alive, known = m_last.list, round = m_round] {
        Sample s = read(known);
        QMetaObject::invokeMethod(qApp, [this, alive, round, s = std::move(s)]() mutable {
            if (!*alive || round != m_round) return;
            m_reading = false;
            take(std::move(s));
        }, Qt::QueuedConnection);
    });
}

void Processes::take(Sample s)
{
    const Counters &a = m_last.counters, &b = s.counters;
    const bool first = m_last.at == 0;
    const double all = b.all > a.all ? double(b.all - a.all) : 0, seconds = std::max(0.001, double(s.at - m_last.at) / 1000);
    // liczniki sieci i dysków potrafią się cofnąć (wyjęte urządzenie)
    const auto rate = [&](quint64 before, quint64 after) { return first || after < before ? 0.0 : double(after - before) / seconds; };
    int threads = 0;
    for (Process &p : s.list) {
        threads += p.threads;
        const auto old = m_last.list.constFind(p.pid);
        if (!first && all > 0 && old != m_last.list.constEnd() && old->start == p.start && p.ticks >= old->ticks) p.cpu = std::min(1.0, double(p.ticks - old->ticks) / all);
    }
    const double cpu = first || all <= 0 || b.busy < a.busy ? 0 : std::min(1.0, double(b.busy - a.busy) / all);
    m_totals = { { "cpu", cpu }, { "memory", s.memory }, { "memoryTotal", s.memoryTotal }, { "swap", s.swap }, { "swapTotal", s.swapTotal },
                 { "diskRead", rate(a.read, b.read) }, { "diskWrite", rate(a.written, b.written) }, { "netDown", rate(a.down, b.down) }, { "netUp", rate(a.up, b.up) },
                 { "processes", int(s.list.size()) }, { "threads", threads } };
    if (!first) {
        const auto add = [this](const char *key, double v) {
            QVariantList l = m_history.value(QLatin1String(key)).toList();
            l << v;
            while (l.size() > Points) l.removeFirst();
            m_history.insert(QLatin1String(key), l);
        };
        add("cpu", cpu);
        add("memory", s.memoryTotal > 0 ? double(s.memory) / double(s.memoryTotal) : 0);
        for (const char *key : { "diskRead", "diskWrite", "netDown", "netUp" }) add(key, m_totals.value(QLatin1String(key)).toDouble());
    }
    m_last = std::move(s);
    arrange();
    emit sampled();
}

// Wiersze zmieniają się pojedynczo (zniknięcie, dojście, przesunięcie), żeby lista nie traciła miejsca przewinięcia
void Processes::arrange()
{
    QVector<Process> want;
    for (const Process &p : std::as_const(m_last.list))
        if (m_filter.isEmpty() || p.name.contains(m_filter, Qt::CaseInsensitive) || p.command.contains(m_filter, Qt::CaseInsensitive)
            || p.user.compare(m_filter, Qt::CaseInsensitive) == 0 || QString::number(p.pid) == m_filter) want << p;
    QCollator names;
    names.setCaseSensitivity(Qt::CaseInsensitive);
    const auto order = [&](const Process &a, const Process &b) -> int {
        if (m_sortKey == QLatin1String("name")) return names.compare(a.name, b.name);
        if (m_sortKey == QLatin1String("user")) return names.compare(a.user, b.user);
        if (m_sortKey == QLatin1String("memory")) return a.memory < b.memory ? -1 : a.memory > b.memory;
        if (m_sortKey == QLatin1String("cpu")) return a.cpu < b.cpu ? -1 : a.cpu > b.cpu ? 1 : a.memory < b.memory ? -1 : a.memory > b.memory;
        return 0;
    };
    std::sort(want.begin(), want.end(), [&](const Process &a, const Process &b) {
        const int c = order(a, b);
        if (c) return m_descending ? c > 0 : c < 0;
        return m_descending && m_sortKey == QLatin1String("pid") ? a.pid > b.pid : a.pid < b.pid;
    });

    const auto key = [](const Process &p) { return qMakePair(p.pid, p.start); };
    QSet<QPair<int, quint64>> stay;
    for (const Process &p : std::as_const(want)) stay << key(p);
    for (int i = int(m_rows.size()) - 1; i >= 0; --i)
        if (!stay.contains(key(m_rows.at(i)))) { beginRemoveRows({}, i, i); m_rows.removeAt(i); endRemoveRows(); }
    for (int i = 0; i < want.size(); ++i) {
        if (i < m_rows.size() && key(m_rows.at(i)) == key(want.at(i))) continue;
        int from = -1;
        for (int j = i + 1; j < m_rows.size() && from < 0; ++j) if (key(m_rows.at(j)) == key(want.at(i))) from = j;
        if (from >= 0) { beginMoveRows({}, from, from, {}, i); m_rows.move(from, i); endMoveRows(); }
        else { beginInsertRows({}, i, i); m_rows.insert(i, want.at(i)); endInsertRows(); }
    }
    m_rows = want;
    if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1));
}

QVariant Processes::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Process &p = m_rows.at(index.row());
    switch (role) {
    case PidRole: return p.pid;
    case NameRole: return p.name;
    case CommandRole: return p.command;
    case UserRole: return p.user;
    case CpuRole: return p.cpu;
    case MemoryRole: return double(p.memory);
    case OwnRole: return p.uid == ::getuid() && p.pid != QCoreApplication::applicationPid();
    case StartRole: return double(p.start);
    }
    return {};
}

QHash<int, QByteArray> Processes::roleNames() const
{
    return { { PidRole, "pid" }, { NameRole, "name" }, { CommandRole, "command" }, { UserRole, "user" }, { CpuRole, "cpu" }, { MemoryRole, "memory" },
             { OwnRole, "own" }, { StartRole, "start" } };
}

void Processes::setFilter(const QString &text)
{
    if (text == m_filter) return;
    m_filter = text;
    arrange();
    emit orderChanged();
    emit sampled();
}

void Processes::sortBy(const QString &key)
{
    if (key == m_sortKey) m_descending = !m_descending;
    else { m_sortKey = key; m_descending = key == QLatin1String("cpu") || key == QLatin1String("memory"); }
    arrange();
    emit orderChanged();
}

QVariantMap Processes::usage(int pid) const
{
    double cpu = 0, memory = 0;
    const QSet<int> all = family(m_last.list, pid);
    for (const int p : all) { cpu += m_last.list[p].cpu; memory += double(m_last.list[p].memory); }
    return { { "cpu", cpu }, { "memory", memory }, { "count", int(all.size()) } };
}

bool Processes::alive(int pid, double start) const
{
    Process p;
    const QByteArray line = readAll(QStringLiteral("/proc/%1/stat").arg(pid));
    return parseStat(line, &p) && double(p.start) == start && line.mid(line.lastIndexOf(')') + 2, 1) != "Z";
}

bool Processes::end(int pid, double start, bool force)
{
    if (pid <= 1 || pid == QCoreApplication::applicationPid()) return false;
    // uchwyt najpierw, sprawdzenie potem: sygnał trafi dokładnie do sprawdzonego procesu
    const int fd = int(::syscall(SYS_pidfd_open, pid, 0));
    if (fd < 0) return false;
    struct stat st {};
    const bool own = ::stat(QByteArray("/proc/" + QByteArray::number(pid)).constData(), &st) == 0 && st.st_uid == ::getuid();
    const bool sent = own && alive(pid, start) && ::syscall(SYS_pidfd_send_signal, fd, force ? SIGKILL : SIGTERM, nullptr, 0) == 0;
    ::close(fd);
    if (sent) qInfo("kafel: menedżer zadań: %s PID %d", force ? "wymuszony koniec" : "koniec", pid);
    return sent;
}
