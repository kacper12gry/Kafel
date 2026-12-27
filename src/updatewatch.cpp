#include "updatewatch.h"
#include "sysconfig.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

static QString statePath() { return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/kafel/updates.json"); }

static QStringList securityIds(const QVariantList &packages)
{
    QStringList out;
    for (const QVariant &v : packages)
        if (const QVariantMap p = v.toMap(); p.value(QStringLiteral("security")).toBool()) out << p.value(QStringLiteral("id")).toString();
    return out;
}

UpdateWatch::UpdateWatch(SystemConfig *config, QObject *parent) : QObject(parent), m_config(config)
{
    m_updates.setBackground(true);
    connect(&m_updates, &Updates::changed, this, &UpdateWatch::report);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &UpdateWatch::tick);
}

void UpdateWatch::start(int delayMs)
{
    load();
    m_timer.start(delayMs);
}

void UpdateWatch::tick()
{
    m_timer.start(60 * 60 * 1000);          // co godzinę patrzymy, czy minęła doba (komputer mógł spać albo nie mieć sieci)
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!m_config->updateNotify() || (m_checked.isValid() && m_checked <= now && m_checked.secsTo(now) < 24 * 3600)) return;
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.NetworkManager"), QStringLiteral("/org/freedesktop/NetworkManager"),
                                                    QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    m << QStringLiteral("org.freedesktop.NetworkManager") << QStringLiteral("Metered");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const uint metered = w->isError() ? 0 : w->reply().arguments().value(0).value<QDBusVariant>().variant().toUInt();
        if (metered != 1 && metered != 3) check();      // 1 = tak, 3 = raczej tak
    });
}

void UpdateWatch::check()
{
    m_waiting = true;
    m_updates.check();
}

void UpdateWatch::report()
{
    if (!m_waiting || !m_updates.busy().isEmpty() || m_updates.checkingApps() || !m_updates.offlineKnown()) return;
    m_waiting = false;
    if (!m_updates.checked()) return;                   // nie udało się – następna próba za godzinę
    const QDateTime now = QDateTime::currentDateTimeUtc();
    m_checked = now;
    // pobrane i czekające na uruchomienie – użytkownik już o nich wie
    const QVariantList packages = m_updates.scheduled() ? QVariantList() : m_updates.packages(), apps = m_updates.apps();
    if (m_config->updateNotify() && worthTelling(packages, apps, m_told, now)) {
        m_told = { now, securityIds(packages) };
        emit available(int(packages.size()), int(m_told.security.size()), int(apps.size()));
    }
    save();
}

bool UpdateWatch::worthTelling(const QVariantList &packages, const QVariantList &apps, const Told &told, const QDateTime &now)
{
    if (packages.isEmpty() && apps.isEmpty()) return false;
    if (!told.at.isValid() || told.at > now || told.at.daysTo(now) >= 7) return true;
    const QStringList ids = securityIds(packages);
    return std::any_of(ids.begin(), ids.end(), [&](const QString &id) { return !told.security.contains(id); });
}

void UpdateWatch::load()
{
    QFile f(statePath());
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    m_checked = QDateTime::fromString(o.value(QStringLiteral("checked")).toString(), Qt::ISODate);
    m_told.at = QDateTime::fromString(o.value(QStringLiteral("told")).toString(), Qt::ISODate);
    for (const QJsonValue &v : o.value(QStringLiteral("security")).toArray()) m_told.security << v.toString();
}

void UpdateWatch::save() const
{
    QDir().mkpath(QFileInfo(statePath()).absolutePath());
    QSaveFile f(statePath());
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject{ { "checked", m_checked.toString(Qt::ISODate) }, { "told", m_told.at.toString(Qt::ISODate) },
                                       { "security", QJsonArray::fromStringList(m_told.security) } }).toJson());
    f.commit();
}
