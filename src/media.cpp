#include "media.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

static const QString kPrefix = QStringLiteral("org.mpris.MediaPlayer2.");
static const QString kPath = QStringLiteral("/org/mpris/MediaPlayer2");
static const QString kPlayerIface = QStringLiteral("org.mpris.MediaPlayer2.Player");
static const QString kRootIface = QStringLiteral("org.mpris.MediaPlayer2");
static const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");

Media::Media(QObject *parent) : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    // odtwarzacze uruchomione później: NameOwnerChanged wprost (QDBusServiceWatcher z „*” ich nie zgłaszał)
    bus.connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("NameOwnerChanged"), this, SLOT(nameOwnerChanged(QString, QString, QString)));
    // zmiany właściwości wszystkich odtwarzaczy (nadawca rozróżniany w slocie po message())
    bus.connect(QString(), kPath, kProps, QStringLiteral("PropertiesChanged"), this,
                SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    const QStringList names = bus.interface()->registeredServiceNames().value();
    for (const QString &n : names)
        if (n.startsWith(kPrefix)) addPlayer(n);
}

void Media::addPlayer(const QString &service)
{
    if (!service.startsWith(kPrefix) || m_state.contains(service)) return;
    m_state.insert(service, {});
    m_owner.insert(service, QDBusConnection::sessionBus().interface()->serviceOwner(service).value());
    m_order.append(service);
    readAll(service);
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
                                                    QStringLiteral("org.freedesktop.DBus"), QStringLiteral("GetConnectionUnixProcessID"));
    m << service;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w] {
        QDBusPendingReply<uint> r = *w;
        if (r.isValid() && m_state.contains(service)) { m_state[service]["pid"] = r.value(); updatePlayers(); }
        w->deleteLater();
    });
}

QVariantList Media::players() const { return m_players; }

void Media::updatePlayers()
{
    QVariantList list;
    for (const QVariantMap &s : std::as_const(m_state))
        list.append(QVariantMap { { "pid", s.value("pid", 0) }, { "entry", s.value("desktopEntry").toString() } });
    if (list == m_players) return;
    m_players = list;
    emit playersChanged();
}

void Media::nameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner)
{
    if (!name.startsWith(kPrefix)) return;
    if (!oldOwner.isEmpty()) removePlayer(name);
    if (!newOwner.isEmpty()) addPlayer(name);
}

void Media::removePlayer(const QString &service)
{
    m_state.remove(service);
    m_owner.remove(service);
    m_order.removeAll(service);
    pick();
    updatePlayers();
}

void Media::readAll(const QString &service)
{
    auto bus = QDBusConnection::sessionBus();
    for (const QString &iface : { kPlayerIface, kRootIface }) {
        QDBusMessage m = QDBusMessage::createMethodCall(service, kPath, kProps, QStringLiteral("GetAll"));
        m << iface;
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, 2000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w] {
            QDBusPendingReply<QVariantMap> r = *w;
            if (r.isValid()) apply(service, r.value());
            w->deleteLater();
        });
    }
}

// Metadane przychodzą jako a{sv} opakowane w QDBusArgument; innego typu nie wolno rozpakowywać (libdbus kończy wtedy proces)
static QVariantMap demarshall(const QVariant &v)
{
    if (v.userType() != qMetaTypeId<QDBusArgument>()) return v.toMap();
    QVariantMap m;
    if (const auto a = v.value<QDBusArgument>(); a.currentSignature() == QLatin1String("a{sv}")) a >> m;
    return m;
}

void Media::apply(const QString &service, const QVariantMap &props)
{
    if (!m_state.contains(service)) return;
    QVariantMap &s = m_state[service];
    const QString before = s.value("status").toString();
    for (auto it = props.begin(); it != props.end(); ++it) {
        const QString k = it.key();
        if (k == QLatin1String("PlaybackStatus")) s["status"] = it.value().toString();
        else if (k == QLatin1String("Metadata")) {
            QVariantMap md = demarshall(it.value());
            for (auto m = md.begin(); m != md.end(); ++m)
                if (m.value().userType() == qMetaTypeId<QDBusArgument>()) m.value() = QVariant();   // złożone pola nie są potrzebne (as to już QStringList)
            s["metadata"] = md;
        }
        else if (k == QLatin1String("Identity")) s["identity"] = it.value().toString();
        else if (k == QLatin1String("DesktopEntry")) s["desktopEntry"] = it.value().toString();
        else if (k == QLatin1String("CanGoNext")) s["canNext"] = it.value().toBool();
        else if (k == QLatin1String("CanGoPrevious")) s["canPrevious"] = it.value().toBool();
    }
    // odtwarzacz, który właśnie zaczął grać, staje się ostatnio aktywnym
    if (s.value("status").toString() == QLatin1String("Playing") && before != QLatin1String("Playing")) {
        m_order.removeAll(service);
        m_order.append(service);
    }
    updatePlayers();
    pick();
}

void Media::pick()
{
    QString chosen;
    for (int i = int(m_order.size()) - 1; i >= 0 && chosen.isEmpty(); --i)
        if (m_state.value(m_order.at(i)).value("status").toString() == QLatin1String("Playing")) chosen = m_order.at(i);
    // nic nie gra: ostatnio aktywny, który ma coś wczytane
    for (int i = int(m_order.size()) - 1; i >= 0 && chosen.isEmpty(); --i)
        if (!m_state.value(m_order.at(i)).value("metadata").toMap().isEmpty()) chosen = m_order.at(i);
    m_current = chosen;
    emit changed();
}

void Media::propertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &)
{
    if (iface != kPlayerIface && iface != kRootIface) return;
    // nadawca: unikalna nazwa (:1.42) – szukamy usługi, której jest właścicielem
    const QString sender = message().service();
    for (auto it = m_owner.begin(); it != m_owner.end(); ++it)
        if (it.value() == sender) { apply(it.key(), changed); return; }
}

QString Media::meta(const char *key) const
{
    return m_state.value(m_current).value("metadata").toMap().value(QString::fromLatin1(key)).toString();
}

QString Media::artist() const
{
    const QVariant v = m_state.value(m_current).value("metadata").toMap().value(QStringLiteral("xesam:artist"));
    return v.userType() == QMetaType::QStringList ? v.toStringList().join(QStringLiteral(", ")) : v.toString();
}

void Media::call(const QString &method)
{
    if (m_current.isEmpty()) return;
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(m_current, kPath, method == QLatin1String("Raise") ? kRootIface : kPlayerIface, method));
}

void Media::playPause() { call(QStringLiteral("PlayPause")); }
void Media::next() { call(QStringLiteral("Next")); }
void Media::previous() { call(QStringLiteral("Previous")); }
void Media::stop() { call(QStringLiteral("Stop")); }
void Media::raise() { call(QStringLiteral("Raise")); }
