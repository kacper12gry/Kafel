#pragma once

// Własny backend portalu udostępniania ekranu: org.freedesktop.impl.portal.ScreenCast (wersja 5) pod nazwą
// org.freedesktop.impl.portal.desktop.kafel. xdg-desktop-portal (frontend, z którym rozmawiają OBS, przeglądarki,
// komunikatory) przekazuje żądania Kaflowi; Kafel pyta użytkownika, co udostępnić (cały ekran albo jedno okno),
// i sam wysyła klatki do PipeWire. Zastępuje xdg-desktop-portal-wlr i protokół wlr-screencopy na tej ścieżce.
//
// Zabezpieczenia: każde Start wymaga wyboru w oknie Kafla; przy zablokowanym ekranie strumienie stoją, a nowe
// żądania są odrzucane; w zasobniku świeci wskaźnik, dopóki coś jest udostępniane.

#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QDBusVariant>
#include <QElapsedTimer>
#include <QHash>
#include <QTimer>
#include <QImage>
#include <QPointF>
#include <QSize>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QVariantMap>

#include <functional>

class FrameGrabber;
class PipeWireStream;
class QQuickItem;
class ScreenCastPortal;
class SystemConfig;

struct PortalSession;

class ScreenCastPortal : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool blocked READ blocked WRITE setBlocked NOTIFY blockedChanged)
    Q_PROPERTY(bool capturing READ capturing NOTIFY capturingChanged)
    Q_PROPERTY(QStringList controllers READ controllers NOTIFY controllersChanged)      // programy, które teraz sterują komputerem
    Q_PROPERTY(QString capturingBy READ capturingBy NOTIFY capturingChanged)
public:
    explicit ScreenCastPortal(QObject *parent = nullptr);
    ~ScreenCastPortal() override;

    bool available() const { return m_registered; }
    // obiekt /org/freedesktop/portal/desktop – inne interfejsy portalu Kafla (Inhibit) dokładają tu adaptory
    QObject *dbusHost() const { return m_host; }
    bool blocked() const { return m_blocked; }
    void setBlocked(bool b);
    bool capturing() const;
    QString capturingBy() const;
    QStringList controllers() const;
    void setConfig(SystemConfig *config);          // zapamiętane zgody na zdalne sterowanie
    // testy: KAFEL_SCREENCAST_AUTO="screen;screen:NAZWA;screen:extra;app_id;…" – kolejne wybory bez okna dialogowego (robi je powłoka)
    Q_INVOKABLE QString takeAutoChoice();

    // Odpowiedź okna wyboru: okno powłoki (ShellWindow, ExtraScreen) = cały ten monitor, WindowChrome = okno programu
    Q_INVOKABLE void choose(QObject *target);
    // Zmiana monitorów (hosts = okna powłoki): udostępniany monitor rozpoznajemy po nazwie. Zamiana głównego przestawia
    // okna powłoki – strumień zostaje przy swoim monitorze; odłączony na dłużej niż kilka sekund kończy udostępnianie.
    Q_INVOKABLE void refreshScreens(const QVariantList &hosts);
    // Zdalne sterowanie bez obrazu (KDE Connect): zgoda; remember = następnym razem bez pytania
    Q_INVOKABLE void allowControl(bool remember);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void stopAll();      // kropka w zasobniku: zakończ wszystkie udostępnienia
    // Wskaźnik myszy (screen = okno powłoki, na którym jest, i współrzędne w nim) dla trybu cursor_mode=embedded: shape = Qt::CursorShape kursora
    // powłoki, clientCursor = kursor programu (rysowany w scenie, więc już jest na obrazie całego ekranu)
    Q_INVOKABLE void setPointer(QObject *screen, qreal x, qreal y, int shape, bool clientCursor);

    // wywołania z D-Bus (adaptor)
    uint createSession(const QDBusObjectPath &session, const QString &appId);
    uint selectSources(const QDBusObjectPath &session, const QVariantMap &options);
    void selectDevices(const QDBusObjectPath &session, const QVariantMap &options);
    void setRemote(const QDBusObjectPath &session);      // sesja z portalu RemoteDesktop: obraz tylko po SelectSources
    // sesja z portalu InputCapture (InputCapturePortal): ta sama zgoda, ale to program dostaje mysz i klawiaturę
    void setCapture(const QDBusObjectPath &session, const QVariantMap &options);
    void endSession(const QString &path);      // koniec po stronie Kafla: program dostaje Closed
    bool isCapture(const QString &path) const;
    bool captureGranted(const QString &path) const;
    QString sessionApp(const QString &path) const;
    uint sessionDevices(const QString &path) const;
    enum Device { Keyboard = 1, Pointer = 2 };
    bool mayControl(const QDBusObjectPath &session, Device device);
    void remoteMove(const QDBusObjectPath &session, uint stream, const QPointF &at);
    // Wszystkie zdalne zdarzenia (D-Bus i EI) przechodzą tędy: zgoda, rodzaj urządzenia, blokada ekranu
    void remoteMotion(const QDBusObjectPath &session, const QPointF &delta);
    void remoteMoveTo(const QDBusObjectPath &session, const QPointF &global);
    void remoteScroll(const QDBusObjectPath &session, const QPointF &delta, bool stop);
    void remoteWheel(const QDBusObjectPath &session, int x, int y);      // 120 = ząbek
    void remoteText(const QDBusObjectPath &session, const QString &text);
    void remoteRelease(const QDBusObjectPath &session);
    int connectEis(const QDBusObjectPath &session);
    void remoteButton(const QDBusObjectPath &session, int button, bool pressed);
    void remoteKey(const QDBusObjectPath &session, uint code, bool pressed);
    void remoteSymbol(const QDBusObjectPath &session, uint sym, bool pressed);
    void start(const QDBusObjectPath &session, const QString &appId, const QDBusMessage &message);
    void closeSession(const QString &path);

signals:
    // okno wyboru: app – program (app_id, bywa pusty), screen/windows – dozwolone rodzaje źródeł
    void chooseRequested(const QString &app, bool screen, bool windows, bool control, bool canRemember, bool capture);
    void sessionClosed(const QString &path);
    void inputChanged();                       // nowy układ klawiatury albo ekrany
    void controllersChanged();
    void screenLost(const QString &name);   // udostępniany monitor odłączony – udostępnianie zakończone
    void chooseCancelled();          // żądanie wycofane (sesja zamknięta) – zamknij okno wyboru
    void blockedChanged();
    void capturingChanged();

private:
    void nextRequest();
    void finishStart(PortalSession *s, uint response);
    void stopSession(PortalSession *s);
    void grant(PortalSession *s);
    void letGo(PortalSession *s);              // puszcza klawisze i przyciski wciśnięte zdalnie
    void deliver(PortalSession *s, QByteArray pixels, QSize size, int stride, bool bottomUp);
    bool drawCursor(PortalSession *s, QByteArray &pixels, QSize size, int stride, bool bottomUp);

    QPointer<QQuickWindow> m_pointerWindow;
    QPointF m_pointer { -1, -1 };
    int m_pointerShape = 0;
    bool m_clientCursor = false;
    QHash<int, QPair<QImage, QPoint>> m_cursorCache;   // (kształt << 8 | rozmiar) → obraz, punkt aktywny

    SystemConfig *m_config = nullptr;
    QElapsedTimer m_clock;
    QTimer m_quiet;                            // chwila bez zdalnego ruchu – wskaźnik gaśnie
    bool m_registered = false;
    QObject *m_host = nullptr;
    bool m_blocked = false;
    QHash<QString, PortalSession *> m_sessions;    // ścieżka sesji → sesja
    QList<QString> m_queue;                          // sesje czekające na okno wyboru (pierwsza = pokazana)
    QStringList m_auto;                              // KAFEL_SCREENCAST_AUTO
};

// org.freedesktop.impl.portal.ScreenCast na /org/freedesktop/portal/desktop
class ScreenCastAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.ScreenCast")
    Q_PROPERTY(uint AvailableSourceTypes READ availableSourceTypes)
    Q_PROPERTY(uint AvailableCursorModes READ availableCursorModes)
    Q_PROPERTY(uint version READ version)
public:
    ScreenCastAdaptor(QObject *host, ScreenCastPortal *portal);
    uint availableSourceTypes() const { return 1 | 2; }   // monitor | okno
    uint availableCursorModes() const { return 1 | 2; }   // ukryty | wrysowany w obraz (Discord prosi tylko o ten)
    uint version() const { return 5; }

public slots:
    uint CreateSession(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id,
                       const QVariantMap &options, QVariantMap &results);
    uint SelectSources(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id,
                       const QVariantMap &options, QVariantMap &results);
    uint Start(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id,
               const QString &parent_window, const QVariantMap &options, const QDBusMessage &message,
               QVariantMap &results);

private:
    ScreenCastPortal *m_portal;
};

// org.freedesktop.impl.portal.RemoteDesktop: mysz i klawiatura dla programu z daleka (KDE Connect, RustDesk). Sesje, okno zgody,
// blokada i koniec są wspólne z ScreenCast. Zdarzenia idą metodami Notify… albo gniazdem z ConnectToEIS (EisServer).
class RemoteDesktopAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.RemoteDesktop")
    Q_PROPERTY(uint AvailableDeviceTypes READ availableDeviceTypes)
    Q_PROPERTY(uint version READ version)
public:
    RemoteDesktopAdaptor(QObject *host, ScreenCastPortal *portal) : QDBusAbstractAdaptor(host), m_portal(portal) {}
    uint availableDeviceTypes() const { return ScreenCastPortal::Keyboard | ScreenCastPortal::Pointer; }
    uint version() const { return 2; }

public slots:
    uint CreateSession(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, QVariantMap &results);
    uint SelectDevices(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, QVariantMap &results);
    uint Start(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id, const QString &parent_window, const QVariantMap &options,
               const QDBusMessage &message, QVariantMap &results);
    QDBusUnixFileDescriptor ConnectToEIS(const QDBusObjectPath &session_handle, const QString &app_id, const QVariantMap &options, const QDBusMessage &message);
    void NotifyPointerMotion(const QDBusObjectPath &session_handle, const QVariantMap &options, double dx, double dy);
    void NotifyPointerMotionAbsolute(const QDBusObjectPath &session_handle, const QVariantMap &options, uint stream, double x, double y);
    void NotifyPointerButton(const QDBusObjectPath &session_handle, const QVariantMap &options, int button, uint state);
    void NotifyPointerAxis(const QDBusObjectPath &session_handle, const QVariantMap &options, double dx, double dy);
    void NotifyPointerAxisDiscrete(const QDBusObjectPath &session_handle, const QVariantMap &options, uint axis, int steps);
    void NotifyKeyboardKeycode(const QDBusObjectPath &session_handle, const QVariantMap &options, int keycode, uint state);
    void NotifyKeyboardKeysym(const QDBusObjectPath &session_handle, const QVariantMap &options, int keysym, uint state);

private:
    ScreenCastPortal *m_portal;
};

// org.freedesktop.impl.portal.Session na ścieżce sesji
class PortalSessionAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Session")
    Q_PROPERTY(uint version READ version)
public:
    // close: wołane po Close() z D-Bus, w pętli zdarzeń obiektu owner
    PortalSessionAdaptor(QObject *host, QObject *owner, std::function<void()> close);
    uint version() const { return 1; }

public slots:
    void Close();

signals:
    void Closed();

private:
    QObject *m_owner;
    std::function<void()> m_close;
};
