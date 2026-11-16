#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>

// Tryb zasilania / wydajności przez standardowe API D-Bus power-profiles-daemon
// (org.freedesktop.UPower.PowerProfiles; to samo udostępnia tuned-ppd na Fedorze, starsze: net.hadess.PowerProfiles).
// Z niego korzystają Plasma i GNOME, więc zmiana tutaj jest widoczna wszędzie i odwrotnie (też Fn+Q w laptopach Lenovo,
// jeśli sterownik przełącza profil). Zmiana trybu: polkit pozwala aktywnej sesji lokalnej bez hasła.
class PowerProfiles : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString active READ active NOTIFY changed)            // power-saver | balanced | performance
    Q_PROPERTY(QStringList profiles READ profiles NOTIFY changed)    // dostępne na tym sprzęcie
    Q_PROPERTY(QString degraded READ degraded NOTIFY changed)        // powód ograniczenia trybu wydajności ("" = brak)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    explicit PowerProfiles(QObject *parent = nullptr);

    bool available() const { return !m_service.isEmpty() && !m_profiles.isEmpty(); }
    QString active() const { return m_active; }
    QStringList profiles() const { return m_profiles; }
    QString degraded() const { return m_degraded; }
    bool busy() const { return m_busy; }

    Q_INVOKABLE void setActive(const QString &profile);
    Q_INVOKABLE static QString label(const QString &profile);       // nazwa po polsku
    Q_INVOKABLE static QString description(const QString &profile);
    Q_INVOKABLE static QString degradedText(const QString &reason);

signals:
    void changed();
    void switched(const QString &profile);                          // zmiana z zewnątrz lub nasza (OSD)
    void failed(const QString &message);

private slots:
    void onPropertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void refresh();
    void apply(const QVariantMap &props);

    QString m_service, m_path, m_iface;
    QString m_active;
    QStringList m_profiles;
    QString m_degraded;
    bool m_busy = false;
};
