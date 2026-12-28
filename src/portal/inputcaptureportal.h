#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QHash>
#include <QObject>
#include <QRect>
#include <QVariantMap>

class EisServer;
class InputCaptureAdaptor;
class ScreenCastPortal;

// org.freedesktop.impl.portal.InputCapture: program (Deskflow, Input Leap) stawia bariery na krawędziach ekranów; gdy wskaźnik
// za nie wyjdzie, mysz i klawiatura idą do programu, aż ten je odda albo użytkownik naciśnie Super+Esc. Sesje, pytanie o zgodę
// i zapamiętane zgody są wspólne ze zdalnym sterowaniem (ScreenCastPortal), zdarzenia wysyła EisServer.
class InputCapturePortal : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)                 // mysz i klawiatura są teraz na innym komputerze
    Q_PROPERTY(QStringList programs READ programs NOTIFY changed)      // komu wolno je teraz przejąć
public:
    InputCapturePortal(ScreenCastPortal *sessions, QObject *parent = nullptr);
    ~InputCapturePortal() override;
    bool active() const { return !m_active.isEmpty(); }
    QStringList programs() const;
    Q_INVOKABLE void giveBack();                 // odbiera mysz i klawiaturę; program może je przejąć na następnej krawędzi
    Q_INVOKABLE void stop();                     // kończy wszystkie sesje

    QVariantMap zones(const QString &session);
    QVariantMap setBarriers(const QString &session, const QList<QVariantMap> &barriers, uint zoneSet);
    bool enable(const QString &session);
    void disable(const QString &session);
    void release(const QString &session, const QVariantMap &options);
    int connectEis(const QString &session);

signals:
    void changed();
    void activity();                             // zdarzenia oddane programowi też są pracą przy komputerze

private:
    struct Barrier { uint id; QPoint a, b; };
    struct Session { QList<Barrier> barriers; bool enabled = false; EisServer *eis = nullptr; };
    bool crossed(const QPointF &edge, const QPointF &wanted);
    void finish(const QPointF &at);              // koniec przejęcia, o którym program ma się dowiedzieć
    void screensChanged();
    EisServer *receiver();

    ScreenCastPortal *m_sessions;
    InputCaptureAdaptor *m_adaptor;
    QHash<QString, Session> m_captures;
    QList<QRect> m_zones;
    uint m_zoneSet = 1, m_activation = 0;
    QString m_active;
    QPointF m_edge;                              // tu wskaźnik czeka na powrót
};

class InputCaptureAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.InputCapture")
    Q_PROPERTY(uint SupportedCapabilities READ supportedCapabilities)
    Q_PROPERTY(uint version READ version)
public:
    InputCaptureAdaptor(QObject *host, InputCapturePortal *portal, ScreenCastPortal *sessions) : QDBusAbstractAdaptor(host), m_portal(portal), m_sessions(sessions) {}
    uint supportedCapabilities() const { return 3; }                   // klawiatura i mysz
    uint version() const { return 2; }

public slots:
    uint CreateSession(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id, const QString &parent_window, const QVariantMap &options,
                       const QDBusMessage &message, QVariantMap &results);
    QVariantMap CreateSession2(const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, const QDBusMessage &message);
    uint Start(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id, const QString &parent_window, const QVariantMap &options,
               const QDBusMessage &message, QVariantMap &results);
    uint GetZones(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, QVariantMap &results);
    uint SetPointerBarriers(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options,
                            const QList<QVariantMap> &barriers, uint zone_set, QVariantMap &results);
    uint Enable(const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, QVariantMap &results);
    uint Disable(const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, QVariantMap &results);
    uint Release(const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, QVariantMap &results);
    QDBusUnixFileDescriptor ConnectToEIS(const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, const QDBusMessage &message);

signals:
    void Disabled(const QDBusObjectPath &session_handle, const QVariantMap &options);
    void Activated(const QDBusObjectPath &session_handle, const QVariantMap &options);
    void Deactivated(const QDBusObjectPath &session_handle, const QVariantMap &options);
    void ZonesChanged(const QDBusObjectPath &session_handle, const QVariantMap &options);

private:
    InputCapturePortal *m_portal;
    ScreenCastPortal *m_sessions;
};
