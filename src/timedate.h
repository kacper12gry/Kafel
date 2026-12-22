#pragma once

#include <QObject>
#include <QVariantMap>

class QSocketNotifier;

// Zegar komputera: strefa czasowa, synchronizacja i ustawianie czasu przez systemd-timedated
// (org.freedesktop.timedate1; o hasło pyta agent polkit sesji) oraz wykrywanie skoku zegara.
// Używany w Kaflu (zegary mają od razu pokazać nowy czas) i w Ustawieniach (strona Data i czas).
class TimeDate : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)         // usługa timedated odpowiada
    Q_PROPERTY(bool known READ known NOTIFY changed)                 // pierwsza odpowiedź (albo błąd) już jest
    Q_PROPERTY(QString timezone READ timezone NOTIFY changed)        // np. Europe/Warsaw
    Q_PROPERTY(bool canNtp READ canNtp NOTIFY changed)               // jest usługa synchronizacji (chrony, timesyncd…)
    Q_PROPERTY(bool ntp READ ntp NOTIFY changed)
    Q_PROPERTY(bool synchronized READ isSynchronized NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)                   // zmiana w toku (np. okno z hasłem)
public:
    explicit TimeDate(QObject *parent = nullptr);
    ~TimeDate() override;

    bool available() const { return m_available; }
    bool known() const { return m_known; }
    QString timezone() const { return m_timezone; }
    bool canNtp() const { return m_canNtp; }
    bool ntp() const { return m_ntp; }
    bool isSynchronized() const { return m_synchronized; }
    bool busy() const { return m_busy; }

    Q_INVOKABLE void refresh();                                      // stan z timedated (w tle)
    Q_INVOKABLE void setTimezone(const QString &id);
    Q_INVOKABLE void setNtp(bool on);
    Q_INVOKABLE void setTime(const QString &date, const QString &time);     // „dd.MM.yyyy”, „H:mm” – czas miejscowy
    Q_INVOKABLE static bool validTime(const QString &date, const QString &time);
    // Strefy z bazy tzdata: [{ id, label, detail, key }] – key do wyszukiwania (małe litery, bez znaków diakrytycznych)
    Q_INVOKABLE static QVariantList timezones();
    Q_INVOKABLE static QString fold(const QString &text);
    static QStringList parseZoneTab(const QByteArray &data);

signals:
    void changed();
    void clockChanged();                // skok zegara (ustawiony czas, wybudzenie) albo inna strefa
    void failed(const QString &message);

private slots:
    void onPropertiesChanged(const QString &iface, const QVariantMap &props, const QStringList &invalidated);

private:
    void call(const QString &method, const QVariantList &args);
    void apply(const QVariantMap &props);
    void armClock();

    int m_timerFd = -1;
    QSocketNotifier *m_clockNotifier = nullptr;
    bool m_available = false, m_known = false, m_canNtp = false, m_ntp = false, m_synchronized = false, m_busy = false;
    QString m_timezone;
};
