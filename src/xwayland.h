#pragma once

#include <QObject>
#include <QString>

class QProcess;
class QSocketNotifier;

// Programy X11 (XWayland) przez xwayland-satellite.
//
// Kafel sam rezerwuje ekran X `:N` (plik blokady /tmp/.XN-lock, gniazdo /tmp/.X11-unix/XN i gniazdo
// abstrakcyjne) i czeka. Gdy pierwszy program X11 się połączy, uruchamia `xwayland-satellite :N -listenfd …`
// jako klienta Wayland Kafla – satellite uruchamia Xwayland na naszych gniazdach i zamienia okna X11
// w zwykłe okna xdg_toplevel (z dekoracjami Kafla, na pasku zadań itd.). Bez programów X11 nic nie działa
// w tle. Gdy satellite się zakończy (awaria), gniazda zostają i następny program X11 uruchomi go ponownie.
class XWayland : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString display READ display CONSTANT)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)

public:
    explicit XWayland(QObject *parent = nullptr);
    ~XWayland() override;

    // Rezerwuje ekran X i zaczyna nasłuchiwać; waylandSocket – gniazdo Kafla dla satellite.
    // false: brak xwayland-satellite/Xwayland albo nie udało się zarezerwować ekranu.
    bool start(const QString &waylandSocket);
    void stop();

    bool available() const { return !m_display.isEmpty(); }
    QString display() const { return m_display; }   // ":N" albo pusty
    bool running() const { return m_process != nullptr; }
    qint64 pid() const;

    static QString satelliteBinary();

signals:
    void runningChanged();

private:
    bool reserveDisplay(int n);
    void releaseDisplay();
    void spawn();
    void arm(bool on);

    QString m_waylandSocket;
    QString m_display;
    int m_number = -1;
    int m_fdUnix = -1;
    int m_fdAbstract = -1;
    QSocketNotifier *m_notUnix = nullptr;
    QSocketNotifier *m_notAbstract = nullptr;
    QProcess *m_process = nullptr;
    int m_quickFailures = 0;
    qint64 m_startedAt = 0;
};
