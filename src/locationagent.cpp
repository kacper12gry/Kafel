#include "locationagent.h"
#include "sysconfig.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>

static const QString kGeo = QStringLiteral("org.freedesktop.GeoClue2"), kManager = QStringLiteral("/org/freedesktop/GeoClue2/Manager"),
                     kManagerIface = QStringLiteral("org.freedesktop.GeoClue2.Manager"), kAgent = QStringLiteral("/org/freedesktop/GeoClue2/Agent"),
                     kAgentIface = QStringLiteral("org.freedesktop.GeoClue2.Agent"), kProps = QStringLiteral("org.freedesktop.DBus.Properties");
static constexpr uint kExact = 8;

LocationAgent::LocationAgent(SystemConfig *config, QObject *parent) : QObject(parent), m_config(config), m_enabled(config->locationEnabled())
{
    connect(config, &SystemConfig::locationChanged, this, &LocationAgent::enabledChanged);
}

void LocationAgent::start()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (m_started || !bus.isConnected()) return;
    m_started = true;
    bus.registerObject(kAgent, new LocationAgentObject(this), QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties);
    bus.connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameOwnerChanged"),
                { kGeo }, QString(), this, SLOT(onOwnerChanged(QString,QString,QString)));
    bus.connect(kGeo, kManager, kProps, QStringLiteral("PropertiesChanged"), this, SLOT(onProperties(QString,QVariantMap,QStringList)));
    // GeoClue wstaje dopiero, gdy ktoś go potrzebuje, i sam się kończy – nie budzimy go
    m_owner = bus.interface()->serviceOwner(kGeo).value();
    if (!m_owner.isEmpty()) registerNow();
}

void LocationAgent::onOwnerChanged(const QString &, const QString &, const QString &newOwner)
{
    m_owner = newOwner;
    setInUse(false);
    if (!m_queue.isEmpty()) { m_queue.clear(); emit changed(); }        // nie ma już komu odpowiedzieć
    if (!m_owner.isEmpty()) registerNow();
}

void LocationAgent::registerNow()
{
    // GeoClue przyjmuje tylko agentów z listy w /etc/geoclue – ta nazwa jest na niej w każdej dystrybucji
    QDBusMessage m = QDBusMessage::createMethodCall(m_owner, kManager, kManagerIface, QStringLiteral("AddAgent"));
    m << QStringLiteral("geoclue-demo-agent");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w] {
        w->deleteLater();
        if (w->isError()) qWarning("kafel: agent położenia: %s", qPrintable(w->error().message()));
    });
    QDBusMessage g = QDBusMessage::createMethodCall(m_owner, kManager, kProps, QStringLiteral("Get"));
    g << kManagerIface << QStringLiteral("InUse");
    auto *r = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(g), this);
    connect(r, &QDBusPendingCallWatcher::finished, this, [this, r] {
        r->deleteLater();
        if (!r->isError()) setInUse(r->reply().arguments().value(0).value<QDBusVariant>().variant().toBool());
    });
}

void LocationAgent::onProperties(const QString &interface, const QVariantMap &values, const QStringList &)
{
    if (interface == kManagerIface && values.contains(QStringLiteral("InUse"))) setInUse(values.value(QStringLiteral("InUse")).toBool());
}

void LocationAgent::setInUse(bool on)
{
    if (on == m_inUse) return;
    m_inUse = on;
    if (!on) m_lastApp.clear();
    emit inUseChanged();
}

LocationAgent::Decision LocationAgent::decide(bool enabled, const QVariantMap &apps, const QString &app)
{
    if (!enabled || app.isEmpty()) return Deny;
    if (app == QLatin1String("xdg-desktop-portal")) return Allow;
    return !apps.contains(app) ? Ask : apps.value(app).toBool() ? Allow : Deny;
}

void LocationAgent::reply(const Request &r, bool allow)
{
    QDBusConnection::systemBus().send(r.message.createReply(QVariantList{ allow, allow ? r.level : 0u }));
}

void LocationAgent::answer(bool allow)
{
    if (m_queue.isEmpty()) return;
    const QString id = app();
    if (allow) { m_lastApp = id; emit inUseChanged(); }
    for (const Request &r : std::as_const(m_queue)) if (r.app == id) reply(r, allow);
    m_queue.removeIf([&](const Request &r) { return r.app == id; });
    m_config->setLocationApp(id, allow);        // GeoClue mógł już nie doczekać – następnym razem dostanie odpowiedź od razu
    emit changed();
}

void LocationAgent::enabledChanged()
{
    if (m_enabled == m_config->locationEnabled()) return;
    m_enabled = m_config->locationEnabled();
    if (!m_enabled && !m_queue.isEmpty()) {
        for (const Request &r : std::as_const(m_queue)) reply(r, false);
        m_queue.clear();
        emit changed();
    }
    if (!m_started) return;
    // dzięki temu GeoClue zatrzymuje też programy, które już śledzą położenie
    QDBusMessage s = QDBusMessage::createSignal(kAgent, kProps, QStringLiteral("PropertiesChanged"));
    s << kAgentIface << QVariantMap{ { QStringLiteral("MaxAccuracyLevel"), m_enabled ? kExact : 0u } } << QStringList();
    QDBusConnection::systemBus().send(s);
}

uint LocationAgentObject::level() const { return m_agent->m_enabled ? kExact : 0u; }

bool LocationAgentObject::AuthorizeApp(const QString &app, uint level, uint &allowed)
{
    allowed = 0;
    if (!calledFromDBus() || message().service() != m_agent->m_owner) return false;
    const LocationAgent::Decision d = LocationAgent::decide(m_agent->m_enabled, m_agent->m_config->locationApps(), app);
    if (d == LocationAgent::Deny) return false;
    if (d == LocationAgent::Allow) { m_agent->m_lastApp = app; allowed = level; return true; }
    setDelayedReply(true);
    m_agent->m_queue << LocationAgent::Request { app, level, message() };
    emit m_agent->changed();
    return false;
}
