#include "settingsportal.h"

#include "../sysconfig.h"

#include <QColor>
#include <QDBusConnection>
#include <QDBusMetaType>

namespace { const QString kAppearance = QStringLiteral("org.freedesktop.appearance"); }

QDBusArgument &operator<<(QDBusArgument &a, const PortalColor &c)
{
    a.beginStructure();
    a << c.r << c.g << c.b;
    a.endStructure();
    return a;
}

const QDBusArgument &operator>>(const QDBusArgument &a, PortalColor &c)
{
    a.beginStructure();
    a >> c.r >> c.g >> c.b;
    a.endStructure();
    return a;
}

SettingsPortalAdaptor::SettingsPortalAdaptor(QObject *host, SystemConfig *config) : QDBusAbstractAdaptor(host), m_config(config)
{
    qDBusRegisterMetaType<PortalColor>();
    qDBusRegisterMetaType<PortalNamespaces>();
    m_last = state();
    connect(config, &SystemConfig::appearanceChanged, this, &SettingsPortalAdaptor::refresh);
    connect(config, &SystemConfig::accessibilityChanged, this, &SettingsPortalAdaptor::refresh);
    QDBusConnection::sessionBus().connect(QString(), QStringLiteral("/org/freedesktop/portal/desktop"), QStringLiteral("org.freedesktop.impl.portal.Settings"),
                                          QStringLiteral("SettingChanged"), this, SLOT(otherChanged(QDBusMessage)));
}

// xdg-desktop-portal przekazuje programom sygnały wszystkich portali z listy, więc np. portal KDE, który nie zna kontrastu Kafla,
// wyłączyłby go w otwartych programach. Powtarzamy swoją wartość – ostatnia wygrywa.
void SettingsPortalAdaptor::otherChanged(const QDBusMessage &message)
{
    if (message.service() == QDBusConnection::sessionBus().baseService()) return;
    const QVariantList args = message.arguments();
    if (args.size() < 2 || args.at(0).toString() != kAppearance) return;
    const QString key = args.at(1).toString();
    const QVariant ours = values().value(key);
    if (ours.isValid()) emit SettingChanged(kAppearance, key, QDBusVariant(ours));
}

QVariantMap SettingsPortalAdaptor::state() const
{
    const QVariantMap access = m_config->accessibility();
    return { { "color-scheme", m_config->scheme() == QLatin1String("dark") ? 1u : 2u }, { "accent-color", m_config->accent() },
             { "contrast", access.value(QStringLiteral("contrast")).toBool() ? 1u : 0u },
             { "reduced-motion", access.value(QStringLiteral("reduceMotion")).toBool() ? 1u : 0u } };
}

QVariantMap SettingsPortalAdaptor::values() const
{
    QVariantMap m = state();
    const QColor c(m.value(QStringLiteral("accent-color")).toString());
    m.insert(QStringLiteral("accent-color"), QVariant::fromValue(PortalColor { c.redF(), c.greenF(), c.blueF() }));
    return m;
}

void SettingsPortalAdaptor::refresh()
{
    const QVariantMap now = state(), out = values();
    const QVariantMap before = std::exchange(m_last, now);
    for (auto it = now.cbegin(); it != now.cend(); ++it)
        if (before.value(it.key()) != it.value()) emit SettingChanged(kAppearance, it.key(), QDBusVariant(out.value(it.key())));
}

bool SettingsPortalAdaptor::matches(const QStringList &namespaces, const QString &name)
{
    if (namespaces.isEmpty()) return true;
    for (const QString &n : namespaces) {
        if (n.isEmpty() || n == name) return true;
        if (n.endsWith(QLatin1String(".*")) && (name + QLatin1Char('.')).startsWith(n.chopped(1))) return true;
    }
    return false;
}

PortalNamespaces SettingsPortalAdaptor::ReadAll(const QStringList &namespaces)
{
    if (!matches(namespaces, kAppearance)) return {};
    return { { kAppearance, values() } };
}

QDBusVariant SettingsPortalAdaptor::Read(const QString &ns, const QString &key, const QDBusMessage &message)
{
    const QVariant v = ns == kAppearance ? values().value(key) : QVariant();
    if (v.isValid()) return QDBusVariant(v);
    // portal pyta wtedy następny z listy
    message.setDelayedReply(true);
    QDBusConnection::sessionBus().send(message.createErrorReply(QStringLiteral("org.freedesktop.portal.Error.NotFound"), QStringLiteral("Requested setting not found")));
    return QDBusVariant(QString());
}
