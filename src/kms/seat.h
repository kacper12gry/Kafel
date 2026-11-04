#pragma once

#include <QHash>
#include <QObject>

struct libseat;
class QSocketNotifier;

// Dostęp do sprzętu przez libseat (logind albo seatd): karta graficzna i urządzenia wejścia bez grup
// video/input, przełączanie konsol (VT). Kafel jest wtedy jedynym kompozytorem – rysuje prosto przez KMS.
//
// Kolejność: Seat::instance()->open() przed QGuiApplication (eglfs otwiera kartę już w konstruktorze),
// potem startNotifier() w pętli zdarzeń. Przy przejściu na inną konsolę: signal paused() – trzeba przestać
// rysować i zamknąć wejście, a potem acknowledge (robi to Seat po emisji); po powrocie: resumed().
class Seat : public QObject
{
    Q_OBJECT
public:
    static Seat *instance();

    bool open();                    // true: mamy aktywne miejsce (seat)
    void startNotifier();           // obsługa zdarzeń libseat w pętli Qt
    bool isOpen() const { return m_seat != nullptr; }
    bool active() const { return m_active; }
    QString name() const;

    int openDevice(const QString &path);     // fd albo -1
    void closeDevice(int fd);
    bool ownsDevice(int fd) const { return m_devices.contains(fd); }
    void switchSession(int vt);

    // Karta otwierana przez Qt (eglfs_kms woła open64 na ścieżce) – podmiana open() kieruje ją do libseat
    void setDrmCard(const QString &path);
    static QByteArray drmCardPath;

signals:
    void paused();
    void resumed();

private:
    explicit Seat(QObject *parent = nullptr);
    void dispatch();
    static void onEnable(libseat *seat, void *data);
    static void onDisable(libseat *seat, void *data);

    libseat *m_seat = nullptr;
    bool m_active = false;
    bool m_started = false;
    QSocketNotifier *m_notifier = nullptr;
    QHash<int, int> m_devices;      // fd -> id urządzenia libseat
};
