#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QRect>
#include <QTimer>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandOutput>

#include "qwayland-server-wlr-screencopy-unstable-v1.h"

class QQuickWindow;
class ScreenCast;

// Pojedyncze żądanie przechwycenia obrazu wyjścia (zwlr_screencopy_frame_v1).
class ScreenCastFrame : public QObject, public QtWaylandServer::zwlr_screencopy_frame_v1
{
    Q_OBJECT
public:
    ScreenCastFrame(ScreenCast *owner, wl_client *client, uint32_t id, int version, wl_resource *output,
                    const QRect &logicalRegion, bool hasRegion, bool overlayCursor);
    ~ScreenCastFrame() override;

    bool failedAtStart() const { return m_failed; }
    // po decyzji użytkownika (zgoda/odmowa) – wykonuje oczekujące kopiowanie albo kończy błędem
    void resume(bool allowed);
    bool waitingConsent() const { return m_waitingConsent; }
    QString exe() const { return m_exe; }

protected:
    void zwlr_screencopy_frame_v1_copy(Resource *resource, wl_resource *buffer) override;
    void zwlr_screencopy_frame_v1_copy_with_damage(Resource *resource, wl_resource *buffer) override;
    void zwlr_screencopy_frame_v1_destroy(Resource *resource) override;
    void zwlr_screencopy_frame_v1_destroy_resource(Resource *resource) override;

private:
    void begin(wl_resource *buffer, bool withDamage);
    void captureOrWait();
    void capture();
    void fail();

    ScreenCast *m_owner;
    QPointer<QWaylandOutput> m_output;
    QRect m_region;                 // w pikselach wyjścia; pusty = całe
    wl_resource *m_buffer = nullptr;
    struct BufferGone : wl_listener { ScreenCastFrame *frame; } m_bufferGone {};     // program zniszczył bufor, zanim się doczekał
    void setBuffer(wl_resource *buffer);
    bool m_used = false;            // copy wolno wywołać raz
    bool m_withDamage = false;
    bool m_failed = false;
    bool m_done = false;
    bool m_waitingConsent = false;
    bool m_waitingDamage = false;
    QString m_exe;
    int m_width = 0, m_height = 0;
    QMetaObject::Connection m_swapConn;
    QTimer m_damageTimeout;
};

// Serwer wlr-screencopy w kompozytorze Kafla – dla narzędzi spoza portalu (grim, wf-recorder), tylko gdy użytkownik
// włączy to w Ustawieniach. OBS, przeglądarki i komunikatory używają portalu Kafla (src/portal/), nie tego serwera.
// Zabezpieczenia: domyślnie wyłączony, zgoda użytkownika osobno dla każdego programu i nagrania, blokada przy zablokowanym ekranie.
class ScreenCast : public QWaylandCompositorExtensionTemplate<ScreenCast>, public QtWaylandServer::zwlr_screencopy_manager_v1
{
    Q_OBJECT
    Q_PROPERTY(bool blocked READ blocked WRITE setBlocked NOTIFY blockedChanged)
    Q_PROPERTY(bool allowAny READ allowAny WRITE setAllowAny NOTIFY allowAnyChanged)       // pozwól każdemu programowi
    Q_PROPERTY(bool capturing READ capturing NOTIFY capturingChanged)
    Q_PROPERTY(QString capturingBy READ capturingBy NOTIFY capturingChanged)
public:
    explicit ScreenCast(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::zwlr_screencopy_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::zwlr_screencopy_manager_v1::interfaceName(); }

    bool blocked() const { return m_blocked; }
    void setBlocked(bool b) { if (b != m_blocked) { m_blocked = b; emit blockedChanged(); } }
    bool allowAny() const { return m_allowAny; }
    void setAllowAny(bool a) { if (m_dev) return; if (a != m_allowAny) { m_allowAny = a; emit allowAnyChanged(); } }
    bool capturing() const { return m_capturing; }
    QString capturingBy() const { return m_by; }

    // Odpowiedź na consentRequested
    Q_INVOKABLE void consent(bool allow);

    // wewnętrzne (ScreenCastFrame)
    enum Auth { Allowed, Denied, Wait };
    // Allowed = można od razu; Denied = klient niedozwolony; Wait = czeka na zgodę (ramka zostanie wznowiona)
    Auth authorize(ScreenCastFrame *frame, const QString &exe);
    void noteCopy(const QString &exe);
    void frameGone(ScreenCastFrame *frame) { m_waiting.removeAll(frame); }

signals:
    void blockedChanged();
    void allowAnyChanged();
    void capturingChanged();
    void captureDenied(const QString &exe);                  // klient niedozwolony
    void consentRequested(const QString &exe);               // pytanie do użytkownika

protected:
    void zwlr_screencopy_manager_v1_capture_output(Resource *resource, uint32_t frame, int32_t overlay_cursor, wl_resource *output) override;
    void zwlr_screencopy_manager_v1_capture_output_region(Resource *resource, uint32_t frame, int32_t overlay_cursor, wl_resource *output,
                                                         int32_t x, int32_t y, int32_t width, int32_t height) override;
    void zwlr_screencopy_manager_v1_destroy(Resource *resource) override;

private:
    void ask();
    bool m_blocked = false;
    bool m_allowAny = false;
    bool m_alwaysConsent = false;
    bool m_dev = false;          // przełącznik deweloperski z środowiska nadpisuje ustawienia
    bool m_capturing = false;
    QString m_by;
    QElapsedTimer m_lastCopy;
    QTimer m_idleTimer;
    // zgoda: osobna dla każdego programu, ważna, dopóki dostaje obraz (przerwa > 5 s ją kończy, następna klatka pyta od nowa)
    QHash<QString, QElapsedTimer> m_consents, m_denied;      // program → ostatni obraz; program → ostatnie powiadomienie o odmowie
    QString m_asked;                                         // program z otwartego pytania
    QTimer m_nextQuestion;
    QList<ScreenCastFrame *> m_waiting;
};
