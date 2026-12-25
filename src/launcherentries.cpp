#include "launcherentries.h"

#include <QDBusConnection>
#include <QDBusMessage>

#include <algorithm>
#include <cmath>

namespace {
constexpr int kMaxEntries = 200;                             // program sypiący wymyślonymi nazwami nie zajmie pamięci
}

LauncherEntries::LauncherEntries(QObject *parent) : QObject(parent)
{
    m_notify.setSingleShot(true);
    m_notify.setInterval(60);
    connect(&m_notify, &QTimer::timeout, this, &LauncherEntries::changed);
    QDBusConnection bus = QDBusConnection::sessionBus();
    m_watcher.setConnection(bus);
    m_watcher.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &LauncherEntries::ownerGone);
    bus.connect(QString(), QString(), QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"),
                this, SLOT(update(QString,QVariantMap)));
    // Electron (libunity) wysyła sygnały dopiero, gdy ktoś ma tę nazwę. Zajęta (Kafel w oknie na innym pulpicie) – tylko słuchamy.
    bus.registerService(QStringLiteral("com.canonical.Unity"));
}

// „application://org.x.Y.desktop”; Spectacle podaje samo „org.kde.spectacle”
QString LauncherEntries::appFromUri(const QString &uri)
{
    QString app = uri;
    if (app.startsWith(QLatin1String("application://"))) app.remove(0, 14);
    if (app.endsWith(QLatin1String(".desktop"))) app.chop(8);
    return app.size() > 255 || app.contains(QLatin1Char('/')) ? QString() : app;
}

void LauncherEntries::update(const QString &uri, const QVariantMap &p)
{
    const QString app = appFromUri(uri), owner = message().service();
    if (app.isEmpty() || owner.isEmpty()) return;
    if (!m_entries.contains(app) && m_entries.size() >= kMaxEntries) return;
    if (!m_watcher.watchedServices().contains(owner)) m_watcher.addWatchedService(owner);
    Entry &e = m_entries[app][owner];
    // przychodzą tylko zmienione właściwości
    const auto has = [&p](const char *key) { return p.contains(QLatin1String(key)); };
    const auto value = [&p](const char *key) { return p.value(QLatin1String(key)); };
    if (has("count")) e.count = std::max<qint64>(0, value("count").toLongLong());
    if (has("count-visible")) e.countVisible = value("count-visible").toBool();
    if (has("progress")) {
        const double v = value("progress").toDouble();
        e.progress = std::isfinite(v) ? std::clamp(v, 0.0, 1.0) : 0;
    }
    if (has("progress-visible")) e.progressVisible = value("progress-visible").toBool();
    if (has("urgent")) e.urgent = value("urgent").toBool();
    if (!m_notify.isActive()) m_notify.start();
}

QVariantList LauncherEntries::entries() const
{
    QVariantList out;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        qint64 count = 0;
        double progress = 0;
        int running = 0;
        bool urgent = false;
        for (const Entry &e : *it) {                         // kilka procesów: największy licznik, średni postęp
            if (e.countVisible) count = std::max(count, e.count);
            if (e.progressVisible) { progress += e.progress; ++running; }
            urgent = urgent || e.urgent;
        }
        if (!count && !running && !urgent) continue;
        out << QVariantMap { { QStringLiteral("app"), it.key() }, { QStringLiteral("count"), count },
                             { QStringLiteral("progress"), running ? progress / running : -1.0 }, { QStringLiteral("urgent"), urgent } };
    }
    return out;
}

void LauncherEntries::seen(const QString &app)
{
    const auto it = m_entries.find(app);
    if (it == m_entries.end()) return;
    for (Entry &e : *it) e.urgent = false;
    emit changed();
}

void LauncherEntries::ownerGone(const QString &service)
{
    m_watcher.removeWatchedService(service);
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        it->remove(service);
        it = it->isEmpty() ? m_entries.erase(it) : std::next(it);
    }
    emit changed();
}
