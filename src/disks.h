#pragma once

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <functional>

using DiskInterfaces = QMap<QString, QVariantMap>;                    // interfejs → właściwości
using DiskObjects = QMap<QDBusObjectPath, DiskInterfaces>;            // odpowiedź GetManagedObjects

struct DiskVolume {
    QString id;             // ścieżka obiektu UDisks2 (zaszyfrowany i odblokowany: ścieżka odblokowanej zawartości)
    QString label;
    QString fs;
    QStringList mounts;
    quint64 size = 0;
    bool locked = false;    // zaszyfrowany, jeszcze bez hasła
    bool readOnly = false;
};
struct DiskDrive {
    QString id, name, kind;             // kind: usb | disk | card | optical
    QList<DiskVolume> volumes;          // to, co widzi użytkownik
    QStringList mounted;                // wszystkie zamontowane systemy plików (po jednym wpisie na punkt montowania)
    QStringList unlocked;               // odblokowane urządzenia szyfrowane – do zamknięcia przed wysunięciem
    QString finish;                     // PowerOff | Eject | "" – ostatni krok wysuwania
};

// Pendrive'y, karty, płyty i dyski zewnętrzne przez UDisks2. Dyski wbudowane (HintSystem) są pomijane.
// Nowe nośniki montują się same tylko w sesji Kafla (obok innego pulpitu robi to tamten) i nie przy zablokowanym
// ekranie – wtedy czekają na odblokowanie.
class Disks : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList drives READ drives NOTIFY changed)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)        // ekran zablokowany
public:
    explicit Disks(QObject *parent = nullptr);

    QVariantList drives() const;
    bool paused() const { return m_paused; }
    void setPaused(bool on);
    void setAutoMount(bool on) { m_autoMount = on; }
    void start(bool session);                       // session: wolno montować samemu

    Q_INVOKABLE void open(const QString &volume);   // w razie potrzeby montuje albo prosi o hasło; potem opened()
    Q_INVOKABLE void unlock(const QString &volume, const QString &passphrase);
    Q_INVOKABLE void eject(const QString &drive);
    Q_INVOKABLE void refreshSpace();                // wolne miejsce (w tle – uszkodzony nośnik potrafi zawiesić statvfs)
    Q_INVOKABLE QVariantMap drive(const QString &id) const;

    static QList<DiskDrive> parse(const DiskObjects &objects);
    static QString sizeText(quint64 bytes);
    // programy trzymające pliki pod tą ścieżką (procesy innych użytkowników są niewidoczne)
    static QStringList usersOf(const QString &mountPath, const QString &proc = QStringLiteral("/proc"));

signals:
    void changed();
    void pausedChanged();
    void added(const QString &drive);                                   // włożony w trakcie sesji (już zamontowany, jeśli się dało)
    void removed(const QString &drive);
    void opened(const QString &path);
    void passwordNeeded(const QString &volume, const QString &label);
    void unlocked(const QString &volume);
    void unlockFailed(const QString &volume, const QString &message);
    void writing(const QString &drive, const QString &name);            // wysuwanie trwa – dane jeszcze się zapisują
    void ejected(const QString &name, const QString &kind);
    void pulledOut(const QString &name);                                // wyjęty bez wysunięcia
    void failed(const QString &title, const QString &message);

private slots:
    void onSignal(const QDBusMessage &m);
    void onOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);

private:
    struct Step { QString path, iface, method; };
    struct Space { quint64 total = 0, free = 0; };
    using Done = std::function<void(const QDBusMessage &)>;
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done);
    void refresh();
    void apply(const QList<DiskDrive> &now);
    void arrived(const QString &drive, const QStringList &volumes);
    void mount(const QString &volume, bool automatic, std::function<void(const QString &path)> done);
    void ejectStep(const DiskDrive &d, QList<Step> steps);
    void ejectFailed(const DiskDrive &d, const QDBusMessage &r, const QString &path);
    const DiskDrive *findDrive(const QString &id) const;
    const DiskVolume *findVolume(const QString &id) const;

    QList<DiskDrive> m_drives;
    QHash<QString, Space> m_space;              // punkt montowania → miejsce
    QSet<QString> m_busy;                       // woluminy i dyski w trakcie operacji
    QSet<QString> m_ejecting;                   // wysuwanie jeszcze trwa (m_busy trzyma dysk chwilę dłużej)
    QSet<QString> m_safe;                       // odmontowane od ostatniego odczytu: zniknięcie nie jest wyrwaniem
    QMap<QString, QStringList> m_waiting;       // włożone przy zablokowanym ekranie: dysk → woluminy
    QTimer m_timer;
    bool m_session = false, m_autoMount = true, m_paused = false;
    bool m_loaded = false, m_reading = false, m_again = false;
};
