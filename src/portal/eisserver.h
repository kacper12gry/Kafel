#pragma once

#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <functional>

class QSocketNotifier;
class ScreenCastPortal;

// Serwer protokołu EI (Emulated Input) dla jednej sesji zdalnego sterowania: program łączy się przez ConnectToEIS i wysyła mysz,
// klawisze i tekst gniazdem zamiast metod Notify… (KDE Connect, Input Leap). Własna implementacja zamiast libeis; opis protokołu:
// https://libinput.pages.freedesktop.org/libei/. Bez dotyku. O zgodę i blokadę ekranu pyta za każdym razem portal.
class EisServer : public QObject
{
    Q_OBJECT
public:
    enum Mode { Sender, Receiver };             // program wysyła zdarzenia (RemoteDesktop) albo je dostaje (InputCapture)
    EisServer(ScreenCastPortal *portal, const QString &session, uint devices, Mode mode, QObject *parent = nullptr);
    ~EisServer() override;
    int takeClientFd();                         // koniec gniazda dla programu; -1 = nie udało się
    void refresh();                             // zmieniony układ klawiatury albo ekrany: urządzenia od nowa

    // Receiver: prawdziwa mysz i klawiatura dla programu
    bool ready() const { return !m_devices.isEmpty(); }
    void startCapture(uint sequence);
    void stopCapture();
    void sendMotion(const QPointF &delta);
    void sendButton(uint code, bool pressed);
    void sendKey(uint code, bool pressed);
    void sendModifiers(uint depressed, uint latched, uint locked, uint group);
    void sendScroll(const QPointF &delta, bool stop);
    void sendWheel(int x, int y);

signals:
    void closed();

private:
    enum Type { Handshake, Connection, Seat, Device, Pointer, Absolute, Scroll, Button, Keyboard, Text, TypeCount };
    struct Object { Type type; quint64 device = 0; };
    struct DeviceState { quint64 caps = 0; bool resumed = false, emulating = false; QList<std::function<void()>> pending; };
    class Message;
    class Reader;

    void read();
    bool request(quint64 id, uint opcode, Reader &in);      // false = połączenie zamknięte
    bool handshake(uint opcode, Reader &in);
    void introduce();
    void bind(quint64 caps);
    void addDevice(quint64 caps, const char *name);
    void removeDevice(quint64 id);
    void removeDevices();
    void resume(quint64 id);
    bool input(quint64 id, const Object &object, uint opcode, Reader &in);
    void send(const Message &m, int fd = -1);
    bool fail(uint reason, const char *why);
    void shut();
    quint64 part(Type type) const;              // obiekt tego rodzaju; 0 = program go nie chce
    void frame(quint64 part);
    uint version(Type t) const { return m_versions[t]; }

    ScreenCastPortal *m_portal;
    QString m_session;
    Mode m_mode;
    QSet<uint> m_downKeys, m_downButtons;
    uint m_allowed;                             // ScreenCastPortal::Device
    int m_fd = -1, m_clientFd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QByteArray m_in;
    QHash<quint64, Object> m_objects;
    QHash<quint64, DeviceState> m_devices;
    uint m_versions[TypeCount] = {};
    uint m_callback = 0;
    bool m_greeted = false, m_sender = false;
    quint64 m_nextId = 0xff00000000000000ull, m_connection = 0, m_seat = 0, m_bound = 0;
    uint m_serial = 0;
};
