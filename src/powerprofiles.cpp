#include "powerprofiles.h"
#include "translator.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

PowerProfiles::PowerProfiles(QObject *parent) : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return;
    // nowsza nazwa (power-profiles-daemon ≥ 0.20, tuned-ppd), potem dawna
    const struct { const char *service, *path; } names[] = {
        { "org.freedesktop.UPower.PowerProfiles", "/org/freedesktop/UPower/PowerProfiles" },
        { "net.hadess.PowerProfiles", "/net/hadess/PowerProfiles" },
    };
    for (const auto &n : names) {
        const QString s = QLatin1String(n.service);
        // usługa działa albo da się ją aktywować przez D-Bus
        if (bus.interface()->isServiceRegistered(s) || bus.interface()->activatableServiceNames().value().contains(s)) {
            m_service = s; m_path = QLatin1String(n.path); m_iface = s;
            break;
        }
    }
    if (m_service.isEmpty()) return;
    bus.connect(m_service, m_path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"),
                this, SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    refresh();
}

void PowerProfiles::refresh()
{
    QDBusMessage m = QDBusMessage::createMethodCall(m_service, m_path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
    m << m_iface;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        QDBusPendingReply<QVariantMap> r = *w;
        w->deleteLater();
        if (r.isValid()) apply(r.value());
    });
}

void PowerProfiles::apply(const QVariantMap &props)
{
    const QString before = m_active;
    if (props.contains(QStringLiteral("ActiveProfile"))) m_active = props.value(QStringLiteral("ActiveProfile")).toString();
    if (props.contains(QStringLiteral("PerformanceDegraded"))) m_degraded = props.value(QStringLiteral("PerformanceDegraded")).toString();
    if (props.contains(QStringLiteral("Profiles"))) {
        // aa{sv}: [{Profile: "power-saver", Driver: ...}, ...]
        QStringList list;
        const QDBusArgument arg = props.value(QStringLiteral("Profiles")).value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) {
            QVariantMap p;
            arg >> p;
            list << p.value(QStringLiteral("Profile")).toString();
        }
        arg.endArray();
        // stała kolejność: od oszczędzania do wydajności
        QStringList ordered;
        for (const char *k : { "power-saver", "balanced", "performance" })
            if (list.contains(QLatin1String(k))) ordered << QLatin1String(k);
        m_profiles = ordered;
    }
    emit changed();
    if (!before.isEmpty() && before != m_active) emit switched(m_active);
}

void PowerProfiles::onPropertiesChanged(const QString &iface, const QVariantMap &changedProps, const QStringList &invalidated)
{
    if (iface != m_iface) return;
    apply(changedProps);
    if (!invalidated.isEmpty()) refresh();
}

void PowerProfiles::setActive(const QString &profile)
{
    if (!available() || !m_profiles.contains(profile) || profile == m_active || m_busy) return;
    m_busy = true;
    emit changed();
    QDBusMessage m = QDBusMessage::createMethodCall(m_service, m_path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"));
    m << m_iface << QStringLiteral("ActiveProfile") << QVariant::fromValue(QDBusVariant(profile));
    m.setInteractiveAuthorizationAllowed(true);         // gdyby polkit wymagał hasła – okno agenta
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 30000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        QDBusPendingReply<> r = *w;
        w->deleteLater();
        m_busy = false;
        if (r.isError()) {
            qWarning("kafel: zmiana trybu zasilania nie powiodła się: %s", qPrintable(r.error().message()));
            emit failed(r.error().name().contains(QLatin1String("AccessDenied")) || r.error().name().contains(QLatin1String("NotAuthorized"))
                        ? tl("Brak uprawnień do zmiany trybu zasilania") : r.error().message());
        }
        emit changed();
        refresh();          // stan potwierdza usługa (PropertiesChanged przychodzi i tak)
    });
}

QString PowerProfiles::label(const QString &p)
{
    if (p == QLatin1String("power-saver")) return tl("Oszczędzanie energii");
    if (p == QLatin1String("balanced")) return tl("Zrównoważony");
    if (p == QLatin1String("performance")) return tl("Wydajność");
    return p;
}

QString PowerProfiles::description(const QString &p)
{
    if (p == QLatin1String("power-saver")) return tl("Dłuższa praca na baterii, niższa wydajność i ciszej.");
    if (p == QLatin1String("balanced")) return tl("Wydajność dopasowana do obciążenia – zalecany na co dzień.");
    if (p == QLatin1String("performance")) return tl("Najwyższa wydajność (gry, kompilacja), większy pobór energii i głośniej.");
    return {};
}

QString PowerProfiles::degradedText(const QString &r)
{
    if (r.isEmpty()) return {};
    if (r == QLatin1String("lap-detected")) return tl("Wydajność ograniczona: komputer leży na kolanach.");
    if (r == QLatin1String("high-operating-temperature")) return tl("Wydajność ograniczona: wysoka temperatura.");
    return tl("Wydajność ograniczona (%1).").arg(r);
}
