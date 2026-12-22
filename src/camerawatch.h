#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>

class QSocketNotifier;

// Kto trzyma otwartą kamerę wprost (/dev/video*), z pominięciem PipeWire (programy przez PipeWire zna Audio.cameras).
// Jądro samo mówi o otwarciu i zamknięciu (inotify), więc nic nie odpytujemy; dopiero wtedy przeglądamy /proc.
class CameraWatch : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList users READ users NOTIFY changed)             // identyfikator programu albo nazwa polecenia
    Q_PROPERTY(bool present READ present NOTIFY changed)                // jest jakaś kamera
public:
    explicit CameraWatch(QObject *parent = nullptr);
    ~CameraWatch() override;

    QStringList users() const { return m_users; }
    bool present() const { return m_present; }
    Q_INVOKABLE void start();

    static QStringList holders(const QString &proc = QStringLiteral("/proc"), const QString &device = QStringLiteral("/dev/video"));
    static QString appFromCgroup(const QString &cgroup);                // „app-flatpak-org.x.Y-123.scope” → org.x.Y

signals:
    void changed();

private:
    void watchDevices();
    void read();
    void scan();

    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QTimer m_timer;
    QStringList m_users;
    bool m_present = false, m_scanning = false, m_again = false;
};
