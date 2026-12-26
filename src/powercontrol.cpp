#include "powercontrol.h"
#include "translator.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QScreen>

namespace {
PowerControl *g_instance = nullptr;
std::function<bool(const QScreen *)> g_used;

QDBusMessage logind(const QString &method, const QString &iface = QStringLiteral("org.freedesktop.login1.Manager"))
{
    return QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"), iface, method);
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

// przełącznik pokrywy (SW_LID = bit 0) w którymś urządzeniu wejścia
bool findLid()
{
    const QString root = QStringLiteral("/sys/class/input/");
    const auto inputs = QDir(root).entryList({ QStringLiteral("input*") }, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &n : inputs) {
        const QByteArray last = readAll(root + n + QStringLiteral("/capabilities/sw")).split(' ').last();
        if (last.toULongLong(nullptr, 16) & 1) return true;
    }
    return false;
}

qint64 ramKb()
{
    const auto lines = readAll(QStringLiteral("/proc/meminfo")).split('\n');
    for (const QByteArray &l : lines)
        if (l.startsWith("MemTotal:")) return l.mid(9).trimmed().split(' ').first().toLongLong();
    return 0;
}
}

PowerControl::PowerControl(QObject *parent) : QObject(parent), m_hasLid(findLid())
{
    g_instance = this;
    connect(qApp, &QGuiApplication::screenAdded, this, &PowerControl::updateDocked);
    connect(qApp, &QGuiApplication::screenRemoved, this, &PowerControl::updateDocked, Qt::QueuedConnection);
    updateDocked();
    refresh();
}

PowerControl::~PowerControl() { if (g_instance == this) g_instance = nullptr; }
PowerControl *PowerControl::instance() { return g_instance; }

bool PowerControl::possible(const QString &answer)
{
    return !answer.isEmpty() && answer != QLatin1String("na") && answer != QLatin1String("no");
}

bool PowerControl::holdsIdleSleep(const QString &blockInhibited)
{
    const QStringList what = blockInhibited.split(QLatin1Char(':'));
    return what.contains(QLatin1String("sleep")) || what.contains(QLatin1String("idle"));
}

// eDP1, LVDS1, DSI1 – panel laptopa; „Virtual” to jedyny ekran maszyny wirtualnej
bool PowerControl::internalOutput(const QString &name)
{
    static const QString test = qEnvironmentVariable("KAFEL_TEST_PANEL");      // testy w maszynie: jeden z wirtualnych ekranów udaje panel
    if (!test.isEmpty()) return name == test;
    for (const char *p : { "eDP", "LVDS", "DSI", "Virtual" })
        if (name.startsWith(QLatin1String(p), Qt::CaseInsensitive)) return true;
    return false;
}

QString PowerControl::explain(const QByteArray &lockdown, const QByteArray &powerState, const QByteArray &swaps, qint64 ram)
{
    if (lockdown.contains("[integrity]") || lockdown.contains("[confidentiality]"))
        return tl("Jądro systemu blokuje hibernację, gdy włączony jest Secure Boot.");
    if (!powerState.split(' ').contains("disk"))
        return tl("Jądro systemu nie obsługuje hibernacji na tym komputerze.");
    qint64 disk = 0;
    const auto lines = swaps.split('\n');
    for (qsizetype i = 1; i < lines.size(); ++i) {             // pierwszy wiersz to nagłówek
        const auto cols = lines[i].simplified().split(' ');
        if (cols.size() >= 3 && !cols[0].startsWith("/dev/zram")) disk += cols[2].toLongLong();
    }
    if (disk == 0)
        return tl("Hibernacja zapisuje pamięć na dysku, a ten system nie ma tam przestrzeni wymiany (swap).");
    if (disk < ram)
        return tl("Przestrzeń wymiany (swap) na dysku ma %1 GB – to mniej niż pamięć komputera (%2 GB).")
            .arg(double(disk) / 1048576, 0, 'f', 1).arg(double(ram) / 1048576, 0, 'f', 1);
    return tl("System nie ma skonfigurowanego wznawiania z hibernacji.");
}

void PowerControl::ask(const QString &method, bool PowerControl::*field)
{
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(logind(method)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, field](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QString> r = *w;
        const bool can = !r.isError() && possible(r.value());
        QString problem = m_problem;
        if (field == &PowerControl::m_hibernate)
            problem = can ? QString() : explain(readAll(QStringLiteral("/sys/kernel/security/lockdown")), readAll(QStringLiteral("/sys/power/state")),
                                                readAll(QStringLiteral("/proc/swaps")), ramKb());
        if (this->*field == can && problem == m_problem) return;
        this->*field = can;
        m_problem = problem;
        emit capabilitiesChanged();
    });
}

void PowerControl::refresh()
{
    if (!QDBusConnection::systemBus().isConnected()) return;
    ask(QStringLiteral("CanHibernate"), &PowerControl::m_hibernate);
    ask(QStringLiteral("CanSuspendThenHibernate"), &PowerControl::m_suspendThenHibernate);
}

void PowerControl::takeButtons(bool lid)
{
    if (!QDBusConnection::systemBus().isConnected()) return;
    auto msg = logind(QStringLiteral("Inhibit"));
    msg << QStringLiteral("handle-power-key:handle-suspend-key:handle-hibernate-key") + (lid ? QStringLiteral(":handle-lid-switch") : QString())
        << QStringLiteral("Kafel") << tl("Przyciski zasilania i pokrywę obsługuje Kafel") << QStringLiteral("block");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QDBusUnixFileDescriptor> r = *w;
        if (r.isError()) qWarning("kafel: przyciski zasilania zostają przy logind: %s", qPrintable(r.error().message()));
        else m_buttons = r.value();
    });
}

void PowerControl::setLidClosed(bool closed)
{
    if (closed == m_lidClosed) return;
    m_lidClosed = closed;
    qInfo("kafel: pokrywa %s", closed ? "zamknięta" : "otwarta");
    emit lidChanged();
}

void PowerControl::setScreenFilter(std::function<bool(const QScreen *)> used) { g_used = std::move(used); }

void PowerControl::updateDocked()
{
    bool external = false;
    const auto screens = QGuiApplication::screens();
    for (const QScreen *s : screens) external = external || (!s->name().isEmpty() && !internalOutput(s->name()) && (!g_used || g_used(s)));
    if (external == m_docked) return;
    m_docked = external;
    emit dockedChanged();
}

void PowerControl::askIdleSleep()
{
    auto msg = logind(QStringLiteral("Get"), QStringLiteral("org.freedesktop.DBus.Properties"));
    msg << QStringLiteral("org.freedesktop.login1.Manager") << QStringLiteral("BlockInhibited");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> r = *w;
        if (r.isError()) return;
        const QString held = r.value().variant().toString();
        if (holdsIdleSleep(held)) qInfo("kafel: uśpienie po bezczynności wstrzymane w logind (%s)", qPrintable(held));
        else emit idleSleepAllowed();
    });
}
