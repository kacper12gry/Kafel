#pragma once

// Wygląd dla programów: org.freedesktop.impl.portal.Settings na obiekcie portalu Kafla. Jasny/ciemny, kolor akcentu, wysoki
// kontrast i mniej animacji wprost z Ustawień Kafla – od razu i tak samo bez portalu KDE i GTK. Pozostałe klucze (czcionki,
// kdeglobals) podają dalej tamte portale: xdg-desktop-portal składa odpowiedzi wszystkich z listy w kafel-portals.conf.

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QMap>
#include <QVariantMap>

class SystemConfig;

struct PortalColor { double r = 0, g = 0, b = 0; };                   // (ddd), składowe 0..1
Q_DECLARE_METATYPE(PortalColor)
QDBusArgument &operator<<(QDBusArgument &a, const PortalColor &c);
const QDBusArgument &operator>>(const QDBusArgument &a, PortalColor &c);

using PortalNamespaces = QMap<QString, QVariantMap>;                  // a{sa{sv}}
Q_DECLARE_METATYPE(PortalNamespaces)

class SettingsPortalAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Settings")
    Q_PROPERTY(uint version READ version CONSTANT)
public:
    SettingsPortalAdaptor(QObject *host, SystemConfig *config);
    uint version() const { return 1; }
    static bool matches(const QStringList &namespaces, const QString &name);      // pusta lista = wszystko, „org.x.*” = początek

public slots:
    PortalNamespaces ReadAll(const QStringList &namespaces);
    QDBusVariant Read(const QString &ns, const QString &key, const QDBusMessage &message);

signals:
    void SettingChanged(const QString &ns, const QString &key, const QDBusVariant &value);

private slots:
    void otherChanged(const QDBusMessage &message);                   // sygnał portalu KDE albo GTK

private:
    QVariantMap values() const;
    QVariantMap state() const;                                        // to samo w postaci do porównania
    void refresh();

    SystemConfig *m_config;
    QVariantMap m_last;
};
